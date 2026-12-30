import { fill } from "./pair_view.mjs";
import { entityUrl } from "./writes.mjs";

/**
 * How long past a panel read the page still waits for a watched write: the global settings poll queues behind the
 * fan polls and a time program block's GETs, which take seconds.
 */
export const PANEL_READ_MARGIN_MS = 30000;

/**
 * The largest drift that shows a sync landed: the panel's clock reads to the second, and its answer comes up to a
 * second late.
 */
export const SYNC_TOLERANCE_S = 10;

const MS_PER_S = 1000;
const MS_PER_MINUTE = 60 * MS_PER_S;

/**
 * The panel clock, `{ time, drift }`: the phone's clock at `now` (ms) plus the panel's clock drift in s, as `HH:MM`
 * phone time. It assumes the phone's clock matches the device's time source. Null without a drift.
 */
export function panelClock(panel, states, now) {
  const drift = panel.clock_drift === undefined ? undefined : states.get(panel.clock_drift)?.value;
  if (typeof drift !== "number") {
    return null;
  }
  const clock = new Date(now + drift * MS_PER_S);
  const pad = (n) => String(n).padStart(2, "0");
  return { time: `${pad(clock.getHours())}:${pad(clock.getMinutes())}`, drift };
}

export function driftText(drift, strings) {
  const sign = drift > 0 ? "+" : drift < 0 ? "−" : "±";
  return fill(strings.drift, { drift: `${sign}${Math.abs(drift)}` });
}

/** Whether the panel link problem sensor is on. */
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
  return { key: "summer", id: panel.summer_ventilation, value: on, url, until };
}

/**
 * The write that presses Sync, watched on the clock drift: the device sets the panel clock at the next full minute
 * (`after`, phone time), and the next global settings poll reads it. Without a drift sensor, `id` is undefined and
 * nothing watches it.
 */
export function syncWrite(panel, now) {
  const after = (Math.floor(now / MS_PER_MINUTE) + 1) * MS_PER_MINUTE;
  const until = after + panel.global_settings_update_interval + PANEL_READ_MARGIN_MS;
  return { key: "sync", id: panel.clock_drift, url: entityUrl(panel.sync_clock, "press"), after, until };
}

/** Keeps `write` in `watches` (a Map by write key), over the earlier write of its key, and returns its watch. */
export function startWatch(watches, write) {
  const watch = { ...write, landed: false };
  watches.set(write.key, watch);
  return watch;
}

/** Forgets `watch`, a write the device didn't take, unless a newer write of its key replaced it. */
export function dropWatch(watches, watch) {
  if (watches.get(watch.key) === watch) {
    watches.delete(watch.key);
  }
}

/** The write of `key` in flight at `now`, for the spinner: null once it landed or its time is up. */
export function watchedWrite(watches, key, now) {
  const watch = watches.get(key);
  return watch === undefined || watch.landed || now >= watch.until ? null : watch;
}

/** Whether summer ventilation is on: the write in flight, else the switch. */
export function summerOn(panel, states, watches) {
  const watch = watches.get("summer");
  return watch !== undefined && !watch.landed ? watch.value : states.get(panel.summer_ventilation)?.value === true;
}

/**
 * Checks `message`, a /events state at `now`, against the watched writes: a summer write lands when its switch shows
 * it, and fails when its switch shows the other value after that; a sync ends once a drift within SYNC_TOLERANCE_S
 * comes after its minute. Returns the failed write, else null.
 */
export function watchState(watches, message, now) {
  const summer = watches.get("summer");
  if (summer?.id === message.id) {
    if (message.value === summer.value) {
      summer.landed = true;
    } else if (summer.landed) {
      watches.delete("summer");
      return summer;
    }
  }
  const sync = watches.get("sync");
  const synced = typeof message.value === "number" && Math.abs(message.value) <= SYNC_TOLERANCE_S;
  if (sync?.id === message.id && now >= sync.after && synced) {
    watches.delete("sync");
  }
  return null;
}

/** Ends the watched writes whose time is up at `now`, and returns those that never landed: they failed. */
export function expireWatches(watches, now) {
  const failed = [];
  for (const [key, watch] of watches) {
    if (now < watch.until) {
      continue;
    }
    watches.delete(key);
    if (!watch.landed) {
      failed.push(watch);
    }
  }
  return failed;
}
