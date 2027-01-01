import { test } from "node:test";
import assert from "node:assert/strict";

import {
  FIXTURE_LIVE_STATE_WORDS,
  FIXTURE_PROTOCOL as P,
  FIXTURE_STRINGS as S,
  fixtureState,
} from "./fixture_protocol.mjs";
import { fill, levelLabel, modeLabel } from "./pair_view.mjs";
import {
  PROGRAM_FIELDS,
  barSegments,
  fullTime,
  hourMarks,
  minutesPerDay,
  programBar,
  programControls,
  programRows,
  shortTime,
  switchTimeFieldLabel,
  switchTimeLevelLabel,
  timeToWrite,
} from "./program_view.mjs";
import { programWrite } from "./writes.mjs";

const DAY = minutesPerDay(P);
const HOUR = P.minutesPerHour;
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
  const put = (id, value) => map.set(id, fixtureState(id, value));
  for (const [n, enabled, time, level] of switchTimes) {
    const { enabled: e, time: t, level: l } = entry(n);
    put(e, enabled);
    put(t, fullTime(time));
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

test("a state word in effect, or none published yet, marks nothing", () => {
  for (const word of [...FIXTURE_LIVE_STATE_WORDS, ""]) {
    const live = states([[1, true, "06:30", LEVEL_2], [2, true, "08:00", LEVEL_4]], word);

    assert.deepEqual(marks(programRows(PAIR, live, P, null)), [null, null, null], word);
  }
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
    { from: 0, to: 6 * HOUR, level: 4 },
    { from: 6 * HOUR, to: 22 * HOUR, level: 2 },
    { from: 22 * HOUR, to: DAY, level: 4 },
  ]);
});

test("a switch time at midnight leaves no empty segment", () => {
  const rows = programRows(PAIR, states([[1, true, "00:00", LEVEL_2], [2, true, "12:00", LEVEL_4]]), P, null);

  assert.deepEqual(programBar(rows, P), [
    { from: 0, to: 12 * HOUR, level: 2 },
    { from: 12 * HOUR, to: DAY, level: 4 },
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

test("a switch time's field is named by its switch time, then the field", () => {
  const strings = { ...S, switch_time_n: "ST{n}", fields: { enabled: "on?", time: "when", level: "how" } };

  for (const field of PROGRAM_FIELDS) {
    const name = `${fill(strings.switch_time_n, { n: 2 })} ${strings.fields[field]}`;

    assert.equal(switchTimeFieldLabel(2, field, strings), name, field);
  }
});

test("a time entity's value shows as HH:MM, and HH:MM is written back as the panel's HH:MM:00", () => {
  assert.equal(shortTime(fullTime("07:30")), "07:30");
  assert.equal(fullTime("07:30"), "07:30:00");
});

test("a switch time whose level select shows no option is unread: blank, out of next and of the bar", () => {
  // web_server sends an unread select as "", its time as 00:00:00 and its switch as off.
  const live = states([[1, true, "06:30", LEVEL_2], [2, true, "08:00", LEVEL_4], [3, true, "07:00", ""]],
    `${P.switchTimePrefix}1`);

  const rows = programRows(PAIR, live, P, null);

  assert.deepEqual(rows.map(({ enabled, time, level }) => [enabled, time, level]), [
    [true, "06:30", LEVEL_2],
    [true, "08:00", LEVEL_4],
    [undefined, undefined, undefined],
  ]);
  assert.deepEqual(marks(rows), ["now", "next", null]);
  assert.deepEqual(programBar(rows, P), [
    { from: 0, to: 6 * HOUR + 30, level: 4 },
    { from: 6 * HOUR + 30, to: 8 * HOUR, level: 2 },
    { from: 8 * HOUR, to: DAY, level: 4 },
  ]);
});

test("an unread switch time keeps its fields blank while a write to it is in flight", () => {
  const live = states([[1, false, "00:00", ""]]);

  assert.equal(programRows(PAIR, live, P, programWrite(entry(1), "enabled", true))[0].enabled, undefined);
});

test("the bar draws each segment that runs a level: a normal level by its height, a mode in the mode colour", () => {
  const rows = programRows(PAIR, states([[1, true, "00:00", P.levelNames[P.offLevel]], [2, true, "06:00", LEVEL_2],
    [3, true, "12:00", P.levelNames[5]]]), P, null);

  assert.deepEqual(barSegments(rows, P), [
    { left: (100 * 6 * HOUR) / DAY, width: (100 * 6 * HOUR) / DAY, mode: false, opacity: 2 / P.maxNormalLevel },
    { left: (100 * 12 * HOUR) / DAY, width: (100 * 12 * HOUR) / DAY, mode: true, opacity: null },
  ]);
});

test("a time input writes, once it loses the focus, a complete time other than the one it showed on focus", () => {
  const shown = "06:30";

  assert.equal(timeToWrite("07:15", shown), "07:15");
  assert.equal(timeToWrite("06:30", shown), null);
  assert.equal(timeToWrite("", shown), null);
  assert.equal(timeToWrite("7:1", shown), null);
});

test("a switch time's controls are disabled while a write is in flight, the pair is gone or the field unread", () => {
  const row = { enabled: true, time: "06:30", level: undefined };
  const free = { pending: false, connected: true };

  assert.deepEqual(programControls(free, row), { enabled: false, time: false, level: true });
  assert.deepEqual(programControls({ ...free, pending: true }, row), { enabled: true, time: true, level: true });
  assert.deepEqual(programControls({ ...free, connected: false }, row), { enabled: true, time: true, level: true });
});

test("the bar's hour marks split the day in quarters, midnight at both ends", () => {
  const quarter = P.hoursPerDay / 4;

  assert.deepEqual(hourMarks(P), [0, quarter, 2 * quarter, 3 * quarter, P.hoursPerDay]);
});
