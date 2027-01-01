import { test } from "node:test";
import assert from "node:assert/strict";

import { EVENTS_GAP_MS, eventsConnecting, eventsHeard } from "./event_stream.mjs";
import { FIXTURE_PROTOCOL as P, fixtureStream as heard } from "./fixture_protocol.mjs";
import { failedPairWrite, pairEntityIds } from "./pair_events.mjs";
import { FAILURE_WINDOW_MS, expireWrites, levelWrite, startWrite } from "./writes.mjs";

const KITCHEN = {
  fan_number: 1,
  name: "Kitchen",
  fan: "fan/Kitchen",
  write_failed: "event/Kitchen write failed",
  mode_text: "text_sensor/Kitchen mode",
  running_level: "text_sensor/Plan/Kitchen running level",
  switch_times: [{ switch_time: 1, time: "time/Plan/Kitchen 1 time", level: "select/Plan/Kitchen 1 level" }],
};
const BATH = { fan_number: 2, name: "Bath", fan: "fan/Bath", write_failed: "event/Bath write failed" };
const [REFUSED] = P.failures;
const T = 1000;

test("the ids of the shown pairs are every entity id in their manifest entries, switch times too", () => {
  assert.deepEqual(
    pairEntityIds([KITCHEN, BATH]),
    new Set([
      KITCHEN.fan,
      KITCHEN.write_failed,
      KITCHEN.mode_text,
      KITCHEN.running_level,
      KITCHEN.switch_times[0].time,
      KITCHEN.switch_times[0].level,
      BATH.fan,
      BATH.write_failed,
    ]),
  );
});

test("a pair's name is no entity id, even one shaped like an id", () => {
  assert.deepEqual(pairEntityIds([{ ...BATH, name: "fan/Elsewhere" }]), new Set([BATH.fan, BATH.write_failed]));
});

function writesTo(pair, write, at) {
  const writes = new Map();
  startWrite(writes, pair, write, new Map(), P, at, heard(at));
  return writes;
}

test("a fired write_failed belongs to its pair and to this phone's write to it within the window", () => {
  const write = levelWrite(BATH, P.minNormalLevel, P);
  const writes = writesTo(BATH, write, T);

  const fired = { id: BATH.write_failed, type: REFUSED };

  assert.deepEqual(failedPairWrite([KITCHEN, BATH], writes, fired, P, heard(T + 1)), { pair: BATH, write });
});

test("a write_failed only time-program writes report belongs to no write", () => {
  const writes = writesTo(BATH, levelWrite(BATH, P.minNormalLevel, P), T);
  const fired = { id: BATH.write_failed, type: P.timeProgramFailure };

  assert.equal(failedPairWrite([KITCHEN, BATH], writes, fired, P, heard(T + 1)), null);
});

test("a write_failed of a pair this phone didn't write to, or after the window, belongs to nothing", () => {
  const writes = writesTo(BATH, levelWrite(BATH, P.minNormalLevel, P), T);
  const fired = { id: KITCHEN.write_failed, type: REFUSED };

  assert.equal(failedPairWrite([KITCHEN, BATH], writes, fired, P, heard(T + 1)), null);
  const late = { ...fired, id: BATH.write_failed };
  assert.equal(failedPairWrite([KITCHEN, BATH], writes, late, P, heard(T + FAILURE_WINDOW_MS)), null);
});

test("a write_failed queued behind a ping while the phone slept still belongs to this phone's write", () => {
  const write = levelWrite(BATH, P.minNormalLevel, P);
  const writes = writesTo(BATH, write, T);
  const stream = heard(T);
  const wake = T + FAILURE_WINDOW_MS + EVENTS_GAP_MS;

  eventsHeard(stream, wake);
  expireWrites(writes, stream);
  eventsHeard(stream, wake + 1);
  expireWrites(writes, stream);
  const fired = { id: BATH.write_failed, type: REFUSED };

  assert.deepEqual(failedPairWrite([KITCHEN, BATH], writes, fired, P, stream), { pair: BATH, write });
});

test("a write_failed after a gap or a reconnect belongs to nothing once the window ended on a live stream", () => {
  const end = T + FAILURE_WINDOW_MS;
  const resettles = {
    gap: (stream) => eventsHeard(stream, end + EVENTS_GAP_MS + 1),
    reconnect: (stream) => {
      eventsConnecting(stream, end + 1);
      stream.openSince = end + 2;
      eventsHeard(stream, end + 3);
    },
  };
  for (const [name, resettle] of Object.entries(resettles)) {
    const writes = writesTo(BATH, levelWrite(BATH, P.minNormalLevel, P), T);
    const stream = heard(end);
    expireWrites(writes, stream);
    resettle(stream);
    const fired = { id: BATH.write_failed, type: REFUSED };

    assert.equal(failedPairWrite([KITCHEN, BATH], writes, fired, P, stream), null, name);
  }
});

test("an event that is no shown pair's write_failed belongs to nothing", () => {
  const writes = writesTo(BATH, levelWrite(BATH, P.minNormalLevel, P), T);

  const fired = { id: "event/Other write failed", type: REFUSED };

  assert.equal(failedPairWrite([KITCHEN, BATH], writes, fired, P, heard(T)), null);
});
