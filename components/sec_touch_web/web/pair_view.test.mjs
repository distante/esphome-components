import { test } from "node:test";
import assert from "node:assert/strict";

import { FIXTURE_PROTOCOL as P, FIXTURE_STRINGS as S, fixtureStates } from "./fixture_protocol.mjs";
import {
  fill,
  levelButtons,
  levelLabel,
  meterBars,
  modeButtons,
  modeLabel,
  pairView,
  stateText,
  stepButton,
  stepLevel,
} from "./pair_view.mjs";

const PAIR = {
  fan_number: 2,
  name: "Fan 2",
  fan: "fan/Fan 2",
  mode_text: "text_sensor/Mode 2",
  label_text: "text_sensor/Label 2",
  running_level: "text_sensor/Running 2",
};
const MIN = P.minNormalLevel;
const TOP = P.maxNormalLevel;
/** Made-up words the running level sensor shows when no level runs, like time_program_live_model.h's LIVE_STATE_*. */
const LIVE_STATE_WORDS = ["idle", "clash"];

const states = (options) => fixtureStates(PAIR, options);

const view = (options, pending = null, pair = PAIR) => pairView(pair, states(options), P, pending);

test("a pair whose mode text hasn't arrived is not known yet", () => {
  const v = pairView(PAIR, new Map(), P, null);

  assert.equal(v.known, false);
  assert.equal(v.connected, false);
});

test("a mode text that never published, sent empty, or the fan's unknown mode text is not known yet", () => {
  for (const mode of ["", P.modeTextUnknown]) {
    const v = view({ mode });

    assert.equal(v.known, false, mode);
    assert.equal(v.connected, false, mode);
    assert.equal(stateText(v, P, S), S.waiting, mode);
  }
});

test("Normal fills the fan's speed", () => {
  const v = view({ speed: MIN });

  assert.equal(v.known, true);
  assert.equal(v.connected, true);
  assert.equal(v.mode, P.normalMode);
  assert.equal(v.level, MIN);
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
  assert.equal(view({ speed: MIN - 1 }).level, null);
});

test("Not Connected is known but not connected", () => {
  const v = view({ on: false, mode: P.modeTextNotConnected });

  assert.equal(v.known, true);
  assert.equal(v.connected, false);
});

test("in Automatik Zeit the running level gets the ring", () => {
  const v = view({ mode: P.automaticTimeMode, running: P.levelNames[MIN] });

  assert.equal(v.ring, MIN);
  assert.equal(v.level, null);
});

test("a running level of off rings the off level", () => {
  assert.equal(view({ mode: P.automaticTimeMode, running: P.levelNames[P.offLevel] }).ring, P.offLevel);
});

test("a running level that is a mode, a live-state word or never published rings nothing", () => {
  for (const running of [P.modes[0], ...LIVE_STATE_WORDS, ""]) {
    assert.equal(view({ mode: P.automaticTimeMode, running }).ring, null, running);
  }
});

test("without a running level sensor there is no ring", () => {
  const { running_level, ...pair } = PAIR;

  assert.equal(view({ mode: P.automaticTimeMode, running: P.levelNames[MIN] }, null, pair).ring, null);
});

test("outside Automatik Zeit a stale running level rings nothing", () => {
  assert.equal(view({ mode: P.normalMode, running: P.levelNames[MIN] }).ring, null);
});

test("the panel's label names the pair, else the fan's name", () => {
  assert.equal(view({ label: "Bad" }).label, "Bad");
  assert.equal(view({ label: "" }).label, PAIR.name);
  assert.equal(view({}).label, PAIR.name);
});

test("a level write in flight shows its level in Normal, on, at once", () => {
  const v = view({ on: false, mode: P.modeTextOff }, { kind: "level", value: MIN });

  assert.equal(v.pending, true);
  assert.equal(v.level, MIN);
  assert.equal(v.mode, P.normalMode);
  assert.equal(v.on, true);
  assert.equal(v.ring, null);
});

test("a level write of off shows Off, not on", () => {
  const v = view({}, { kind: "level", value: P.offLevel });

  assert.equal(v.mode, P.modeTextOff);
  assert.equal(v.level, P.offLevel);
  assert.equal(v.on, false);
});

test("a mode write in flight shows its mode and no level", () => {
  const v = view({ speed: MIN }, { kind: "mode", value: P.modes[1] });

  assert.equal(v.pending, true);
  assert.equal(v.mode, P.modes[1]);
  assert.equal(v.level, null);
});

test("a switch time write in flight keeps the mode, level and ring from /events", () => {
  const options = { mode: P.automaticTimeMode, running: P.levelNames[MIN] };
  const v = view(options, { kind: "program", value: P.levelNames[TOP] });

  assert.equal(v.pending, true);
  assert.deepEqual({ ...v, pending: false }, view(options));
});

test("− and + step from the filled level through off and the normal levels, clamped at both ends", () => {
  assert.equal(stepLevel(view({ speed: MIN }), 1, P), MIN + 1);
  assert.equal(stepLevel(view({ speed: MIN }), -1, P), P.offLevel);
  assert.equal(stepLevel(view({ speed: TOP }), 1, P), TOP);
  assert.equal(stepLevel(view({ on: false, mode: P.modeTextOff }), -1, P), P.offLevel);
  assert.equal(stepLevel(view({ on: false, mode: P.modeTextOff }), 1, P), MIN);
});

test("in Automatik Zeit − and + step from the running level", () => {
  assert.equal(stepLevel(view({ mode: P.automaticTimeMode, speed: MIN, running: P.levelNames[TOP] }), -1, P), TOP - 1);
});

test("in a mode − and + step from the fan's last normal speed, else from off", () => {
  assert.equal(stepLevel(view({ mode: P.modes[0], speed: MIN }), 1, P), MIN + 1);
  assert.equal(stepLevel(view({ mode: P.modes[0], speed: TOP + 1 }), 1, P), MIN);
});

test("− at off and + at the top normal level are disabled: they would resend the filled level", () => {
  const off = view({ on: false, mode: P.modeTextOff });
  const top = view({ speed: TOP });

  assert.deepEqual(stepButton(off, -1, P), { level: P.offLevel, disabled: true });
  assert.deepEqual(stepButton(off, 1, P), { level: MIN, disabled: false });
  assert.deepEqual(stepButton(top, 1, P), { level: TOP, disabled: true });
  assert.deepEqual(stepButton(top, -1, P), { level: TOP - 1, disabled: false });
});

test("+ at the top level from a mode or a ring stays enabled: it switches the pair to Normal", () => {
  assert.equal(stepButton(view({ mode: P.modes[0], speed: TOP }), 1, P).disabled, false);
  assert.equal(stepButton(view({ mode: P.automaticTimeMode, running: P.levelNames[TOP] }), 1, P).disabled, false);
});

test("− and + are disabled while a write is in flight", () => {
  const v = view({}, { kind: "level", value: MIN + 1 });

  assert.equal(stepButton(v, 1, P).disabled, true);
  assert.equal(stepButton(v, -1, P).disabled, true);
});

test("the meter has a bar per normal level, filled up to the filled level", () => {
  assert.deepEqual(meterBars(view({ speed: MIN + 1 }), P), [true, true, false]);
  assert.deepEqual(meterBars(view({ on: false, mode: P.modeTextOff }), P), [false, false, false]);
});

test("in Automatik Zeit the meter fills up to the running level; in a mode it is empty", () => {
  assert.deepEqual(meterBars(view({ mode: P.automaticTimeMode, running: P.levelNames[MIN] }), P), [true, false, false]);
  assert.deepEqual(meterBars(view({ mode: P.modes[0], speed: TOP }), P), [false, false, false]);
});

test("the level buttons are off and each normal level: the filled one solid, off grey, the ring ringed", () => {
  const looks = (v) => levelButtons(v, P).map((b) => `${b.level}:${b.look}`);

  assert.deepEqual(looks(view({ speed: MIN })), [`${P.offLevel}:`, `${MIN}:solid`, `${MIN + 1}:`, `${TOP}:`]);
  assert.deepEqual(
    looks(view({ on: false, mode: P.modeTextOff })),
    [`${P.offLevel}:grey`, `${MIN}:`, `${MIN + 1}:`, `${TOP}:`],
  );
  assert.deepEqual(
    looks(view({ mode: P.automaticTimeMode, running: P.levelNames[TOP] })),
    [`${P.offLevel}:`, `${MIN}:`, `${MIN + 1}:`, `${TOP}:ring`],
  );
});

test("the level and mode buttons are disabled while a write is in flight or the pair isn't connected", () => {
  const disabled = (v) => [...levelButtons(v, P), ...modeButtons(v, P)].map((b) => b.disabled);
  const count = 1 + TOP - MIN + 1 + P.modes.length;

  assert.deepEqual(disabled(view({})), Array(count).fill(false));
  assert.deepEqual(disabled(view({}, { kind: "mode", value: P.modes[0] })), Array(count).fill(true));
  assert.deepEqual(disabled(view({ mode: P.modeTextNotConnected })), Array(count).fill(true));
});

test("the mode buttons are the modes, the pair's mode solid", () => {
  assert.deepEqual(
    modeButtons(view({ mode: P.modes[1] }), P).map((b) => `${b.mode}:${b.look}`),
    [`${P.modes[0]}:`, `${P.modes[1]}:solid`],
  );
});

test("the state text names the level, the mode, off or not connected", () => {
  assert.equal(stateText(view({ speed: MIN }), P, S), fill(S.level_n, { level: MIN }));
  assert.equal(stateText(view({ on: false, mode: P.modeTextOff }), P, S), S.off);
  assert.equal(stateText(view({ mode: P.modes[0] }), P, S), S.modes[P.modes[0]]);
  assert.equal(stateText(view({ mode: P.modeTextNotConnected }), P, S), S.not_connected);
  assert.equal(stateText(pairView(PAIR, new Map(), P, null), P, S), S.waiting);
});

test("in Automatik Zeit the state text adds the running level", () => {
  const v = view({ mode: P.automaticTimeMode, running: P.levelNames[MIN] });

  assert.equal(stateText(v, P, S), `${S.modes[P.automaticTimeMode]} · ${fill(S.level_n, { level: MIN })}`);
});

test("a mode text the strings don't name shows as it is", () => {
  assert.equal(modeLabel("Odd", P, S), "Odd");
  assert.equal(modeLabel(P.modeTextOff, P, S), S.off);
});

test("levels are named off or by number", () => {
  assert.equal(levelLabel(P.offLevel, P, S), S.off);
  assert.equal(levelLabel(MIN, P, S), fill(S.level_n, { level: MIN }));
});

test("fill replaces each named placeholder and leaves unknown ones", () => {
  assert.equal(fill("{a}-{b}-{a}-{c}", { a: 1, b: "x" }), "1-x-1-{c}");
});
