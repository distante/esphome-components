/**
 * Test fixture only, never imported by the page: a small protocol in the shape protocol.mjs has (control_page.py),
 * with made-up values so the `node --test` suites don't lean on the real ones.
 */

export const FIXTURE_PROTOCOL = {
  modePath: "/x/mode",
  offLevel: 0,
  minNormalLevel: 2,
  maxNormalLevel: 4,
  levelNames: { 0: "off", 2: "level 2", 3: "level 3", 4: "level 4", 5: "Boost", 6: "Clock", 255: "gone" },
  modes: ["Boost", "Clock"],
  normalMode: "Usual",
  automaticTimeMode: "Clock",
  modeTextOff: "Off",
  modeTextNotConnected: "Gone",
  failures: ["refused", "timeout"],
};

/** Strings in the shape web/strings/<language>.json has, for the fixture protocol. */
export const FIXTURE_STRINGS = {
  off: "OFF",
  not_connected: "NC",
  waiting: "WAIT",
  level_n: "L{level}",
  level: "LEVEL",
  mode: "MODE",
  modes: { Usual: "usual", Boost: "boost", Clock: "clock" },
  failures: { refused: "no", timeout: "silent" },
  unsent: "unsent",
  toast: "{pair}/{what}/{reason}",
};
