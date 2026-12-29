import { fill, levelLabel, modeLabel } from "./pair_view.mjs";

/**
 * How long after this phone's write a pair's write_failed still belongs to it. The fan shows a write as soon as it
 * takes it; the panel's read-back, and so a failure, comes later.
 */
export const FAILURE_WINDOW_MS = 30000;

/**
 * How long past FAILURE_WINDOW_MS a timer that ends a spinner waits: a timer may fire a little before Date.now()
 * reaches its delay, and pendingWrite would still see the window open.
 */
export const WINDOW_TIMER_MARGIN_MS = 100;

/** web_server's REST URL of entity `id` (`<domain>/[<device>/]<name>`) with `action`. */
function entityUrl(id, action) {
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

/** Whether `states` show `write` on `pair`. */
function landed(write, pair, states, protocol) {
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

/**
 * Keeps `write`, just sent for `pair`, in `writes` (a Map by fan number), replacing the pair's earlier one, `now`
 * the time in ms. The new entry keeps the one it replaced while that one's window is open, for dropWrite, but not
 * that one's own earlier entry: dropWrite brings back one write at most.
 */
export function startWrite(writes, pair, write, states, protocol, now) {
  const earlier = writes.get(pair.fan_number);
  const open = earlier !== undefined && now - earlier.at < FAILURE_WINDOW_MS;
  if (open) {
    earlier.earlier = undefined;
  }
  writes.set(pair.fan_number, {
    write,
    at: now,
    landed: landed(write, pair, states, protocol),
    earlier: open ? earlier : undefined,
  });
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

/** The pair's write that hasn't landed yet, for the spinner; null once it landed or failed, or the window ended. */
export function pendingWrite(writes, fanNumber, now) {
  const entry = writes.get(fanNumber);
  if (entry === undefined || entry.landed || entry.failed || now - entry.at >= FAILURE_WINDOW_MS) {
    return null;
  }
  return entry.write;
}

/**
 * The write a write_failed of the pair, of type `type`, at `now` belongs to: this phone's last write to it, within
 * the failure window; null for none. protocol.timeProgramFailure belongs to none: only time-program writes report
 * it. It ends the write's spinner, so /events' state shows, and keeps the write until the window ends or a newer
 * write replaces it: a second failure within the window belongs to it too.
 */
export function failWrite(writes, fanNumber, type, protocol, now) {
  const entry = writes.get(fanNumber);
  if (entry === undefined || type === protocol.timeProgramFailure || now - entry.at >= FAILURE_WINDOW_MS) {
    return null;
  }
  entry.failed = true;
  return entry.write;
}

/**
 * Forgets `write`, one the device didn't take, unless a newer write of the pair replaced it. The pair's earlier
 * write, one `write` replaced within its window, takes its place again.
 */
export function dropWrite(writes, fanNumber, write) {
  const entry = writes.get(fanNumber);
  if (entry?.write !== write) {
    return;
  }
  if (entry.earlier === undefined) {
    writes.delete(fanNumber);
  } else {
    writes.set(fanNumber, entry.earlier);
  }
}

/** The toast for `write` on the pair labelled `label` that failed with `reason`, a write_failed type. */
export function failureText(label, write, reason, protocol, strings) {
  const what =
    write.kind === "level"
      ? levelLabel(write.value, protocol, strings)
      : `${strings.mode} ${modeLabel(write.value, protocol, strings)}`;
  return fill(strings.toast, { pair: label, what, reason: strings.failures[reason] ?? reason });
}
