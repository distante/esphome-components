import { test } from "node:test";
import assert from "node:assert/strict";

import { EVENTS_SETTLE_MS, deadlinePassed, eventStream } from "./event_stream.mjs";

const DEADLINE = 100000;
const LONG_OPEN = DEADLINE - 10 * EVENTS_SETTLE_MS;

test("a deadline passes with the first message after it, on a stream open a while", () => {
  assert.equal(deadlinePassed(DEADLINE, { openSince: LONG_OPEN, heardAt: DEADLINE - 1 }), false);
  assert.equal(deadlinePassed(DEADLINE, { openSince: LONG_OPEN, heardAt: DEADLINE }), true);
});

test("a stream that stays open but sends nothing after the deadline passes no deadline, however late it is", () => {
  const silent = { openSince: LONG_OPEN, heardAt: DEADLINE - 1 };

  assert.equal(deadlinePassed(DEADLINE, silent), false);
});

test("a closed stream passes no deadline, nor one before the page hears /events", () => {
  assert.equal(deadlinePassed(DEADLINE, { openSince: null, heardAt: DEADLINE + 1 }), false);
  assert.equal(deadlinePassed(DEADLINE, eventStream()), false);
});

test("after a reconnect a deadline passes only with a message once the stream has been open a while", () => {
  const open = DEADLINE + 60000;

  assert.equal(deadlinePassed(DEADLINE, { openSince: open, heardAt: open }), false);
  assert.equal(deadlinePassed(DEADLINE, { openSince: open, heardAt: open + EVENTS_SETTLE_MS - 1 }), false);
  assert.equal(deadlinePassed(DEADLINE, { openSince: open, heardAt: open + EVENTS_SETTLE_MS }), true);
});
