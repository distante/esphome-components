import { test } from "node:test";
import assert from "node:assert/strict";

import {
  PANEL_READ_MARGIN_MS,
  SYNC_TOLERANCE_S,
  driftText,
  dropWatch,
  expireWatches,
  linkDown,
  panelClock,
  startWatch,
  summerOn,
  summerWrite,
  syncWrite,
  watchedWrite,
  watchState,
} from "./panel_view.mjs";

const INTERVAL = 45000;
const PANEL = {
  global_settings_update_interval: INTERVAL,
  link_problem: "binary_sensor/Link problem",
  summer_ventilation: "switch/Sommer Lüftung",
  sync_clock: "button/Sync clock",
  clock_drift: "sensor/Clock drift",
};
const STRINGS = { drift: "{drift} s" };
// 10:20:30 local time.
const NOW = new Date(2026, 11, 30, 10, 20, 30).getTime();

const state = (id, value) => ({ id, value, state: String(value) });
const live = (...messages) => new Map(messages.map((m) => [m.id, m]));

test("the panel clock is the phone's clock plus the drift", () => {
  const clock = panelClock(PANEL, live(state(PANEL.clock_drift, 125)), NOW);

  assert.deepEqual(clock, { time: "10:22", drift: 125 });
});

test("a panel behind shows an earlier time, across midnight", () => {
  const midnight = new Date(2026, 11, 30, 0, 0, 10).getTime();

  assert.equal(panelClock(PANEL, live(state(PANEL.clock_drift, -60)), midnight).time, "23:59");
});

test("no clock without a drift sensor or before it has a number", () => {
  assert.equal(panelClock({}, new Map(), NOW), null);
  assert.equal(panelClock(PANEL, new Map(), NOW), null);
  assert.equal(panelClock(PANEL, live({ id: PANEL.clock_drift, value: null, state: "NA" }), NOW), null);
});

test("the drift shows its sign", () => {
  assert.equal(driftText(42, STRINGS), "+42 s");
  assert.equal(driftText(-3, STRINGS), "−3 s");
  assert.equal(driftText(0, STRINGS), "±0 s");
});

test("the link is down only while the link problem sensor is on", () => {
  assert.equal(linkDown(PANEL, live(state(PANEL.link_problem, true))), true);
  assert.equal(linkDown(PANEL, live(state(PANEL.link_problem, false))), false);
  assert.equal(linkDown({}, new Map()), false);
});

test("summer ventilation turns its switch on or off through its REST URL", () => {
  assert.equal(summerWrite(PANEL, true, NOW).url, "/switch/Sommer%20L%C3%BCftung/turn_on");
  assert.equal(summerWrite(PANEL, false, NOW).url, "/switch/Sommer%20L%C3%BCftung/turn_off");
});

test("sync presses its button and waits for the drift after the next full minute", () => {
  const write = syncWrite(PANEL, NOW);

  assert.equal(write.url, "/button/Sync%20clock/press");
  assert.equal(write.id, PANEL.clock_drift);
  assert.equal(write.after, new Date(2026, 11, 30, 10, 21, 0).getTime());
  assert.equal(write.until, write.after + INTERVAL + PANEL_READ_MARGIN_MS);
});

test("sync without a drift sensor watches nothing", () => {
  assert.equal(syncWrite({ ...PANEL, clock_drift: undefined }, NOW).id, undefined);
});

test("summer ventilation shows the write in flight, then the switch", () => {
  const watches = new Map();
  const states = live(state(PANEL.summer_ventilation, false));

  assert.equal(summerOn(PANEL, states, watches), false);

  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.equal(summerOn(PANEL, states, watches), true);
  assert.equal(watchedWrite(watches, "summer", NOW).value, true);
});

test("a summer write lands when the switch shows it and fails when a later read shows the old value", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.equal(watchState(watches, state(PANEL.summer_ventilation, true), NOW), null);
  assert.equal(watchedWrite(watches, "summer", NOW), null);

  const failed = watchState(watches, state(PANEL.summer_ventilation, false), NOW + 1000);

  assert.equal(failed.value, true);
  assert.equal(watches.size, 0);
});

test("a summer write the switch never shows fails when its time is up; a landed one ends quietly", () => {
  const watches = new Map();
  const write = summerWrite(PANEL, true, NOW);
  startWatch(watches, write);

  assert.deepEqual(expireWatches(watches, write.until - 1), []);
  assert.deepEqual(expireWatches(watches, write.until).map((failed) => failed.url), [write.url]);
  assert.equal(watches.size, 0);

  startWatch(watches, write);
  watchState(watches, state(PANEL.summer_ventilation, true), NOW);

  assert.deepEqual(expireWatches(watches, write.until), []);
  assert.equal(watches.size, 0);
});

test("sync lands on a drift within the tolerance read after the write's minute", () => {
  const watches = new Map();
  const write = syncWrite(PANEL, NOW);
  startWatch(watches, write);

  watchState(watches, state(PANEL.clock_drift, 0), write.after - 1);

  assert.equal(watchedWrite(watches, "sync", write.after).id, PANEL.clock_drift);

  watchState(watches, state(PANEL.clock_drift, SYNC_TOLERANCE_S + 1), write.after);

  assert.notEqual(watchedWrite(watches, "sync", write.after), null);

  watchState(watches, state(PANEL.clock_drift, -SYNC_TOLERANCE_S), write.after);

  assert.equal(watches.size, 0);
});

test("a watched write is no longer pending once its time is up", () => {
  const watches = new Map();
  const write = syncWrite(PANEL, NOW);
  startWatch(watches, write);

  assert.equal(watchedWrite(watches, "sync", write.until), null);
});

test("a new write of the same kind replaces the earlier one", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));
  startWatch(watches, summerWrite(PANEL, false, NOW));

  assert.equal(watches.size, 1);
  assert.equal(watchedWrite(watches, "summer", NOW).value, false);
});

test("a read of the old value before the switch shows the summer write doesn't fail it", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.equal(watchState(watches, state(PANEL.summer_ventilation, false), NOW), null);
  assert.equal(watchedWrite(watches, "summer", NOW).value, true);
});

test("dropping a write the device didn't take forgets it, unless a newer write replaced it", () => {
  const watches = new Map();
  const first = startWatch(watches, summerWrite(PANEL, true, NOW));
  const second = startWatch(watches, summerWrite(PANEL, false, NOW));

  dropWatch(watches, first);

  assert.equal(watchedWrite(watches, "summer", NOW), second);

  dropWatch(watches, second);

  assert.equal(watches.size, 0);
});
