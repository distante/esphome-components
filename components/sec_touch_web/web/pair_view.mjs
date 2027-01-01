/** What sets the parts of one line of text apart, such as a clock and its drift. */
export const PART_SEPARATOR = " · ";

/** `template` with each `{key}` replaced by `values[key]`. */
export function fill(template, values) {
  return template.replace(/\{(\w+)\}/g, (all, key) => (key in values ? String(values[key]) : all));
}

const stateOf = (states, id) => (id === undefined ? undefined : states.get(id)?.state);

function isNormalLevel(level, protocol) {
  return Number.isInteger(level) && level >= protocol.minNormalLevel && level <= protocol.maxNormalLevel;
}

/** The levels the page sets: off, then the normal levels upwards. */
function pageLevels(protocol) {
  const levels = [protocol.offLevel];
  for (let level = protocol.minNormalLevel; level <= protocol.maxNormalLevel; level++) {
    levels.push(level);
  }
  return levels;
}

/**
 * Whether `mode`, a pair's mode text from /events, says what the pair does: not before it arrives, not "" (a text
 * sensor that never published) and not the fan's unknown mode text.
 */
function knownMode(mode, protocol) {
  return mode !== undefined && mode !== "" && mode !== protocol.modeTextUnknown;
}

/** Whether `level` is one the page sets: off or a normal level. */
export function isPageLevel(level, protocol) {
  return pageLevels(protocol).includes(level);
}

/** The level a level name (a protocol.levelNames name) names, or null. */
export function levelNamed(name, protocol) {
  const entry = Object.entries(protocol.levelNames).find(([, levelName]) => levelName === name);
  return entry === undefined ? null : Number(entry[0]);
}

/** The level a running level text names, when it is one the page sets. */
function runningLevel(text, protocol) {
  const level = levelNamed(text, protocol);
  return isPageLevel(level, protocol) ? level : null;
}

/**
 * What pair `pair` (a manifest pair) shows, from `states` (live_states.mjs) and `pending`, this phone's write in
 * flight (a write from writes.mjs) or null: a level or mode write shows at once.
 *
 * - `mode`: the pair's mode text: Normal, a special mode, Off, Not Connected; undefined while not knownMode.
 * - `level`: the level button to fill: the speed in Normal, the off level when Off, else null.
 * - `ring`: in Automatik Zeit, the level its time program runs, from the pair's running level sensor; else null.
 * - `lastLevel`: the fan's speed when it is a normal level, else the off level: where − and + start in a mode.
 */
export function pairView(pair, states, protocol, pending) {
  const fan = states.get(pair.fan);
  const label = stateOf(states, pair.label_text);
  const speed = fan?.speed_level;
  const mode = stateOf(states, pair.mode_text);
  const view = {
    label: label ? label : pair.name,
    mode: knownMode(mode, protocol) ? mode : undefined,
    on: fan?.value === true,
    level: null,
    ring: null,
    lastLevel: isNormalLevel(speed, protocol) ? speed : protocol.offLevel,
    pending: pending !== null,
  };
  view.known = view.mode !== undefined;
  view.connected = view.known && view.mode !== protocol.modeTextNotConnected;
  if (pending?.kind === "level") {
    view.on = pending.value !== protocol.offLevel;
    view.mode = view.on ? protocol.normalMode : protocol.modeTextOff;
    view.level = pending.value;
    return view;
  }
  if (pending?.kind === "mode") {
    view.mode = pending.value;
    return view;
  }
  if (view.mode === protocol.modeTextOff) {
    view.level = protocol.offLevel;
  } else if (view.mode === protocol.normalMode && view.on && isNormalLevel(speed, protocol)) {
    view.level = speed;
  } else if (view.mode === protocol.automaticTimeMode) {
    view.ring = runningLevel(stateOf(states, pair.running_level), protocol);
  }
  return view;
}

function shownLevel(view) {
  return view.level ?? view.ring;
}

/** The level − (`delta` -1) or + (1) sets: one step through the page's levels from the shown level, else the last. */
export function stepLevel(view, delta, protocol) {
  const levels = pageLevels(protocol);
  const from = levels.indexOf(shownLevel(view) ?? view.lastLevel);
  return levels[Math.min(levels.length - 1, Math.max(0, from + delta))];
}

/**
 * The − (`delta` -1) or + (1) button: the level it sets, disabled while a write is in flight or when it would
 * resend the filled level (− at off, + at the top normal level). From a mode or a ring it ends the mode, so it stays
 * enabled.
 */
export function stepButton(view, delta, protocol) {
  const level = stepLevel(view, delta, protocol);
  return { level, disabled: view.pending || level === view.level };
}

/** The level meter: one bar per normal level, upwards, each filled up to the shown level. */
export function meterBars(view, protocol) {
  const shown = shownLevel(view) ?? protocol.offLevel;
  return pageLevels(protocol)
    .filter((level) => level !== protocol.offLevel)
    .map((level) => level <= shown);
}

/** How the sheet's level button for `level` looks: "ring", "solid" (the filled level), "grey" (filled off) or "". */
function levelLook(view, level, protocol) {
  if (view.ring === level) {
    return "ring";
  }
  if (view.level !== level) {
    return "";
  }
  return level === protocol.offLevel ? "grey" : "solid";
}

const sheetDisabled = (view) => view.pending || !view.connected;

/** The sheet's level buttons: off and each normal level, `{ level, look, disabled }`. */
export function levelButtons(view, protocol) {
  return pageLevels(protocol).map((level) => ({
    level,
    look: levelLook(view, level, protocol),
    disabled: sheetDisabled(view),
  }));
}

/** The sheet's mode buttons, `{ mode, look, disabled }`: the pair's mode "solid". */
export function modeButtons(view, protocol) {
  return protocol.modes.map((mode) => ({
    mode,
    look: view.mode === mode ? "solid" : "",
    disabled: sheetDisabled(view),
  }));
}

/** A mode text in the page's language; one the strings don't name shows as it is. */
export function modeLabel(mode, protocol, strings) {
  if (mode === protocol.modeTextOff) {
    return strings.off;
  }
  return strings.modes[mode] ?? mode;
}

export function levelLabel(level, protocol, strings) {
  return level === protocol.offLevel ? strings.off : fill(strings.level_n, { level });
}

/** The line under a pair's name. */
export function stateText(view, protocol, strings) {
  if (!view.known) {
    return strings.waiting;
  }
  if (!view.connected) {
    return strings.not_connected;
  }
  if (view.level !== null) {
    return levelLabel(view.level, protocol, strings);
  }
  const mode = modeLabel(view.mode, protocol, strings);
  return view.ring === null ? mode : `${mode}${PART_SEPARATOR}${levelLabel(view.ring, protocol, strings)}`;
}
