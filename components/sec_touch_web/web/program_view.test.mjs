import { test } from "node:test";
import assert from "node:assert/strict";

import { FIXTURE_PROTOCOL as P, FIXTURE_STRINGS as S } from "./fixture_protocol.mjs";
import { levelLabel, modeLabel } from "./pair_view.mjs";
import { programBar, programRows, switchTimeLevelLabel } from "./program_view.mjs";
import { programWrite } from "./writes.mjs";

const DAY = 24 * 60;
const entry = (n) => ({
  switch_time: n,
  enabled: `switch/Switch time ${n} enabled`,
  time: `time/Switch time ${n} time`,
  level: `select/Switch time ${n} level`,
});
const IN_EFFECT = "text_sensor/Switch time in effect";
const PAIR = { fan_number: 1, switch_time_in_effect: IN_EFFECT, switch_times: [1, 2, 3].map(entry) };
const LEVEL_2 = P.levelNames[2];
const LEVEL_4 = P.levelNames[4];

/** The /events states of switch times given as [n, enabled, "HH:MM", level name], and the switch time in effect. */
function states(switchTimes, inEffect) {
  const map = new Map();
  const put = (id, value) => map.set(id, { id, value, state: String(value) });
  for (const [n, enabled, time, level] of switchTimes) {
    const { enabled: e, time: t, level: l } = entry(n);
    put(e, enabled);
    put(t, `${time}:00`);
    put(l, level);
  }
  if (inEffect !== undefined) {
    put(IN_EFFECT, inEffect);
  }
  return map;
}

const marks = (rows) => rows.map((row) => row.mark);

test("each listed switch time is a row with its enabled state, its HH:MM time and its level name", () => {
  const rows = programRows(PAIR, states([[1, true, "06:30", LEVEL_2], [2, false, "22:00", LEVEL_4]]), P, null);

  assert.deepEqual(rows.map(({ switchTime, enabled, time, level }) => [switchTime, enabled, time, level]), [
    [1, true, "06:30", LEVEL_2],
    [2, false, "22:00", LEVEL_4],
    [3, undefined, undefined, undefined],
  ]);
});

test("the switch time in effect is marked now, and the next enabled one by time of day is marked next", () => {
  const live = states([[1, true, "22:00", LEVEL_2], [2, true, "06:30", LEVEL_4], [3, true, "12:00", LEVEL_2]],
    `${P.switchTimePrefix}2`);

  assert.deepEqual(marks(programRows(PAIR, live, P, null)), [null, "now", "next"]);
});

test("next wraps past midnight and skips disabled switch times", () => {
  const live = states([[1, true, "06:30", LEVEL_2], [2, false, "23:00", LEVEL_4], [3, true, "22:00", LEVEL_2]],
    `${P.switchTimePrefix}3`);

  assert.deepEqual(marks(programRows(PAIR, live, P, null)), ["next", null, "now"]);
});

test("switch times tied for next are all marked next", () => {
  const live = states([[1, true, "06:30", LEVEL_2], [2, true, "08:00", LEVEL_4], [3, true, "08:00", LEVEL_2]],
    `${P.switchTimePrefix}1`);

  assert.deepEqual(marks(programRows(PAIR, live, P, null)), ["now", "next", "next"]);
});

test("the only enabled switch time is now and nothing is next", () => {
  const live = states([[1, true, "06:30", LEVEL_2], [2, false, "08:00", LEVEL_4]], `${P.switchTimePrefix}1`);

  assert.deepEqual(marks(programRows(PAIR, live, P, null)), ["now", null, null]);
});

test("a state word in effect marks nothing", () => {
  const live = states([[1, true, "06:30", LEVEL_2], [2, true, "08:00", LEVEL_4]], "not running");

  assert.deepEqual(marks(programRows(PAIR, live, P, null)), [null, null, null]);
});

test("a switch time write in flight shows its value at once in its row", () => {
  const live = states([[1, true, "06:30", LEVEL_2]]);
  const pending = programWrite(entry(1), "time", "07:15");

  assert.equal(programRows(PAIR, live, P, pending)[0].time, "07:15");
  assert.equal(programRows(PAIR, live, P, null)[0].time, "06:30");
});

test("a write to another switch time leaves the row as it is", () => {
  const live = states([[1, true, "06:30", LEVEL_2]]);

  assert.equal(programRows(PAIR, live, P, programWrite(entry(2), "enabled", false))[0].enabled, true);
});

test("a pair without a time program has no rows", () => {
  assert.deepEqual(programRows({ fan_number: 1 }, new Map(), P, null), []);
});

test("the bar runs each enabled switch time's level from its time to the next, the last one over midnight", () => {
  const rows = programRows(PAIR, states([[1, true, "22:00", LEVEL_4], [2, true, "06:00", LEVEL_2],
    [3, false, "12:00", LEVEL_2]]), P, null);

  assert.deepEqual(programBar(rows, P), [
    { from: 0, to: 6 * 60, level: 4 },
    { from: 6 * 60, to: 22 * 60, level: 2 },
    { from: 22 * 60, to: DAY, level: 4 },
  ]);
});

test("a switch time at midnight leaves no empty segment", () => {
  const rows = programRows(PAIR, states([[1, true, "00:00", LEVEL_2], [2, true, "12:00", LEVEL_4]]), P, null);

  assert.deepEqual(programBar(rows, P), [
    { from: 0, to: 12 * 60, level: 2 },
    { from: 12 * 60, to: DAY, level: 4 },
  ]);
});

test("the bar leaves out a switch time whose time or level isn't known, and is empty with none enabled", () => {
  const rows = programRows(PAIR, states([[1, true, "06:00", LEVEL_2]]), P, null);
  rows.push({ switchTime: 9, enabled: true, time: undefined, level: LEVEL_4, mark: null });

  assert.deepEqual(programBar(rows, P), [{ from: 0, to: DAY, level: 2 }]);
  assert.deepEqual(programBar(programRows(PAIR, states([[1, false, "06:00", LEVEL_2]]), P, null), P), []);
});

test("a switch time level shows as the page's level or mode name", () => {
  assert.equal(switchTimeLevelLabel(P.levelNames[P.offLevel], P, S), levelLabel(P.offLevel, P, S));
  assert.equal(switchTimeLevelLabel(LEVEL_2, P, S), levelLabel(2, P, S));
  assert.equal(switchTimeLevelLabel(P.levelNames[5], P, S), modeLabel(P.levelNames[5], P, S));
});
