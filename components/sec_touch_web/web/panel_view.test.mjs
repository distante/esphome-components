import { test } from "node:test";
import assert from "node:assert/strict";

import { FIXTURE_PROTOCOL as P, FIXTURE_STRINGS as STRINGS, fixtureState as state } from "./fixture_protocol.mjs";
import { fill } from "./pair_view.mjs";
import {
  EVENTS_SETTLE_MS,
  PANEL_READ_MARGIN_MS,
  SUMMER_WATCH,
  SYNC_WATCH,
  clockText,
  driftText,
  dropWatch,
  expireWatches,
  expiryReason,
  linkDown,
  nextPanelChangeMs,
  panelClock,
  panelLook,
  startWatch,
  summerButton,
  summerOn,
  summerWrite,
  syncToleranceS,
  syncWrite,
  watchFailureText,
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
const TOLERANCE_S = syncToleranceS(P);
// 10:20:30 local time.
const NOW = new Date(2026, 11, 30, 10, 20, 30).getTime();

const live = (...messages) => new Map(messages.map((m) => [m.id, m]));

test("the panel clock is the phone's clock plus the drift", () => {
  const clock = panelClock(PANEL, live(state(PANEL.clock_drift, 125)), P, NOW);

  assert.deepEqual(clock, { time: "10:22", drift: 125 });
});

test("a panel behind shows an earlier time, across midnight", () => {
  const midnight = new Date(2026, 11, 30, 0, 0, 10).getTime();

  assert.equal(panelClock(PANEL, live(state(PANEL.clock_drift, -60)), P, midnight).time, "23:59");
});

test("no clock without a drift sensor or before it has a number", () => {
  assert.equal(panelClock({}, new Map(), P, NOW), null);
  assert.equal(panelClock(PANEL, new Map(), P, NOW), null);
  assert.equal(panelClock(PANEL, live({ id: PANEL.clock_drift, value: null, state: "NA" }), P, NOW), null);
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

test("sync presses its button and watches the drift", () => {
  const write = syncWrite(PANEL, P, NOW);

  assert.equal(write.url, "/button/Sync%20clock/press");
  assert.equal(write.id, PANEL.clock_drift);
});

test("sync pressed just before a full minute waits for a read after the device's own next minute", () => {
  // The press reaches the device after the minute turned, so the device waits for the minute after.
  const justBefore = new Date(2026, 11, 30, 10, 20, 59, 800).getTime();
  const deviceWrites = justBefore + P.msPerMinute;

  assert.equal(syncWrite(PANEL, P, justBefore).until, deviceWrites + INTERVAL + PANEL_READ_MARGIN_MS);
});

test("sync without a drift sensor watches nothing", () => {
  assert.equal(syncWrite({ ...PANEL, clock_drift: undefined }, P, NOW).id, undefined);
});

test("summer ventilation shows the write in flight, then the switch", () => {
  const watches = new Map();
  const states = live(state(PANEL.summer_ventilation, false));

  assert.equal(summerOn(PANEL, states, watches), false);

  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.equal(summerOn(PANEL, states, watches), true);
  assert.equal(watchedWrite(watches, SUMMER_WATCH, NOW).value, true);
});

test("a summer write lands when the switch shows it and fails when a later read shows the old value", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.equal(watchState(watches, state(PANEL.summer_ventilation, true), P), null);
  assert.equal(watchedWrite(watches, SUMMER_WATCH, NOW), null);

  const failed = watchState(watches, state(PANEL.summer_ventilation, false), P);

  assert.equal(failed.value, true);
  assert.equal(watches.size, 0);
});

test("a summer write the switch never shows fails once its time is up and /events was open; a landed one ends", () => {
  const watches = new Map();
  const write = summerWrite(PANEL, true, NOW);
  startWatch(watches, write);

  assert.deepEqual(expireWatches(watches, write.until - 1, NOW), []);
  assert.deepEqual(expireWatches(watches, write.until, NOW), []);
  assert.deepEqual(expireWatches(watches, write.until + EVENTS_SETTLE_MS - 1, NOW), []);

  const failed = expireWatches(watches, write.until + EVENTS_SETTLE_MS, NOW);

  assert.deepEqual(failed.map((watch) => watch.url), [write.url]);
  assert.equal(watches.size, 0);

  startWatch(watches, write);
  watchState(watches, state(PANEL.summer_ventilation, true), P);

  assert.deepEqual(expireWatches(watches, write.until, NOW), []);
  assert.equal(watches.size, 0);
});

test("a sync whose time ran out while the page slept waits for /events after the wake, where its drift ends it", () => {
  const watches = new Map();
  const write = syncWrite(PANEL, P, NOW);
  startWatch(watches, write);
  const wake = write.until + 10 * P.msPerMinute;

  assert.deepEqual(expireWatches(watches, wake, NOW), []);
  assert.deepEqual(expireWatches(watches, wake + EVENTS_SETTLE_MS - 1, NOW), []);

  watchState(watches, state(PANEL.clock_drift, 0), P);

  assert.equal(watches.size, 0);
});

test("a watch whose time ran out waits while /events is closed, and fails once /events has been open a while", () => {
  const watches = new Map();
  const write = syncWrite(PANEL, P, NOW);
  startWatch(watches, write);
  const open = write.until + 10 * P.msPerMinute;

  assert.deepEqual(expireWatches(watches, open, null), []);
  assert.deepEqual(expireWatches(watches, open + EVENTS_SETTLE_MS - 1, open), []);
  assert.deepEqual(expireWatches(watches, open + EVENTS_SETTLE_MS, open).map((watch) => watch.url), [write.url]);
});

test("a watch whose time ran out ends when its wait for /events does; none while /events is closed", () => {
  const watches = new Map();
  const write = summerWrite(PANEL, true, NOW);
  startWatch(watches, write);
  const open = write.until + P.msPerS;
  expireWatches(watches, write.until, NOW);

  assert.equal(nextPanelChangeMs(PANEL, new Map(), watches, P, write.until, NOW), EVENTS_SETTLE_MS);
  assert.equal(nextPanelChangeMs(PANEL, new Map(), watches, P, open, null), null);
  assert.equal(nextPanelChangeMs(PANEL, new Map(), watches, P, open, open), EVENTS_SETTLE_MS);
});

test("sync lands on the first drift within the tolerance", () => {
  const watches = new Map();
  startWatch(watches, syncWrite(PANEL, P, NOW));

  watchState(watches, state(PANEL.clock_drift, TOLERANCE_S + 1), P);

  assert.equal(watchedWrite(watches, SYNC_WATCH, NOW).id, PANEL.clock_drift);

  watchState(watches, state(PANEL.clock_drift, -TOLERANCE_S), P);

  assert.equal(watches.size, 0);
});

test("dropping a write the device didn't take brings back the write it replaced", () => {
  const watches = new Map();
  const first = startWatch(watches, summerWrite(PANEL, true, NOW));
  watchState(watches, state(PANEL.summer_ventilation, true), P);
  const second = startWatch(watches, summerWrite(PANEL, false, NOW));

  dropWatch(watches, second);

  assert.equal(watches.get(SUMMER_WATCH), first);
  assert.equal(watchState(watches, state(PANEL.summer_ventilation, false), P), first);
});

test("only the last replaced write comes back", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));
  const middle = startWatch(watches, summerWrite(PANEL, false, NOW));
  const newest = startWatch(watches, summerWrite(PANEL, true, NOW));

  dropWatch(watches, newest);
  dropWatch(watches, middle);

  assert.equal(watches.size, 0);
});

test("the panel looks the same after a drift publish that changes nothing shown", () => {
  const watches = new Map();
  const states = live(state(PANEL.clock_drift, 5), state(PANEL.summer_ventilation, false));
  const before = panelLook(PANEL, states, watches, P, NOW);

  states.set(PANEL.clock_drift, state(PANEL.clock_drift, 5));

  assert.equal(panelLook(PANEL, states, watches, P, NOW + 1000), before);
});

test("the panel looks different on a new clock minute, drift, link state, summer state or sync outcome", () => {
  const watches = new Map();
  const states = live(state(PANEL.clock_drift, 5), state(PANEL.summer_ventilation, false));
  const look = () => panelLook(PANEL, states, watches, P, NOW);
  const before = look();

  assert.notEqual(panelLook(PANEL, states, watches, P, NOW + P.msPerMinute), before);

  const changes = [
    () => states.set(PANEL.clock_drift, state(PANEL.clock_drift, 6)),
    () => states.set(PANEL.link_problem, state(PANEL.link_problem, false)),
    () => states.set(PANEL.link_problem, state(PANEL.link_problem, true)),
    () => states.set(PANEL.summer_ventilation, state(PANEL.summer_ventilation, true)),
    () => startWatch(watches, syncWrite(PANEL, P, NOW)),
    () => watchState(watches, state(PANEL.clock_drift, 0), P),
  ];
  let last = before;
  for (const change of changes) {
    change();
    assert.notEqual(look(), last, String(change));
    last = look();
  }
});

test("the next panel change is the panel clock's next minute or a watched write's end, whichever comes first", () => {
  const watches = new Map();
  const states = live(state(PANEL.clock_drift, 10));
  // The panel clock reads 10:20:40 at NOW.
  assert.equal(nextPanelChangeMs(PANEL, states, watches, P, NOW, NOW), 20 * P.msPerS);

  const write = summerWrite(PANEL, true, NOW);
  startWatch(watches, { ...write, until: NOW + 5 * P.msPerS });

  assert.equal(nextPanelChangeMs(PANEL, states, watches, P, NOW, NOW), 5 * P.msPerS);
});

test("without a clock or a watched write no panel change is ahead", () => {
  assert.equal(nextPanelChangeMs(PANEL, new Map(), new Map(), P, NOW, NOW), null);
});

test("a watched write is no longer pending once its time is up", () => {
  const watches = new Map();
  const write = syncWrite(PANEL, P, NOW);
  startWatch(watches, write);

  assert.equal(watchedWrite(watches, SYNC_WATCH, write.until), null);
});

test("a new write of the same kind replaces the earlier one", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));
  startWatch(watches, summerWrite(PANEL, false, NOW));

  assert.equal(watches.size, 1);
  assert.equal(watchedWrite(watches, SUMMER_WATCH, NOW).value, false);
});

test("a read of the old value before the switch shows the summer write doesn't fail it", () => {
  const watches = new Map();
  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.equal(watchState(watches, state(PANEL.summer_ventilation, false), P), null);
  assert.equal(watchedWrite(watches, SUMMER_WATCH, NOW).value, true);
});

test("dropping a write the device didn't take forgets it, unless a newer write replaced it", () => {
  const watches = new Map();
  const first = startWatch(watches, summerWrite(PANEL, true, NOW));
  const second = startWatch(watches, summerWrite(PANEL, false, NOW));

  dropWatch(watches, first);

  assert.equal(watchedWrite(watches, SUMMER_WATCH, NOW), second);

  const alone = new Map();
  dropWatch(alone, startWatch(alone, summerWrite(PANEL, true, NOW)));

  assert.equal(alone.size, 0);
});

test("the clock text is the panel clock and its drift, and empty without a clock", () => {
  assert.equal(clockText({ time: "10:22", drift: 125 }, STRINGS), `10:22 · ${driftText(125, STRINGS)}`);
  assert.equal(clockText(null, STRINGS), "");
});

test("the sync tolerance covers a late timer, a GET and its retry ahead of the SET, a late read and whole s", () => {
  const behindMs = P.msPerS + 2 * P.taskTimeoutMs + P.lateClockReadMs;
  const worstDrift = -Math.ceil(behindMs / P.msPerS) - 1;
  const watches = new Map();
  startWatch(watches, syncWrite(PANEL, P, NOW));

  watchState(watches, state(PANEL.clock_drift, worstDrift - 1), P);

  assert.equal(watches.size, 1);

  watchState(watches, state(PANEL.clock_drift, worstDrift), P);

  assert.equal(watches.size, 0);
});

test("summer ventilation shows a write in flight at once, with no spinner", () => {
  const watches = new Map();
  const states = live(state(PANEL.summer_ventilation, false));
  startWatch(watches, summerWrite(PANEL, true, NOW));

  assert.deepEqual(summerButton(PANEL, states, watches), { on: true, disabled: false });
  assert.deepEqual(summerButton(PANEL, new Map(), new Map()), { on: false, disabled: true });
});

test("a watched write's toast names summer ventilation's new value, or the panel's sync", () => {
  const reason = "why";
  const toast = (pair, what) => fill(STRINGS.toast, { pair, what, reason });

  assert.equal(watchFailureText(summerWrite(PANEL, true, NOW), reason, STRINGS), toast(STRINGS.summer, STRINGS.on));
  assert.equal(watchFailureText(summerWrite(PANEL, false, NOW), reason, STRINGS), toast(STRINGS.summer, STRINGS.off));
  assert.equal(watchFailureText(syncWrite(PANEL, P, NOW), reason, STRINGS), toast(STRINGS.panel, STRINGS.sync));
});

test("a sync whose time ran out left the clock unchanged; a summer write the switch never showed was not taken", () => {
  assert.equal(expiryReason(syncWrite(PANEL, P, NOW), STRINGS), STRINGS.clock_unchanged);
  assert.equal(expiryReason(summerWrite(PANEL, true, NOW), STRINGS), STRINGS.unsent);
});

test("the drift counts in the protocol's seconds", () => {
  const drift = live(state(PANEL.clock_drift, 60));

  assert.equal(panelClock(PANEL, drift, P, NOW).time, "10:21");
  assert.equal(panelClock(PANEL, drift, { ...P, msPerS: 2 * P.msPerS }, NOW).time, "10:22");
});
