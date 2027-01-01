import { fill, isPageLevel, levelLabel, levelNamed, modeLabel } from "./pair_view.mjs";

/** The fields of a switch time: the keys of a manifest switch_times entry and of a program row. */
export const PROGRAM_FIELDS = ["enabled", "time", "level"];

const HH_MM = /^\d\d:\d\d$/;

export function minutesPerDay(protocol) {
  return protocol.hoursPerDay * protocol.minutesPerHour;
}

/** Minutes after midnight of an `HH:MM` time. */
export function minuteOfDay(time, protocol) {
  const [hours, minutes] = time.split(":").map(Number);
  return hours * protocol.minutesPerHour + minutes;
}

/** A time entity's `HH:MM:SS` value as `HH:MM`. */
export function shortTime(value) {
  return value.slice(0, "HH:MM".length);
}

/** An `HH:MM` time as the time entity shows it: the panel keeps a switch time to the minute, so its seconds are 00. */
export function fullTime(time) {
  return `${time}:00`;
}

/** A switch time's level name in the page's language: off and the normal levels as levels, the rest as modes. */
export function switchTimeLevelLabel(name, protocol, strings) {
  const level = levelNamed(name, protocol);
  return isPageLevel(level, protocol) ? levelLabel(level, protocol, strings) : modeLabel(name, protocol, strings);
}

/** The name of `field` of switch time `switchTime` in the page's language: the toast's subject, a control's label. */
export function switchTimeFieldLabel(switchTime, field, strings) {
  return `${fill(strings.switch_time_n, { n: switchTime })} ${strings.fields[field]}`;
}

/** The value `states` show for `field` of switch time `entry`; a time as `HH:MM`. */
function shownField(entry, field, states) {
  const value = entry[field] === undefined ? undefined : states.get(entry[field])?.value;
  return field === "time" && typeof value === "string" ? shortTime(value) : value;
}

/**
 * Whether `states` show switch time `entry` read. /events sends every entity on connect, read or not: a time as
 * 00:00:00, a switch as off and a select as "". Only the level select's unread value is no real value, so it stands
 * for the row. The time, level and mask are GETs of their own, each of which can fail alone: a row whose level read
 * but whose time or mask didn't shows 00:00 or off as if read.
 */
function rowRead(entry, states) {
  const level = shownField(entry, "level", states);
  return typeof level === "string" && level !== "";
}

/** The switch time number a switch time in effect text names, or null for a state word. */
function inEffect(text, protocol) {
  return typeof text === "string" && text.startsWith(protocol.switchTimePrefix)
    ? Number(text.slice(protocol.switchTimePrefix.length))
    : null;
}

/** Marks the row of the switch time in effect "now", and the enabled rows that come next by time of day "next". */
function markRows(rows, now, protocol) {
  const nowRow = rows.find((row) => row.switchTime === now);
  if (nowRow === undefined) {
    return;
  }
  nowRow.mark = "now";
  if (nowRow.time === undefined) {
    return;
  }
  const day = minutesPerDay(protocol);
  const from = minuteOfDay(nowRow.time, protocol);
  const ahead = (row) => (minuteOfDay(row.time, protocol) - from + day) % day;
  const later = rows.filter((row) => row.enabled === true && row.time !== undefined && ahead(row) > 0);
  const soonest = Math.min(...later.map(ahead));
  later.filter((row) => ahead(row) === soonest).forEach((row) => (row.mark = "next"));
}

/**
 * The time program rows of pair `pair` (a manifest pair), one per switch time it lists, from `states` and `pending`,
 * this phone's write in flight to the pair, which shows at once: `{ switchTime, enabled, time, level, mark }`, with
 * `enabled` a boolean, `time` `HH:MM` and `level` a level name, each undefined until the row is read, and `mark`
 * "now" for the switch time the pair's switch time in effect names, "next" for the enabled one(s) after it, else
 * null.
 */
export function programRows(pair, states, protocol, pending) {
  const rows = (pair.switch_times ?? []).map((entry) => {
    const row = { switchTime: entry.switch_time, mark: null };
    const read = rowRead(entry, states);
    for (const field of PROGRAM_FIELDS) {
      if (!read) {
        row[field] = undefined;
      } else if (pending?.kind === "program" && pending.id === entry[field]) {
        row[field] = pending.value;
      } else {
        row[field] = shownField(entry, field, states);
      }
    }
    return row;
  });
  const now = pair.switch_time_in_effect === undefined ? undefined : states.get(pair.switch_time_in_effect)?.value;
  markRows(rows, inEffect(now, protocol), protocol);
  return rows;
}

/**
 * The 24 h bar of `rows`: `{ from, to, level }` segments in minutes of the day, each enabled switch time's level from
 * its time to the next one's, the last one's running on past midnight into the first, and neighbours of one level
 * joined. Switch times whose time or level isn't known are left out; with none, the bar is empty.
 */
export function programBar(rows, protocol) {
  const day = minutesPerDay(protocol);
  const times = rows
    .filter((row) => row.enabled === true && row.time !== undefined && row.level !== undefined)
    .map((row) => ({ at: minuteOfDay(row.time, protocol), level: levelNamed(row.level, protocol) }))
    .sort((a, b) => a.at - b.at);
  if (times.length === 0) {
    return [];
  }
  const segments = [{ from: 0, to: times[0].at, level: times[times.length - 1].level }];
  times.forEach((time, i) => segments.push({ from: time.at, to: times[i + 1]?.at ?? day, level: time.level }));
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

/** The hours the bar's scale names: the day in quarters, midnight at both ends. */
export function hourMarks(protocol) {
  const quarters = [0, 1, 2, 3, 4];
  return quarters.map((quarter) => (quarter * protocol.hoursPerDay) / (quarters.length - 1));
}

/** Where on the bar `minutes` after midnight sit, in % of its width. */
export function percentOfDay(minutes, protocol) {
  return (100 * minutes) / minutesPerDay(protocol);
}

/**
 * The bar's drawn segments, `{ left, width, mode, opacity }` in % of the bar: those that run a level other than off.
 * A normal level shows with an opacity that grows with the level; a mode shows in the mode colour (opacity null).
 */
export function barSegments(rows, protocol) {
  return programBar(rows, protocol)
    .filter(({ level }) => level !== null && level !== protocol.offLevel)
    .map(({ from, to, level }) => {
      const mode = !isPageLevel(level, protocol);
      return {
        left: percentOfDay(from, protocol),
        width: percentOfDay(to - from, protocol),
        mode,
        opacity: mode ? null : level / protocol.maxNormalLevel,
      };
    });
}

/**
 * The time a row's time input writes once it loses the focus: its value when complete and other than `shown`, the
 * value it showed when it got the focus, else null. Comparing with the row instead would write an unedited input's
 * old time over one another phone set meanwhile: render leaves the focused input as it is. Writing on each `change`
 * would send half-typed times: browsers fire it per edited part or wheel move.
 */
export function timeToWrite(value, shown) {
  return HH_MM.test(value) && value !== shown ? value : null;
}

/**
 * Which of a switch time row's controls are disabled, by field: all while the pair's write is in flight or the pair
 * isn't connected (`view`, a pairView), and each whose field isn't read.
 */
export function programControls(view, row) {
  const disabled = view.pending || !view.connected;
  return Object.fromEntries(PROGRAM_FIELDS.map((field) => [field, disabled || row[field] === undefined]));
}
