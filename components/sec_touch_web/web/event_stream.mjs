/**
 * How long /events must have been open before the page judges a deadline from it: web_server sends every entity's
 * state right after a connect, and a page that slept gets the states it missed only once /events is back.
 *
 * web_server also pings /events every 10 s, so deadlinePassed ends a deadline at most that long after it on a live
 * stream, and at most EVENTS_SETTLE_MS plus that after /events reconnects.
 */
export const EVENTS_SETTLE_MS = 5000;

/**
 * What the page knows of /events: since when it is open (`openSince`, null while closed) and when the last message,
 * a state or a ping, came (`heardAt`), in ms.
 */
export function eventStream() {
  return { openSince: null, heardAt: null };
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
