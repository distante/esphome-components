import { test } from "node:test";
import assert from "node:assert/strict";

import { FIXTURE_PROTOCOL as P, FIXTURE_STRINGS as S } from "./fixture_protocol.mjs";
import { fill, levelLabel, modeLabel, pairView, stateText, stepLevel } from "./pair_view.mjs";

const PAIR = {
  fan_number: 2,
  name: "Fan 2",
  fan: "fan/Fan 2",
  mode_text: "text_sensor/Mode 2",
  label_text: "text_sensor/Label 2",
  running_level: "text_sensor/Running 2",
};
const TOP = P.maxNormalLevel;

function states({ on = true, speed = 1, mode = P.normalMode, label, running } = {}) {
  const map = new Map([
    [PAIR.fan, { id: PAIR.fan, value: on, state: on ? "ON" : "OFF", speed_level: speed }],
    [PAIR.mode_text, { id: PAIR.mode_text, value: mode, state: mode }],
  ]);
  if (label !== undefined) {
    map.set(PAIR.label_text, { id: PAIR.label_text, value: label, state: label });
  }
  if (running !== undefined) {
    map.set(PAIR.running_level, { id: PAIR.running_level, value: running, state: running });
  }
  return map;
}

const view = (options, pending = null, pair = PAIR) => pairView(pair, states(options), P, pending);

test("a pair whose mode text hasn't arrived is not known yet", () => {
  const v = pairView(PAIR, new Map(), P, null);

  assert.equal(v.known, false);
  assert.equal(v.connected, false);
});

test("Normal fills the fan's speed", () => {
  const v = view({ speed: 2 });

  assert.equal(v.known, true);
  assert.equal(v.connected, true);
  assert.equal(v.mode, P.normalMode);
  assert.equal(v.level, 2);
  assert.equal(v.ring, null);
});

test("Off fills the off level", () => {
  const v = view({ on: false, mode: P.modeTextOff });

  assert.equal(v.level, P.offLevel);
  assert.equal(v.on, false);
});

test("a special mode fills no level", () => {
  assert.equal(view({ mode: P.modes[0], speed: TOP }).level, null);
});

test("a speed outside the normal levels fills no level", () => {
  assert.equal(view({ speed: TOP + 1 }).level, null);
});

test("Not Connected is known but not connected", () => {
  const v = view({ on: false, mode: P.modeTextNotConnected });

  assert.equal(v.known, true);
  assert.equal(v.connected, false);
});

test("in Automatik Zeit the running level gets the ring", () => {
  const v = view({ mode: P.automaticTimeMode, running: P.levelNames[2] });

  assert.equal(v.ring, 2);
  assert.equal(v.level, null);
});

test("a running level of off rings the off level", () => {
  assert.equal(view({ mode: P.automaticTimeMode, running: P.levelNames[P.offLevel] }).ring, P.offLevel);
});

test("a running level that is a mode or a word rings nothing", () => {
  assert.equal(view({ mode: P.automaticTimeMode, running: P.modes[0] }).ring, null);
  assert.equal(view({ mode: P.automaticTimeMode, running: "conflict" }).ring, null);
});

test("without a running level sensor there is no ring", () => {
  const { running_level, ...pair } = PAIR;

  assert.equal(view({ mode: P.automaticTimeMode, running: P.levelNames[2] }, null, pair).ring, null);
});

test("outside Automatik Zeit a stale running level rings nothing", () => {
  assert.equal(view({ mode: P.normalMode, running: P.levelNames[2] }).ring, null);
});

test("the panel's label names the pair, else the fan's name", () => {
  assert.equal(view({ label: "Bad" }).label, "Bad");
  assert.equal(view({ label: "" }).label, PAIR.name);
  assert.equal(view({}).label, PAIR.name);
});

test("a level write in flight shows its level in Normal at once", () => {
  const v = view({ mode: P.modes[0] }, { kind: "level", value: 1 });

  assert.equal(v.pending, true);
  assert.equal(v.level, 1);
  assert.equal(v.mode, P.normalMode);
  assert.equal(v.ring, null);
});

test("a level write of off shows Off", () => {
  const v = view({}, { kind: "level", value: P.offLevel });

  assert.equal(v.mode, P.modeTextOff);
  assert.equal(v.level, P.offLevel);
});

test("a mode write in flight shows its mode and no level", () => {
  const v = view({ speed: 2 }, { kind: "mode", value: P.modes[1] });

  assert.equal(v.pending, true);
  assert.equal(v.mode, P.modes[1]);
  assert.equal(v.level, null);
});

test("− and + step from the filled level, clamped to off and the top normal level", () => {
  assert.equal(stepLevel(view({ speed: 2 }), 1, P), 3);
  assert.equal(stepLevel(view({ speed: TOP }), 1, P), TOP);
  assert.equal(stepLevel(view({ on: false, mode: P.modeTextOff }), -1, P), P.offLevel);
  assert.equal(stepLevel(view({ on: false, mode: P.modeTextOff }), 1, P), 1);
});

test("in Automatik Zeit − and + step from the running level", () => {
  assert.equal(stepLevel(view({ mode: P.automaticTimeMode, speed: 1, running: P.levelNames[TOP] }), -1, P), TOP - 1);
});

test("in a mode − and + step from the fan's last normal speed, else from off", () => {
  assert.equal(stepLevel(view({ mode: P.modes[0], speed: 2 }), 1, P), 3);
  assert.equal(stepLevel(view({ mode: P.modes[0], speed: TOP + 1 }), 1, P), 1);
});

test("the state text names the level, the mode, off or not connected", () => {
  assert.equal(stateText(view({ speed: 2 }), P, S), "L2");
  assert.equal(stateText(view({ on: false, mode: P.modeTextOff }), P, S), S.off);
  assert.equal(stateText(view({ mode: P.modes[0] }), P, S), S.modes[P.modes[0]]);
  assert.equal(stateText(view({ mode: P.modeTextNotConnected }), P, S), S.not_connected);
  assert.equal(stateText(pairView(PAIR, new Map(), P, null), P, S), S.waiting);
});

test("in Automatik Zeit the state text adds the running level", () => {
  const v = view({ mode: P.automaticTimeMode, running: P.levelNames[2] });

  assert.equal(stateText(v, P, S), `${S.modes[P.automaticTimeMode]} · L2`);
});

test("a mode text the strings don't name shows as it is", () => {
  assert.equal(modeLabel("Unknown", P, S), "Unknown");
  assert.equal(modeLabel(P.modeTextOff, P, S), S.off);
});

test("levels are named off or by number", () => {
  assert.equal(levelLabel(P.offLevel, P, S), S.off);
  assert.equal(levelLabel(3, P, S), "L3");
});

test("fill replaces each named placeholder and leaves unknown ones", () => {
  assert.equal(fill("{a}-{b}-{a}-{c}", { a: 1, b: "x" }), "1-x-1-{c}");
});
