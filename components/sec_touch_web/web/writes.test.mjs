import { test } from "node:test";
import assert from "node:assert/strict";

import { EVENTS_GAP_MS, EVENTS_SETTLE_MS, eventsConnecting, eventsHeard } from "./event_stream.mjs";
import {
  FIXTURE_PROTOCOL as P,
  FIXTURE_STRINGS as S,
  fixtureStates,
  fixtureStream as heard,
} from "./fixture_protocol.mjs";
import { fill } from "./pair_view.mjs";
import { fullTime, switchTimeFieldLabel } from "./program_view.mjs";
import {
  FAILURE_WINDOW_MS,
  dropEntry,
  dropWrite,
  expireWrites,
  failureText,
  levelWrite,
  modeWrite,
  pendingLook,
  pendingWrite,
  programWrite,
  replaceEntry,
  settleWrites,
  startWrite,
  failWrite,
} from "./writes.mjs";

const PAIR = { fan_number: 3, fan: "fan/Living room/Fan ä", mode_text: "text_sensor/Mode 3" };
const MIN = P.minNormalLevel;
const TOP = P.maxNormalLevel;
const [REFUSED, TIMEOUT] = P.failures;
const T = 1000;

const states = (options) => fixtureStates(PAIR, options);

test("an entry replaces the earlier one of its key; dropping it brings that one back, once", () => {
  const map = new Map();
  replaceEntry(map, "k", { n: 1 });
  const middle = replaceEntry(map, "k", { n: 2 });
  const newest = replaceEntry(map, "k", { n: 3 });

  assert.equal(map.get("k"), newest);

  dropEntry(map, "k", newest);

  assert.equal(map.get("k"), middle);

  dropEntry(map, "k", middle);

  assert.equal(map.has("k"), false);
});

test("dropping an entry a newer one replaced keeps the newer one", () => {
  const map = new Map();
  const older = replaceEntry(map, "k", { n: 1 });
  const newer = replaceEntry(map, "k", { n: 2 });

  dropEntry(map, "k", older);

  assert.equal(map.get("k"), newer);
});

test("an earlier entry keepEarlier turns down is not brought back", () => {
  const map = new Map();
  replaceEntry(map, "k", { n: 1 });
  const newer = replaceEntry(map, "k", { n: 2 }, (earlier) => earlier.n !== 1);

  dropEntry(map, "k", newer);

  assert.equal(map.has("k"), false);
});

test("a level turns the fan on at that speed through its REST URL, each id part percent-encoded", () => {
  assert.deepEqual(levelWrite(PAIR, MIN, P), {
    kind: "level",
    value: MIN,
    url: `/fan/Living%20room/Fan%20%C3%A4/turn_on?speed_level=${MIN}`,
  });
});

test("the off level turns the fan off", () => {
  assert.equal(levelWrite(PAIR, P.offLevel, P).url, "/fan/Living%20room/Fan%20%C3%A4/turn_off");
});

test("a mode goes to the mode endpoint with the fan number and the encoded option", () => {
  assert.deepEqual(modeWrite(PAIR, "Big Boost&x", P), {
    kind: "mode",
    value: "Big Boost&x",
    url: `${P.modePath}?${P.modeFanNumberKey}=${PAIR.fan_number}&${P.modeKey}=Big%20Boost%26x`,
  });
});

test("a write is pending until the live state shows it", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)).value, TOP);

  settleWrites(writes, [PAIR], states({ speed: TOP }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)), null);
});

test("a level lands only once the mode text shows Normal too", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));

  settleWrites(writes, [PAIR], states({ speed: TOP, mode: P.automaticTimeMode }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)).value, TOP);
});

test("off lands when the fan is off and the mode text says Off", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, P.offLevel, P), states(), P, T, heard(T));

  settleWrites(writes, [PAIR], states({ on: false, speed: TOP, mode: P.modeTextOff }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)), null);
});

test("a mode lands when the mode text shows it", () => {
  const writes = new Map();
  startWrite(writes, PAIR, modeWrite(PAIR, P.modes[0], P), states(), P, T, heard(T));

  settleWrites(writes, [PAIR], states({ mode: P.modes[0] }), P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)), null);
});

test("a write the live state already shows is not pending", () => {
  const writes = new Map();

  startWrite(writes, PAIR, levelWrite(PAIR, MIN, P), states({ speed: MIN }), P, T, heard(T));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)), null);
});

test("a write stops being pending when the failure window ends", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + FAILURE_WINDOW_MS)), null);
});

test("the pending look changes when a pair's write lands or its window ends, and only then", () => {
  const writes = new Map();
  const other = { ...PAIR, fan_number: PAIR.fan_number + 1 };
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));
  const pending = pendingLook(writes, [PAIR, other], heard(T));

  assert.notEqual(pending, pendingLook(writes, [PAIR, other], heard(T + FAILURE_WINDOW_MS)));
  assert.equal(pending, pendingLook(writes, [PAIR, other], heard(T + FAILURE_WINDOW_MS - 1)));

  settleWrites(writes, [PAIR], states({ speed: TOP }), P);

  assert.notEqual(pending, pendingLook(writes, [PAIR, other], heard(T)));
});

test("a failure within the window belongs to the write, landed or not, each time", () => {
  const writes = new Map();
  const write = modeWrite(PAIR, P.modes[0], P);
  startWrite(writes, PAIR, write, states(), P, T, heard(T));
  settleWrites(writes, [PAIR], states({ mode: P.modes[0] }), P);

  assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T + 1)), write);
  assert.equal(failWrite(writes, PAIR.fan_number, TIMEOUT, P, heard(T + FAILURE_WINDOW_MS - 1)), write);
});

test("a failure ends the write's spinner", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));

  failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T + 1));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + 2)), null);
});

test("a failure only time-program writes report belongs to no level or mode write and keeps its spinner", () => {
  const writes = new Map();
  const write = levelWrite(PAIR, TOP, P);
  startWrite(writes, PAIR, write, states(), P, T, heard(T));

  assert.equal(failWrite(writes, PAIR.fan_number, P.timeProgramFailure, P, heard(T + 1)), null);
  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + 2)), write);
});

test("a failure after a newer write belongs to the newer one", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, MIN, P), states(), P, T, heard(T));
  failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T + 1));
  const newer = levelWrite(PAIR, TOP, P);

  startWrite(writes, PAIR, newer, states(), P, T + 2, heard(T + 2));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + 3)), newer);
  assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T + 4)), newer);
});

test("a failure that comes on a reconnect past the window's time, before /events settled, belongs to the write", () => {
  const writes = new Map();
  const write = levelWrite(PAIR, TOP, P);
  startWrite(writes, PAIR, write, states(), P, T, heard(T));
  const reopened = T + FAILURE_WINDOW_MS + P.msPerMinute;

  assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, { openSince: reopened, heardAt: reopened }), write);
});

test("a failure after the window, or for a pair this phone didn't write, belongs to no write", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));

  assert.equal(failWrite(writes, PAIR.fan_number + 1, REFUSED, P, heard(T)), null);
  assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T + FAILURE_WINDOW_MS)), null);
});

test("a new write replaces the pair's earlier one", () => {
  const writes = new Map();
  startWrite(writes, PAIR, levelWrite(PAIR, MIN, P), states(), P, T, heard(T));

  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T + 1, heard(T + 1));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + 1)).value, TOP);
});

test("the failure text names the pair, the write and the reason", () => {
  const label = "Bad";
  const level = fill(S.toast, { pair: label, what: fill(S.level_n, { level: MIN }), reason: S.failures[REFUSED] });
  const mode = fill(S.toast, {
    pair: label,
    what: `${S.mode} ${S.modes[P.modes[0]]}`,
    reason: S.failures[TIMEOUT],
  });

  assert.equal(failureText(label, levelWrite(PAIR, MIN, P), REFUSED, P, S), level);
  assert.equal(failureText(label, modeWrite(PAIR, P.modes[0], P), TIMEOUT, P, S), mode);
});

test("a reason the strings don't name shows as it is", () => {
  const label = "Bad";
  const reason = "odd";

  assert.equal(
    failureText(label, levelWrite(PAIR, MIN, P), reason, P, S),
    fill(S.toast, { pair: label, what: fill(S.level_n, { level: MIN }), reason }),
  );
});

test("a dropped write is gone: not pending, no failure belongs to it", () => {
  const writes = new Map();
  const write = levelWrite(PAIR, TOP, P);
  startWrite(writes, PAIR, write, states(), P, T, heard(T));

  dropWrite(writes, PAIR.fan_number, write);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)), null);
  assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T)), null);
});

test("dropping a write the pair's newer write replaced keeps the newer one", () => {
  const writes = new Map();
  const older = levelWrite(PAIR, MIN, P);
  startWrite(writes, PAIR, older, states(), P, T, heard(T));
  startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));

  dropWrite(writes, PAIR.fan_number, older);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)).value, TOP);
});

test("dropping the pair's newer write brings back the earlier one it replaced: pending, failures belong to it", () => {
  const writes = new Map();
  const earlier = modeWrite(PAIR, P.modes[0], P);
  const newer = levelWrite(PAIR, TOP, P);
  startWrite(writes, PAIR, earlier, states(), P, T, heard(T));
  startWrite(writes, PAIR, newer, states(), P, T + 1, heard(T + 1));

  dropWrite(writes, PAIR.fan_number, newer);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + 2)), earlier);
  assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, heard(T + 2)), earlier);
});

test("an earlier write whose window ended by the newer write is not brought back", () => {
  const writes = new Map();
  const newer = levelWrite(PAIR, TOP, P);
  startWrite(writes, PAIR, levelWrite(PAIR, MIN, P), states(), P, T, heard(T));
  startWrite(writes, PAIR, newer, states(), P, T + FAILURE_WINDOW_MS, heard(T + FAILURE_WINDOW_MS));

  dropWrite(writes, PAIR.fan_number, newer);

  assert.equal(writes.has(PAIR.fan_number), false);
});

test("only the last earlier write comes back: dropping it too forgets the pair's writes", () => {
  const writes = new Map();
  const middle = levelWrite(PAIR, TOP, P);
  const newest = modeWrite(PAIR, P.modes[0], P);
  startWrite(writes, PAIR, levelWrite(PAIR, MIN, P), states(), P, T, heard(T));
  startWrite(writes, PAIR, middle, states(), P, T + 1, heard(T + 1));
  startWrite(writes, PAIR, newest, states(), P, T + 2, heard(T + 2));

  dropWrite(writes, PAIR.fan_number, newest);
  dropWrite(writes, PAIR.fan_number, middle);

  assert.equal(writes.has(PAIR.fan_number), false);
});

/**
 * /events as the page knows it right after the window of a write at T ended on a live stream and expireWrites ran,
 * then after `resettle`: a message after a gap, or a reconnect.
 */
function ended(writes, resettle) {
  const end = T + FAILURE_WINDOW_MS;
  const stream = heard(end);
  expireWrites(writes, stream);
  resettle(stream, end);
  return stream;
}

const RESETTLES = {
  gap: (stream, end) => eventsHeard(stream, end + EVENTS_GAP_MS + 1),
  reconnect: (stream, end) => {
    eventsConnecting(stream, end + 1);
    stream.openSince = end + 2;
    eventsHeard(stream, end + 3);
  },
};

test("a write whose window ended on a live stream stays ended after a gap or a reconnect, landed or not", () => {
  for (const [name, resettle] of Object.entries(RESETTLES)) {
    for (const speed of [MIN, TOP]) {
      const writes = new Map();
      startWrite(writes, PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));
      settleWrites(writes, [PAIR], states({ speed }), P);
      const stream = ended(writes, resettle);

      assert.equal(pendingWrite(writes, PAIR.fan_number, stream), null, name);
      assert.equal(failWrite(writes, PAIR.fan_number, REFUSED, P, stream), null, name);
      const newer = levelWrite(PAIR, MIN, P);
      startWrite(writes, PAIR, newer, states(), P, stream.heardAt, stream);
      dropWrite(writes, PAIR.fan_number, newer);
      assert.equal(writes.has(PAIR.fan_number), false, name);
    }
  }
});

test("expiring keeps a write whose window is open", () => {
  const writes = new Map();
  const write = levelWrite(PAIR, TOP, P);
  startWrite(writes, PAIR, write, states(), P, T, heard(T));

  expireWrites(writes, heard(T + FAILURE_WINDOW_MS - 1));

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + FAILURE_WINDOW_MS - 1)), write);
});

const ENTRY = {
  switch_time: 2,
  enabled: "switch/Bad Zeit/Switch time 2 enabled",
  time: "time/Bad Zeit/Switch time 2 time",
  level: "select/Bad Zeit/Switch time 2 level",
};
const PROGRAM_PAIR = { ...PAIR, switch_times: [ENTRY] };
const [, , UNMASKED] = P.failures;

test("a write keeps its pending value past the window until /events, open a while, sends a message after it", () => {
  for (const write of [levelWrite(PAIR, TOP, P), programWrite(ENTRY, "time", "07:30")]) {
    const writes = new Map();
    startWrite(writes, PROGRAM_PAIR, write, states(), P, T, heard(T));
    const end = T + FAILURE_WINDOW_MS;
    const reopened = end + P.msPerMinute;

    assert.equal(pendingWrite(writes, PAIR.fan_number, heard(end - 1)), write, write.kind);
    assert.equal(pendingWrite(writes, PAIR.fan_number, { openSince: null, heardAt: end }), write, write.kind);
    const unsettled = { openSince: reopened, heardAt: reopened + EVENTS_SETTLE_MS - 1 };
    assert.equal(pendingWrite(writes, PAIR.fan_number, unsettled), write, write.kind);
    const settled = { openSince: reopened, heardAt: reopened + EVENTS_SETTLE_MS };
    assert.equal(pendingWrite(writes, PAIR.fan_number, settled), null, write.kind);
  }
});

test("a switch time's enabled switch turns on or off through its REST URL", () => {
  assert.deepEqual(programWrite(ENTRY, "enabled", true), {
    kind: "program",
    field: "enabled",
    switchTime: ENTRY.switch_time,
    id: ENTRY.enabled,
    value: true,
    url: "/switch/Bad%20Zeit/Switch%20time%202%20enabled/turn_on",
  });
  assert.equal(programWrite(ENTRY, "enabled", false).url, "/switch/Bad%20Zeit/Switch%20time%202%20enabled/turn_off");
});

test("a switch time's time is set as HH:MM, and its level as the encoded select option", () => {
  assert.equal(programWrite(ENTRY, "time", "07:30").url, "/time/Bad%20Zeit/Switch%20time%202%20time/set?value=07%3A30");
  assert.equal(programWrite(ENTRY, "level", "level 2&x").url,
    "/select/Bad%20Zeit/Switch%20time%202%20level/set?option=level%202%26x");
});

test("a switch time write lands once its entity shows the value: a switch its value, a time its HH:MM", () => {
  for (const [field, value, shown] of [
    ["enabled", true, { value: true, state: "ON" }],
    ["time", "07:30", { value: fullTime("07:30"), state: fullTime("07:30") }],
    ["level", P.levelNames[MIN], { value: P.levelNames[MIN], state: P.levelNames[MIN] }],
  ]) {
    const writes = new Map();
    const live = states();
    startWrite(writes, PROGRAM_PAIR, programWrite(ENTRY, field, value), live, P, T, heard(T));

    assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)).value, value, field);

    live.set(ENTRY[field], { id: ENTRY[field], ...shown });
    settleWrites(writes, [PROGRAM_PAIR], live, P);

    assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)), null, field);
  }
});

test("a switch time write doesn't land on another time with the same hour", () => {
  const writes = new Map();
  const live = states();
  startWrite(writes, PROGRAM_PAIR, programWrite(ENTRY, "time", "07:30"), live, P, T, heard(T));

  live.set(ENTRY.time, { id: ENTRY.time, value: fullTime("07:31"), state: fullTime("07:31") });
  settleWrites(writes, [PROGRAM_PAIR], live, P);

  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T)).value, "07:30");
});

test("the time-program failure belongs to a switch time's enabled write, the only one that writes the mask", () => {
  const writes = new Map();
  const write = programWrite(ENTRY, "enabled", true);
  startWrite(writes, PROGRAM_PAIR, write, states(), P, T, heard(T));

  assert.equal(failWrite(writes, PAIR.fan_number, UNMASKED, P, heard(T)), write);

  for (const [field, value] of [["time", "07:30"], ["level", P.levelNames[MIN]]]) {
    const other = new Map();
    const otherWrite = programWrite(ENTRY, field, value);
    startWrite(other, PROGRAM_PAIR, otherWrite, states(), P, T, heard(T));

    assert.equal(failWrite(other, PAIR.fan_number, UNMASKED, P, heard(T + 1)), null, field);
    assert.equal(pendingWrite(other, PAIR.fan_number, heard(T + 2)), otherWrite, field);
  }
});

test("the time-program failure belongs to an enabled write a time or level write replaced within its window", () => {
  const writes = new Map();
  const enabled = programWrite(ENTRY, "enabled", true);
  const time = programWrite(ENTRY, "time", "07:30");
  startWrite(writes, PROGRAM_PAIR, enabled, states(), P, T, heard(T));
  startWrite(writes, PROGRAM_PAIR, time, states(), P, T + 1, heard(T + 1));

  assert.equal(failWrite(writes, PAIR.fan_number, UNMASKED, P, heard(T + 2)), enabled);
  assert.equal(pendingWrite(writes, PAIR.fan_number, heard(T + 3)), time);
  assert.equal(failWrite(writes, PAIR.fan_number, UNMASKED, P, heard(T + FAILURE_WINDOW_MS)), null);
});

test("an enabled write whose window ended on a live stream stays ended after a gap or a reconnect", () => {
  for (const [name, resettle] of Object.entries(RESETTLES)) {
    const writes = new Map();
    const time = programWrite(ENTRY, "time", "07:30");
    startWrite(writes, PROGRAM_PAIR, programWrite(ENTRY, "enabled", true), states(), P, T, heard(T));
    startWrite(writes, PROGRAM_PAIR, time, states(), P, T + 1, heard(T + 1));
    const stream = ended(writes, resettle);

    assert.equal(failWrite(writes, PAIR.fan_number, UNMASKED, P, stream), null, name);
    assert.equal(pendingWrite(writes, PAIR.fan_number, stream), time, name);
  }
});

test("the time-program failure doesn't belong to a replaced level write", () => {
  const writes = new Map();
  startWrite(writes, PROGRAM_PAIR, levelWrite(PAIR, TOP, P), states(), P, T, heard(T));
  startWrite(writes, PROGRAM_PAIR, programWrite(ENTRY, "time", "07:30"), states(), P, T + 1, heard(T + 1));

  assert.equal(failWrite(writes, PAIR.fan_number, UNMASKED, P, heard(T + 2)), null);
});

test("a switch time write's toast names the switch time and its field", () => {
  const strings = { ...S, switch_time_n: "ST{n}", fields: { enabled: "on?", time: "when", level: "how" } };

  const what = switchTimeFieldLabel(ENTRY.switch_time, "time", strings);

  assert.equal(failureText("Bad", programWrite(ENTRY, "time", "07:30"), TIMEOUT, P, strings),
    fill(S.toast, { pair: "Bad", what, reason: S.failures[TIMEOUT] }));
});
