/**
 * How often web_server pings /events (`set_interval(10000, …)` in web_server.cpp's setup): a live stream sends a
 * message, a state or a ping, at least this often.
 */
export const PING_INTERVAL_MS = 10000;

/**
 * How long /events must have been open before the page judges a deadline from it: web_server sends every entity's
 * state right after a connect, and a page that slept gets the states it missed only once /events is back.
 *
 * deadlinePassed ends a deadline at most PING_INTERVAL_MS after it on a live stream, and at most EVENTS_SETTLE_MS
 * plus that after /events reconnects or hands over a backlog (EVENTS_GAP_MS).
 */
export const EVENTS_SETTLE_MS = 5000;

/**
 * A gap between two messages longer than a ping interval, with a margin for a late ping: the page didn't run, or
 * the phone slept, in between, and what comes next may be a backlog the browser queued meanwhile.
 */
export const EVENTS_GAP_MS = (3 * PING_INTERVAL_MS) / 2;

/**
 * How long /events may stay silent while the page runs before the page opens it again: after a device reboot or a
 * Wi-Fi roam the browser can keep a half-open stream that raises no error and delivers nothing.
 */
export const EVENTS_SILENCE_MS = (5 * PING_INTERVAL_MS) / 2;

/**
 * What the page knows of /events, in ms: since when it is open (`openSince`, null while closed), when the last
 * message, a state or a ping, came (`heardAt`), since when the page watches it for silence (`watchedFrom`) and when
 * it last did (`checkedAt`).
 */
export function eventStream() {
  return { openSince: null, heardAt: null, watchedFrom: null, checkedAt: null };
}

/**
 * Notes a message `now`, on every message /events sends. A message after an EVENTS_GAP_MS gap, since the last message
 * or since the open before any, settles anew.
 */
export function eventsHeard(stream, now) {
  if (stream.openSince !== null && now - (stream.heardAt ?? stream.openSince) > EVENTS_GAP_MS) {
    stream.openSince = now;
  }
  stream.heardAt = now;
}

/** Notes the page opening /events anew at `now`: closed until it opens, and silent from `now` on, as checked then. */
export function eventsConnecting(stream, now) {
  stream.openSince = null;
  stream.watchedFrom = now;
  stream.checkedAt = now;
}

/** Notes /events opening at `now`, when the browser reports it open. */
export function eventsOpened(stream, now) {
  stream.openSince = now;
}

/**
 * Whether the page should open /events anew at `now`, with `closed` whether the browser gave it up: closed, or
 * silent for EVENTS_SILENCE_MS while the page ran. The page calls it every PING_INTERVAL_MS; a call later than
 * EVENTS_GAP_MS after the one before shows the page didn't run, and the silence counts from that call.
 */
export function eventsReconnectDue(stream, closed, now) {
  if (stream.checkedAt !== null && now - stream.checkedAt > EVENTS_GAP_MS) {
    stream.watchedFrom = now;
  }
  stream.checkedAt = now;
  return closed || now - Math.max(stream.heardAt ?? -Infinity, stream.watchedFrom ?? -Infinity) > EVENTS_SILENCE_MS;
}

/**
 * Whether /events shows `deadline` (ms) passed with nothing the page waits for still on its way: a message came after
 * it, on a stream open EVENTS_SETTLE_MS by then. Only a message shows the stream live: after a sleep the browser can
 * keep a dead /events open with no error, and a timer due during the sleep runs before the reconnect brings what the
 * page missed.
 */
export function deadlinePassed(deadline, stream) {
  const { openSince, heardAt } = stream;
  return openSince !== null && heardAt !== null && heardAt >= Math.max(deadline, openSince + EVENTS_SETTLE_MS);
}
