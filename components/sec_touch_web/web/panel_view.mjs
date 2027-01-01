import { fill } from "./pair_view.mjs";
import { dropEntry, entityUrl, replaceEntry } from "./writes.mjs";

/**
 * How long past a panel read the page still waits for a watched write: the global settings poll queues behind the
 * fan polls and a time program block's GETs, which take seconds.
 */
export const PANEL_READ_MARGIN_MS = 30000;

/**
 * How long /events must have been open before a watched write whose time ran out fails: web_server sends every
 * entity's state right after a connect, and a page that slept gets the states it missed only once /events is back.
 */
export const EVENTS_SETTLE_MS = 5000;

/** The keys of the watched writes in `watches`: summer ventilation's, and Sync's. */
export const SUMMER_WATCH = "summer";
export const SYNC_WATCH = "sync";

/**
 * The largest drift, in s, that shows a sync landed. The device sets the panel clock to the full minute, and the
 * panel then reads behind by how late that SET arrives:
 *
 * - the device's timer fires up to a second after the minute: it waits the minute's whole seconds left;
 * - the SET waits for the task on the wire, up to its timeout, and, when that GET's reply is malformed, for the GET
 *   sent once more at the queue's front, up to its timeout again.
 *
 * The drift read that follows is late by up to a late clock read, and the drift counts whole seconds. SETs already
 * queued ahead of it (a level write, say) each add up to a timeout too; those the tolerance doesn't cover, so such a
 * sync shows as failed.
 */
export function syncToleranceS(protocol) {
  const timerLateMs = protocol.msPerS;
  const queueMs = 2 * protocol.taskTimeoutMs;
  return (timerLateMs + queueMs + protocol.lateClockReadMs + protocol.msPerS) / protocol.msPerS;
}

/**
 * The panel clock, `{ time, drift }`: the phone's clock at `now` (ms) plus the panel's clock drift in s, as `HH:MM`
 * phone time. It assumes the phone's clock matches the device's time source, and the phone's time zone the device's:
 * the device reads the panel clock as its own local time. Null without a drift.
 */
export function panelClock(panel, states, protocol, now) {
  const drift = panel.clock_drift === undefined ? undefined : states.get(panel.clock_drift)?.value;
  if (typeof drift !== "number") {
    return null;
  }
  const clock = new Date(now + drift * protocol.msPerS);
  const pad = (n) => String(n).padStart(2, "0");
  return { time: `${pad(clock.getHours())}:${pad(clock.getMinutes())}`, drift };
}

export function driftText(drift, strings) {
  const sign = drift > 0 ? "+" : drift < 0 ? "−" : "±";
  return fill(strings.drift, { drift: `${sign}${Math.abs(drift)}` });
}

/** The panel clock `clock` (panelClock) and its drift, as the header and the Panel card show it; "" for none. */
export function clockText(clock, strings) {
  return clock === null ? "" : `${clock.time} · ${driftText(clock.drift, strings)}`;
}

export function linkDown(panel, states) {
  return states.get(panel.link_problem)?.value === true;
}

/**
 * The write that turns summer ventilation on or off, watched on its switch until a global settings poll could read
 * it back. The switch shows the write at once, before the panel took it: only a later read of the old value shows
 * it failed.
 */
export function summerWrite(panel, on, now) {
  const url = entityUrl(panel.summer_ventilation, on ? "turn_on" : "turn_off");
  const until = now + panel.global_settings_update_interval + PANEL_READ_MARGIN_MS;
  return { key: SUMMER_WATCH, id: panel.summer_ventilation, value: on, url, until };
}

/**
 * The write that presses Sync, watched on the clock drift: the device sets the panel clock at its own next full
 * minute, up to a minute after the press, and the next global settings poll reads it. Without a drift sensor, `id`
 * is undefined and nothing watches it.
 */
export function syncWrite(panel, protocol, now) {
  const until = now + protocol.msPerMinute + panel.global_settings_update_interval + PANEL_READ_MARGIN_MS;
  return { key: SYNC_WATCH, id: panel.clock_drift, url: entityUrl(panel.sync_clock, "press"), until };
}

/** Keeps `write` in `watches` (a Map by write key), over the earlier write of its key (replaceEntry): its watch. */
export function startWatch(watches, write) {
  return replaceEntry(watches, write.key, { ...write, landed: false });
}

/** Forgets `watch`, a write the device didn't take, as dropEntry does. */
export function dropWatch(watches, watch) {
  dropEntry(watches, watch.key, watch);
}

/** The write of `key` in flight at `now`, for the spinner: null once it landed or its time is up. */
export function watchedWrite(watches, key, now) {
  const watch = watches.get(key);
  return watch === undefined || watch.landed || now >= watch.until ? null : watch;
}

/** Whether summer ventilation is on: the write in flight, else the switch. */
export function summerOn(panel, states, watches) {
  const watch = watches.get(SUMMER_WATCH);
  return watch !== undefined && !watch.landed ? watch.value : states.get(panel.summer_ventilation)?.value === true;
}

/**
 * The summer ventilation toggle, `{ on, disabled }`, disabled until /events sends the switch. It has no spinner: the
 * switch shows a write once the device queues it, so only a later read of the old value can show it failed.
 */
export function summerButton(panel, states, watches) {
  return { on: summerOn(panel, states, watches), disabled: !states.has(panel.summer_ventilation) };
}

/**
 * Checks `message`, a /events state, against the watched writes: a summer write lands when its switch shows it, and
 * fails when its switch shows the other value after that; a sync ends once a drift within syncToleranceS comes: a
 * drift that was already that small needs no sync. Returns the failed write, else null.
 */
export function watchState(watches, message, protocol) {
  const summer = watches.get(SUMMER_WATCH);
  if (summer?.id === message.id) {
    if (message.value === summer.value) {
      summer.landed = true;
    } else if (summer.landed) {
      watches.delete(SUMMER_WATCH);
      return summer;
    }
  }
  const sync = watches.get(SYNC_WATCH);
  const synced = typeof message.value === "number" && Math.abs(message.value) <= syncToleranceS(protocol);
  if (sync?.id === message.id && synced) {
    watches.delete(SYNC_WATCH);
  }
  return null;
}

/**
 * When `watch` next ends, in ms, with /events open since `openSince` (null while closed): at its time, else, once
 * the page saw that time pass (`expiredAt`), EVENTS_SETTLE_MS after both that and the opening, so a page that slept
 * past the time, or lost /events, first hears the states it missed. Null while /events is closed.
 */
function watchEndMs(watch, openSince) {
  if (watch.expiredAt === undefined) {
    return watch.until;
  }
  return openSince === null ? null : Math.max(watch.expiredAt, openSince) + EVENTS_SETTLE_MS;
}

/**
 * Ends the watched writes whose time is up at `now` (watchEndMs), with /events open since `openSince` (null while
 * closed), and returns those that never landed: they failed.
 */
export function expireWatches(watches, now, openSince) {
  const failed = [];
  for (const [key, watch] of watches) {
    if (now < watch.until) {
      continue;
    }
    if (watch.landed) {
      watches.delete(key);
      continue;
    }
    watch.expiredAt ??= now;
    const end = watchEndMs(watch, openSince);
    if (end !== null && now >= end) {
      watches.delete(key);
      failed.push(watch);
    }
  }
  return failed;
}

/** The toast for `write`, a summer ventilation or Sync write, that failed with `reason`. */
export function watchFailureText(write, reason, strings) {
  if (write.key === SYNC_WATCH) {
    return fill(strings.toast, { pair: strings.panel, what: strings.sync, reason });
  }
  return fill(strings.toast, { pair: strings.summer, what: write.value ? strings.on : strings.off, reason });
}

/** Why a watched write whose time ran out without landing failed. */
export function expiryReason(write, strings) {
  return write.key === SYNC_WATCH ? strings.clock_unchanged : strings.unsent;
}

/**
 * What the page shows from the panel entities and the watched writes at `now`, as a string that changes only when
 * that does: the clock to the minute, the link state, summer ventilation and the Sync spinner.
 */
export function panelLook(panel, states, watches, protocol, now) {
  return JSON.stringify([
    panelClock(panel, states, protocol, now),
    states.has(panel.link_problem) ? linkDown(panel, states) : null,
    summerButton(panel, states, watches),
    watchedWrite(watches, SYNC_WATCH, now) !== null,
  ]);
}

/**
 * How long after `now` the panel look next changes without a state: the panel clock's next minute, or the end of a
 * watched write (watchEndMs, with /events open since `openSince`). Null for neither.
 */
export function nextPanelChangeMs(panel, states, watches, protocol, now, openSince) {
  const ends = [...watches.values()].map((watch) => watchEndMs(watch, openSince)).filter((end) => end !== null);
  const times = ends.map((end) => end - now);
  const clock = panelClock(panel, states, protocol, now);
  if (clock !== null) {
    const clockMs = now + clock.drift * protocol.msPerS;
    times.push(protocol.msPerMinute - (clockMs % protocol.msPerMinute));
  }
  return times.length === 0 ? null : Math.max(0, Math.min(...times));
}
