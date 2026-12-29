/** `template` with each `{key}` replaced by `values[key]`. */
export function fill(template, values) {
  return template.replace(/\{(\w+)\}/g, (all, key) => (key in values ? String(values[key]) : all));
}

const stateOf = (states, id) => (id === undefined ? undefined : states.get(id)?.state);

function isNormalLevel(level, protocol) {
  return Number.isInteger(level) && level > protocol.offLevel && level <= protocol.maxNormalLevel;
}

/** The level a running level text (a protocol.levelNames name) names, when it is off or a normal level. */
function runningLevel(text, protocol) {
  const entry = Object.entries(protocol.levelNames).find(([, name]) => name === text);
  if (entry === undefined) {
    return null;
  }
  const level = Number(entry[0]);
  return level === protocol.offLevel || isNormalLevel(level, protocol) ? level : null;
}

/**
 * What pair `pair` (a manifest pair) shows, from `states` (live_states.mjs) and `pending`, this phone's write in
 * flight ({ kind: "level" | "mode", value }) or null, which shows at once.
 *
 * - `mode`: the pair's mode text: Normal, a special mode, Off, Not Connected, or undefined before it arrives.
 * - `level`: the level button to fill: the speed in Normal, the off level when Off, else null.
 * - `ring`: in Automatik Zeit, the level its time program runs, from the pair's running level sensor; else null.
 * - `lastLevel`: the fan's speed when it is a normal level, else the off level: where − and + start in a mode.
 */
export function pairView(pair, states, protocol, pending) {
  const fan = states.get(pair.fan);
  const label = stateOf(states, pair.label_text);
  const speed = fan?.speed_level;
  const view = {
    label: label ? label : pair.name,
    mode: stateOf(states, pair.mode_text),
    on: fan?.value === true,
    level: null,
    ring: null,
    lastLevel: isNormalLevel(speed, protocol) ? speed : protocol.offLevel,
    pending: pending !== null,
  };
  view.known = view.mode !== undefined;
  view.connected = view.known && view.mode !== protocol.modeTextNotConnected;
  if (pending?.kind === "level") {
    view.mode = pending.value === protocol.offLevel ? protocol.modeTextOff : protocol.normalMode;
    view.level = pending.value;
    return view;
  }
  if (pending?.kind === "mode") {
    view.mode = pending.value;
    view.level = pending.value === protocol.modeTextOff ? protocol.offLevel : null;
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

/** The level − (`delta` -1) or + (1) sets: one step from the filled level, the ring or the last level. */
export function stepLevel(view, delta, protocol) {
  const from = view.level ?? view.ring ?? view.lastLevel;
  return Math.min(protocol.maxNormalLevel, Math.max(protocol.offLevel, from + delta));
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
  return view.ring === null ? mode : `${mode} · ${levelLabel(view.ring, protocol, strings)}`;
}
