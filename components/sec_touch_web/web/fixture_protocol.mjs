/**
 * Test fixture only, never imported by the page: a small protocol in the shape protocol.mjs has (control_page.py),
 * with made-up values so the `node --test` suites don't lean on the real ones.
 */

import { EVENTS_GAP_MS, eventsConnecting, eventsHeard, eventsOpened } from "./event_stream.mjs";
import { expireWrites } from "./writes.mjs";

export const FIXTURE_PROTOCOL = {
  modePath: "/x/mode",
  modeFanNumberKey: "pair",
  modeKey: "option",
  offLevel: 0,
  minNormalLevel: 2,
  maxNormalLevel: 4,
  levelNames: { 0: "off", 2: "level 2", 3: "level 3", 4: "level 4", 5: "Boost", 6: "Clock", 255: "gone" },
  modes: ["Boost", "Clock"],
  normalMode: "Usual",
  automaticTimeMode: "Clock",
  modeTextOff: "Off",
  modeTextNotConnected: "Gone",
  modeTextUnknown: "Huh",
  failures: ["refused", "timeout", "unmasked", "unkept"],
  timeProgramFailure: "unmasked",
  notKeptFailure: "unkept",
  switchTimePrefix: "slot ",
  // The real units: the pages compute with the phone's Date, which counts in them.
  msPerS: 1000,
  msPerMinute: 60000,
  minutesPerHour: 60,
  hoursPerDay: 24,
  lateClockReadMs: 3000,
  taskTimeoutMs: 1500,
};

/**
 * Made-up state words the live-state entities publish in place of a switch time or level (time_program_live_words.h):
 * the page reads none of them, so they stay out of the protocol.
 */
export const FIXTURE_LIVE_STATE_WORDS = ["idle", "stalled", "clash"];

/** Strings in the shape web/strings/<language>.json has, for the fixture protocol. */
export const FIXTURE_STRINGS = {
  off: "OFF",
  not_connected: "NC",
  waiting: "WAIT",
  level_n: "L{level}",
  level: "LEVEL",
  mode: "MODE",
  modes: { Usual: "usual", Boost: "boost", Clock: "clock" },
  failures: { refused: "no", timeout: "silent", unmasked: "unmasked", unkept: "unkept" },
  unsent: "unsent",
  toast: "{pair}/{what}/{reason}",
  no_pairs: "NONE",
  all_hidden: "HIDDEN",
  on: "ON",
  drift: "{drift} s",
  summer: "SUMMER",
  panel: "PANEL",
  sync: "SYNC",
  clock_unchanged: "unchanged",
};

/** An /events stream (event_stream.mjs) open since long before, whose last message came at `heardAt`. */
export function fixtureStream(heardAt) {
  return { openSince: -Infinity, heardAt };
}

/** The ways /events settles anew after `at` on `stream` (event_stream.mjs): a message after a gap, or a reconnect. */
export const FIXTURE_RESETTLES = {
  gap: (stream, at) => eventsHeard(stream, at + EVENTS_GAP_MS + 1),
  reconnect: (stream, at) => {
    eventsConnecting(stream, at + 1);
    eventsOpened(stream, at + 2);
    eventsHeard(stream, at + 3);
  },
};

/**
 * /events as the page knows it after the window of a write in `writes` ended at `end` on a live stream and
 * expireWrites ran, then after `resettle` (FIXTURE_RESETTLES).
 */
export function fixtureEndedStream(writes, end, resettle) {
  const stream = fixtureStream(end);
  expireWrites(writes, stream);
  resettle(stream, end);
  return stream;
}

/** A /events state of entity `id` showing `value`. */
export function fixtureState(id, value) {
  return { id, value, state: String(value) };
}

/**
 * The /events states of `pair` (a manifest pair), by entity id: its fan on or not at `speed`, its mode text, and its
 * label and running level texts when given.
 */
export function fixtureStates(pair, options = {}) {
  const { on = true, speed = FIXTURE_PROTOCOL.minNormalLevel, mode = FIXTURE_PROTOCOL.normalMode } = options;
  const { label, running } = options;
  const text = (id, value) => [id, { id, value, state: value }];
  const map = new Map([
    [pair.fan, { id: pair.fan, value: on, state: on ? "ON" : "OFF", speed_level: speed }],
    text(pair.mode_text, mode),
  ]);
  if (label !== undefined) {
    map.set(...text(pair.label_text, label));
  }
  if (running !== undefined) {
    map.set(...text(pair.running_level, running));
  }
  return map;
}
