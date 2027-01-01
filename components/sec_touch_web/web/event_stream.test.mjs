import { test } from "node:test";
import assert from "node:assert/strict";

import {
  EVENTS_GAP_MS,
  EVENTS_SETTLE_MS,
  EVENTS_SILENCE_MS,
  PING_INTERVAL_MS,
  deadlinePassed,
  eventStream,
  eventsConnecting,
  eventsHeard,
  eventsReconnectDue,
} from "./event_stream.mjs";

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

/** A stream open since long before the deadline, whose messages came a ping interval apart at most, up to `last`. */
function liveUpTo(last) {
  const stream = eventStream();
  eventsConnecting(stream, LONG_OPEN);
  stream.openSince = LONG_OPEN;
  for (let at = LONG_OPEN; at < last; at += PING_INTERVAL_MS) {
    eventsHeard(stream, at);
  }
  eventsHeard(stream, last);
  return stream;
}

test("messages a ping interval apart keep the stream settled: the next one after the deadline passes it", () => {
  const stream = liveUpTo(DEADLINE - 1);

  eventsHeard(stream, DEADLINE - 1 + PING_INTERVAL_MS);

  assert.equal(stream.openSince, LONG_OPEN);
  assert.equal(deadlinePassed(DEADLINE, stream), true);
});

test("a backlog message heard after a gap passes no deadline; a message once the backlog drained does", () => {
  const stream = liveUpTo(DEADLINE - PING_INTERVAL_MS);
  const wake = DEADLINE + 10 * EVENTS_GAP_MS;

  eventsHeard(stream, wake);
  eventsHeard(stream, wake + 1);

  assert.equal(deadlinePassed(DEADLINE, stream), false);

  eventsHeard(stream, wake + EVENTS_SETTLE_MS);

  assert.equal(deadlinePassed(DEADLINE, stream), true);
});

test("a gap no longer than EVENTS_GAP_MS settles nothing anew", () => {
  const stream = liveUpTo(DEADLINE - 1);

  eventsHeard(stream, DEADLINE - 1 + EVENTS_GAP_MS);

  assert.equal(deadlinePassed(DEADLINE, stream), true);
});

/** A stream open since LONG_OPEN that sent nothing yet. */
function openedSilent() {
  const stream = eventStream();
  eventsConnecting(stream, LONG_OPEN);
  stream.openSince = LONG_OPEN;
  return stream;
}

test("the first message within EVENTS_GAP_MS of the open keeps the stream settling from the open", () => {
  const stream = openedSilent();

  eventsHeard(stream, LONG_OPEN + EVENTS_SETTLE_MS);

  assert.equal(stream.openSince, LONG_OPEN);
});

test("the first message later than EVENTS_GAP_MS after the open settles anew: the page may not have run", () => {
  const stream = openedSilent();
  const late = LONG_OPEN + EVENTS_GAP_MS + 1;

  eventsHeard(stream, late);

  assert.equal(stream.openSince, late);
});

test("a message on a closed stream leaves it closed", () => {
  const stream = liveUpTo(DEADLINE - PING_INTERVAL_MS);
  stream.openSince = null;

  eventsHeard(stream, DEADLINE + 10 * EVENTS_GAP_MS);

  assert.equal(stream.openSince, null);
});

test("a gap is longer than a ping interval, and a silence that reconnects longer than a gap", () => {
  assert.ok(EVENTS_GAP_MS > PING_INTERVAL_MS);
  assert.ok(EVENTS_SILENCE_MS > EVENTS_GAP_MS);
});

/** Calls eventsReconnectDue every ping interval from `from` to `to`, and returns its answers. */
function checks(stream, from, to, closed = false) {
  const answers = [];
  for (let at = from; at <= to; at += PING_INTERVAL_MS) {
    answers.push(eventsReconnectDue(stream, closed, at));
  }
  return answers;
}

test("a stream that keeps sending is never reconnected", () => {
  const stream = eventStream();
  eventsConnecting(stream, 0);
  stream.openSince = 0;

  for (let at = 0; at <= 10 * EVENTS_SILENCE_MS; at += PING_INTERVAL_MS) {
    eventsHeard(stream, at);
    assert.equal(eventsReconnectDue(stream, false, at), false, at);
  }
});

test("a stream that stays open but silent while the page runs reconnects once silent EVENTS_SILENCE_MS", () => {
  const stream = eventStream();
  eventsConnecting(stream, 0);
  stream.openSince = 0;
  eventsHeard(stream, 0);

  checks(stream, 0, EVENTS_SILENCE_MS - 1);

  assert.equal(eventsReconnectDue(stream, false, EVENTS_SILENCE_MS), false);
  assert.equal(eventsReconnectDue(stream, false, EVENTS_SILENCE_MS + 1), true);
});

test("a stream the browser closed reconnects at once", () => {
  const stream = eventStream();
  eventsConnecting(stream, 0);
  eventsHeard(stream, 0);

  assert.equal(eventsReconnectDue(stream, true, 1), true);
});

test("a stream opened anew gets EVENTS_SILENCE_MS to send, and closes until it opens", () => {
  const stream = eventStream();
  eventsConnecting(stream, 0);
  stream.openSince = 0;
  const reconnect = 10 * EVENTS_SILENCE_MS;
  checks(stream, 0, reconnect - 1);

  eventsConnecting(stream, reconnect);

  assert.equal(stream.openSince, null);
  assert.deepEqual(checks(stream, reconnect, reconnect + EVENTS_SILENCE_MS).includes(true), false);
  assert.equal(eventsReconnectDue(stream, false, reconnect + EVENTS_SILENCE_MS + 1), true);
});

test("after the page didn't run, the silence counts from its first check, so a backlog can still come", () => {
  const stream = eventStream();
  eventsConnecting(stream, 0);
  stream.openSince = 0;
  eventsHeard(stream, 0);
  eventsReconnectDue(stream, false, 0);
  const wake = 10 * EVENTS_SILENCE_MS;

  assert.deepEqual(checks(stream, wake, wake + EVENTS_SILENCE_MS).includes(true), false);
  assert.equal(eventsReconnectDue(stream, false, wake + EVENTS_SILENCE_MS + PING_INTERVAL_MS), true);
});

test("a first check long after the connect counts from the check too: the page didn't run in between", () => {
  const stream = eventStream();
  eventsConnecting(stream, 0);
  stream.openSince = 0;
  eventsHeard(stream, 0);
  const wake = 10 * EVENTS_SILENCE_MS;

  assert.equal(eventsReconnectDue(stream, false, wake), false);
});
