import { test } from "node:test";
import assert from "node:assert/strict";

import { FIXTURE_PROTOCOL as P, FIXTURE_STRINGS as S } from "./fixture_protocol.mjs";
import {
  FAILURE_WINDOW_MS,
  dropWrite,
  failureText,
  levelWrite,
  modeWrite,
  pendingWrite,
  settleWrites,
  startWrite,
  failWrite,
} from "./writes.mjs";

const PAIR = { fan_number: 3, fan: "fan/Living room/Fan ä", mode_text: "text_sensor/Mode 3" };
const T = 1000;

function states({ on = true, speed = 1, mode = P.normalMode } = {}) {
  return new Map([
    [PAIR.fan, { id: PAIR.fan, value: on, speed_level: speed }],
    [PAIR.mode_text, { id: PAIR.mode_text, state: mode }],
  ]);
}

test("a level turns the fan on at that speed through its REST URL, each id part percent-encoded", () => {
  assert.deepEqual(levelWrite(PAIR, 2, P), {
    kind: "level",
    value: 2,
    url: "/fan/Living%20room/Fan%20%C3%A4/turn_on?speed_level=2",
  });
});

test("the off level turns the fan off", () => {
  assert.equal(levelWrite(PAIR, P.offLevel, P).url, "/fan/Living%20room/Fan%20%C3%A4/turn_off");
});

test("a mode goes to the mode endpoint with the fan number and the encoded option", () => {
  assert.deepEqual(modeWrite(PAIR, "Big Boost&x", P), {
    kind: "mode",
    value: "Big Boost&x",
    url: `${P.modePath}?fan_number=3&mode=Big%20Boost%26x`,
  });
});

test("a write is pending until the live state shows it", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T).value, 2);

  settleWrites(writes, [PAIR], states({ speed: 2 }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T), null);
});

test("a level lands only once the mode text shows Normal too", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);

  settleWrites(writes, [PAIR], states({ speed: 2, mode: P.automaticTimeMode }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T).value, 2);
});

test("off lands when the fan is off and the mode text says Off", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, P.offLevel, P), states(), P, T);

  settleWrites(writes, [PAIR], states({ on: false, speed: 2, mode: P.modeTextOff }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T), null);
});

test("a mode lands when the mode text shows it", () => {
  const writes = new Map();
  startWrite(writes, PAIR, modeWrite(PAIR, P.modes[0], P), states(), P, T);

  settleWrites(writes, [PAIR], states({ mode: P.modes[0] }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T), null);
});

test("a write the live state already shows is not pending", () => {
  const writes = new Map();

  startWrite(writes, PAIR, levelWrite(PAIR, 1, P), states({ speed: 1 }), P, T);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T), null);
});

test("a write stops being pending when the failure window ends", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T + FAILURE_WINDOW_MS), null);
});

test("a failure within the window belongs to the write, landed or not, each time", () => {
  const writes = new Map();
  const write = modeWrite(PAIR, P.modes[0], P);
  startWrite(writes, PAIR, write, states(), P, T);
  settleWrites(writes, [PAIR], states({ mode: P.modes[0] }), P);

  assert.equal(failWrite(writes, PAIR.fan_number, T + 1), write);
  assert.equal(failWrite(writes, PAIR.fan_number, T + FAILURE_WINDOW_MS - 1), write);
});

test("a failure ends the write's spinner", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);

  failWrite(writes, PAIR.fan_number, T + 1);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T + 2), null);
});

test("a failure after a newer write belongs to the newer one", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);
  failWrite(writes, PAIR.fan_number, T + 1);
  const newer = levelWrite(PAIR, 3, P);

  startWrite(writes, PAIR, newer, states(), P, T + 2);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T + 3), newer);
  assert.equal(failWrite(writes, PAIR.fan_number, T + 4), newer);
});

test("a failure after the window, or for a pair this phone didn't write, belongs to no write", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);

  assert.equal(failWrite(writes, PAIR.fan_number + 1, T), null);
  assert.equal(failWrite(writes, PAIR.fan_number, T + FAILURE_WINDOW_MS), null);
});

test("a new write replaces the pair's earlier one", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, 2, P), states(), P, T);

  startWrite(writes, PAIR, levelWrite(PAIR, 3, P), states(), P, T + 1);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T + 1).value, 3);
});

test("the failure text names the pair, the write and the reason", () => {
  assert.equal(failureText("Bad", levelWrite(PAIR, 2, P), "refused", P, S), "Bad/L2/no");
  assert.equal(failureText("Bad", modeWrite(PAIR, P.modes[0], P), "timeout", P, S), "Bad/MODE boost/silent");
});

test("a reason the strings don't name shows as it is", () => {
  assert.equal(failureText("Bad", levelWrite(PAIR, 2, P), "odd", P, S), "Bad/L2/odd");
});

test("a dropped write is gone: not pending, no failure belongs to it", () => {
  const writes = new Map();
  const write = levelWrite(PAIR, 2, P);
  startWrite(writes, PAIR, write, states(), P, T);

  dropWrite(writes, PAIR.fan_number, write);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T), null);
  assert.equal(failWrite(writes, PAIR.fan_number, T), null);
});

test("dropping a write the pair's newer write replaced keeps the newer one", () => {
  const writes = new Map();
  const older = levelWrite(PAIR, 2, P);
  startWrite(writes, PAIR, older, states(), P, T);
  startWrite(writes, PAIR, levelWrite(PAIR, 3, P), states(), P, T);

  dropWrite(writes, PAIR.fan_number, older);

  assert.equal(pendingWrite(writes, PAIR.fan_number, T).value, 3);
});
