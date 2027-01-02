import { deadlinePassed } from "./event_stream.mjs";
import { fill, levelLabel, modeLabel } from "./pair_view.mjs";
import { fullTime, switchTimeFieldLabel } from "./program_view.mjs";

/**
 * How long after this phone's write a pair's write_failed still belongs to it, and the write shows until it lands:
 * until /events shows this time passed (windowOpen). The fan shows a write as soon as it takes it; the panel's
 * read-back, and so a failure, comes later.
 */
export const FAILURE_WINDOW_MS = 30000;

/**
 * Keeps `entry` in `map` under `key`, over the entry there, and returns it. `entry.earlier` keeps the entry it
 * replaced when `keepEarlier(earlier)` says so, for dropEntry, but not that one's own earlier entry: dropEntry brings
 * back one entry at most.
 */
export function replaceEntry(map, key, entry, keepEarlier = () => true) {
  const earlier = map.get(key);
  entry.earlier = earlier !== undefined && keepEarlier(earlier) ? earlier : undefined;
  if (entry.earlier !== undefined) {
    entry.earlier.earlier = undefined;
  }
  map.set(key, entry);
  return entry;
}

/** Forgets `entry`, unless a newer entry of its key replaced it. The entry it replaced takes its place again. */
export function dropEntry(map, key, entry) {
  if (map.get(key) !== entry) {
    return;
  }
  if (entry.earlier === undefined) {
    map.delete(key);
  } else {
    map.set(key, entry.earlier);
  }
}

/** What the page does after POSTing a write, by postOutcome. */
export const POST_OUTCOME = { sent: "sent", reload: "reload", unsent: "unsent" };

/**
 * The status web_server's auth guard answers once the browser's cached credentials stop matching: after a reflash
 * changed the password. Its digest nonces never go stale, so no other case gives it.
 */
export const UNAUTHORIZED = 401;

/**
 * The outcome of a write POST that got HTTP `status`: reload brings back the browser's login prompt, which a fetch
 * never shows.
 */
export function postOutcome(status) {
  if (status >= 200 && status < 300) {
    return POST_OUTCOME.sent;
  }
  return status === UNAUTHORIZED ? POST_OUTCOME.reload : POST_OUTCOME.unsent;
}

/** web_server's REST URL of entity `id` (`<domain>/[<device>/]<name>`) with `action`. */
export function entityUrl(id, action) {
  return `/${id.split("/").map(encodeURIComponent).join("/")}/${action}`;
}

/** The write that sets pair `pair` to `level`: off, or on at that speed, which ends any mode. */
export function levelWrite(pair, level, protocol) {
  if (level === protocol.offLevel) {
    return { kind: "level", value: level, url: entityUrl(pair.fan, "turn_off") };
  }
  return { kind: "level", value: level, url: `${entityUrl(pair.fan, "turn_on")}?speed_level=${level}` };
}

/** The write that sets pair `pair` to `mode`, a mode select option, through the control page's mode endpoint. */
export function modeWrite(pair, mode, protocol) {
  const query = `${protocol.modeFanNumberKey}=${pair.fan_number}&${protocol.modeKey}=${encodeURIComponent(mode)}`;
  return { kind: "mode", value: mode, url: `${protocol.modePath}?${query}` };
}

/**
 * The write that sets `field` of switch time `entry` (a manifest switch_times entry) to `value`: `enabled` true or
 * false, `time` as `HH:MM`, or `level` as a level select option. web_server's REST for its switch, time or select.
 */
export function programWrite(entry, field, value) {
  const id = entry[field];
  let url;
  if (field === "enabled") {
    url = entityUrl(id, value ? "turn_on" : "turn_off");
  } else {
    url = `${entityUrl(id, "set")}?${field === "time" ? "value" : "option"}=${encodeURIComponent(value)}`;
  }
  return { kind: "program", field, switchTime: entry.switch_time, id, value, url };
}

/** Whether `states` show `write`, a switch time write. */
function programLanded(write, states) {
  const shown = states.get(write.id)?.value;
  return shown === (write.field === "time" ? fullTime(write.value) : write.value);
}

/** Whether `states` show `write` on `pair`. */
function landed(write, pair, states, protocol) {
  if (write.kind === "program") {
    return programLanded(write, states);
  }
  const mode = states.get(pair.mode_text)?.state;
  if (write.kind === "mode") {
    return mode === write.value;
  }
  const fan = states.get(pair.fan);
  if (write.value === protocol.offLevel) {
    return mode === protocol.modeTextOff && fan?.value === false;
  }
  return mode === protocol.normalMode && fan?.value === true && fan?.speed_level === write.value;
}

/** Whether the failure window of `entry`, a write in `writes`, is open with /events as `stream` (event_stream.mjs). */
function windowOpen(entry, stream) {
  return !deadlinePassed(entry.at + FAILURE_WINDOW_MS, stream);
}

/**
 * Keeps `write`, just sent for `pair` at `now` (ms), in `writes` (a Map by fan number), replacing the pair's earlier
 * one (replaceEntry) while that one's window is open with /events as `stream`.
 */
export function startWrite(writes, pair, write, states, protocol, now, stream) {
  const entry = { write, at: now, landed: landed(write, pair, states, protocol) };
  replaceEntry(writes, pair.fan_number, entry, (earlier) => windowOpen(earlier, stream));
}

/**
 * Forgets the writes in `writes`, and the earlier writes they keep, whose window /events as `stream` shows ended. The
 * page calls it on every message, so a window stays ended even when a later gap or reconnect makes deadlinePassed
 * false again.
 */
export function expireWrites(writes, stream) {
  for (const [key, entry] of writes) {
    if (!windowOpen(entry, stream)) {
      writes.delete(key);
    } else if (entry.earlier !== undefined && !windowOpen(entry.earlier, stream)) {
      entry.earlier = undefined;
    }
  }
}

/** Marks the writes `states` show as landed. */
export function settleWrites(writes, pairs, states, protocol) {
  for (const pair of pairs) {
    const entry = writes.get(pair.fan_number);
    if (entry !== undefined && !entry.landed) {
      entry.landed = landed(entry.write, pair, states, protocol);
    }
  }
}

/**
 * The pair's write that hasn't landed yet, for the spinner; null once it landed or failed, or its window ended with
 * /events as `stream`.
 */
export function pendingWrite(writes, fanNumber, stream) {
  const entry = writes.get(fanNumber);
  if (entry === undefined || entry.landed || entry.failed || !windowOpen(entry, stream)) {
    return null;
  }
  return entry.write;
}

/**
 * Which of `pairs` have a write pending (pendingWrite) with /events as `stream`, as a string that changes only when
 * that does.
 */
export function pendingLook(writes, pairs, stream) {
  return JSON.stringify(pairs.map((pair) => pendingWrite(writes, pair.fan_number, stream) !== null));
}

/**
 * The write a write_failed of the pair, of type `type`, belongs to with /events as `stream`: this phone's last write
 * to it, within the failure window; null for none. protocol.timeProgramFailure belongs only to a switch time's
 * enabled write: only a write of the enabled mask reports it. When the last write is none, it belongs to the enabled
 * write that one replaced, if still in its window: a time or level write right after an on/off lands before its
 * failure. It ends the write's spinner, so /events' state shows, and keeps the write until the window ends or a newer
 * write replaces it: a second failure within the window belongs to it too.
 */
export function failWrite(writes, fanNumber, type, protocol, stream) {
  const isMaskWrite = (candidate) => candidate?.write.kind === "program" && candidate.write.field === "enabled";
  let entry = writes.get(fanNumber);
  if (type === protocol.timeProgramFailure && !isMaskWrite(entry)) {
    entry = isMaskWrite(entry?.earlier) ? entry.earlier : undefined;
  }
  if (entry === undefined || !windowOpen(entry, stream)) {
    return null;
  }
  entry.failed = true;
  return entry.write;
}

/** Forgets `write`, one the device didn't take, as dropEntry does. */
export function dropWrite(writes, fanNumber, write) {
  const entry = writes.get(fanNumber);
  if (entry?.write === write) {
    dropEntry(writes, fanNumber, entry);
  }
}

/** The toast for `write` on the pair labelled `label` that failed with `reason`, a write_failed type. */
export function failureText(label, write, reason, protocol, strings) {
  let what;
  if (write.kind === "level") {
    what = levelLabel(write.value, protocol, strings);
  } else if (write.kind === "mode") {
    what = `${strings.mode} ${modeLabel(write.value, protocol, strings)}`;
  } else {
    what = switchTimeFieldLabel(write.switchTime, write.field, strings);
  }
  return fill(strings.toast, { pair: label, what, reason: strings.failures[reason] ?? reason });
}
