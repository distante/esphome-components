import { levelLabel, modeLabel } from "./pair_view.mjs";

export const MINUTES_PER_DAY = 24 * 60;

/** Minutes after midnight of an `HH:MM` time. */
export function minuteOfDay(time) {
  const [hours, minutes] = time.split(":").map(Number);
  return hours * 60 + minutes;
}

/** The level a level name (a protocol.levelNames name) names, or null. */
function levelOf(name, protocol) {
  const entry = Object.entries(protocol.levelNames).find(([, levelName]) => levelName === name);
  return entry === undefined ? null : Number(entry[0]);
}

/** A switch time's level name in the page's language: off and the normal levels as levels, the rest as modes. */
export function switchTimeLevelLabel(name, protocol, strings) {
  const level = levelOf(name, protocol);
  const isLevel = level === protocol.offLevel || (level >= protocol.minNormalLevel && level <= protocol.maxNormalLevel);
  return isLevel ? levelLabel(level, protocol, strings) : modeLabel(name, protocol, strings);
}

/** The value `states` show for `field` of switch time `entry`; a time as `HH:MM`, its seconds dropped. */
function shownField(entry, field, states) {
  const value = entry[field] === undefined ? undefined : states.get(entry[field])?.value;
  return field === "time" && typeof value === "string" ? value.slice(0, 5) : value;
}

/** The switch time number a switch time in effect text names, or null for a state word. */
function inEffect(text, protocol) {
  return typeof text === "string" && text.startsWith(protocol.switchTimePrefix)
    ? Number(text.slice(protocol.switchTimePrefix.length))
    : null;
}

/** Marks the row of the switch time in effect "now", and the enabled rows that come next by time of day "next". */
function markRows(rows, now) {
  const nowRow = rows.find((row) => row.switchTime === now);
  if (nowRow === undefined) {
    return;
  }
  nowRow.mark = "now";
  if (nowRow.time === undefined) {
    return;
  }
  const from = minuteOfDay(nowRow.time);
  const ahead = (row) => (minuteOfDay(row.time) - from + MINUTES_PER_DAY) % MINUTES_PER_DAY;
  const later = rows.filter((row) => row.enabled === true && row.time !== undefined && ahead(row) > 0);
  const soonest = Math.min(...later.map(ahead));
  later.filter((row) => ahead(row) === soonest).forEach((row) => (row.mark = "next"));
}

/**
 * The time program rows of pair `pair` (a manifest pair), one per switch time it lists, from `states` and `pending`,
 * this phone's write in flight to the pair, which shows at once: `{ switchTime, enabled, time, level, mark }`, with
 * `enabled` a boolean, `time` `HH:MM` and `level` a level name, each undefined until /events shows it, and `mark`
 * "now" for the switch time the pair's switch time in effect names, "next" for the enabled one(s) after it, else
 * null.
 */
export function programRows(pair, states, protocol, pending) {
  const rows = (pair.switch_times ?? []).map((entry) => {
    const row = { switchTime: entry.switch_time, mark: null };
    for (const field of ["enabled", "time", "level"]) {
      row[field] = pending?.kind === "program" && pending.id === entry[field] ? pending.value : shownField(entry, field, states);
    }
    return row;
  });
  const now = pair.switch_time_in_effect === undefined ? undefined : states.get(pair.switch_time_in_effect)?.value;
  markRows(rows, inEffect(now, protocol));
  return rows;
}

/**
 * The 24 h bar of `rows`: `{ from, to, level }` segments in minutes of the day, each enabled switch time's level from
 * its time to the next one's, the last one's running on past midnight into the first, and neighbours of one level
 * joined. Switch times whose time or level isn't known are left out; with none, the bar is empty.
 */
export function programBar(rows, protocol) {
  const times = rows
    .filter((row) => row.enabled === true && row.time !== undefined && row.level !== undefined)
    .map((row) => ({ at: minuteOfDay(row.time), level: levelOf(row.level, protocol) }))
    .sort((a, b) => a.at - b.at);
  if (times.length === 0) {
    return [];
  }
  const segments = [{ from: 0, to: times[0].at, level: times[times.length - 1].level }];
  times.forEach((time, i) => segments.push({ from: time.at, to: times[i + 1]?.at ?? MINUTES_PER_DAY, level: time.level }));
  const joined = [];
  for (const segment of segments.filter(({ from, to }) => to > from)) {
    const last = joined[joined.length - 1];
    if (last?.level === segment.level) {
      last.to = segment.to;
    } else {
      joined.push(segment);
    }
  }
  return joined;
}
