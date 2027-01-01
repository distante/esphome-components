import { test } from "node:test";
import assert from "node:assert/strict";

import { applyState } from "./live_states.mjs";

test("a state message is kept under its id", () => {
  const states = new Map();
  const message = { id: "fan/Bad", value: true, state: "ON", speed_level: 2 };

  applyState(states, message);

  assert.deepEqual(states.get("fan/Bad"), message);
});

test("a later message replaces the earlier one", () => {
  const states = new Map();
  applyState(states, { id: "text_sensor/Mode", value: "Usual", state: "Usual" });

  applyState(states, { id: "text_sensor/Mode", value: "Boost", state: "Boost" });

  assert.equal(states.get("text_sensor/Mode").state, "Boost");
});

test("a state message keeps what only the connect message carried, such as a select's options", () => {
  const states = new Map();
  applyState(states, { id: "select/Level", value: "off", state: "off", option: ["off", "level 1"] });

  applyState(states, { id: "select/Level", value: "level 1", state: "level 1" });

  assert.deepEqual(states.get("select/Level").option, ["off", "level 1"]);
  assert.equal(states.get("select/Level").state, "level 1");
});

test("an event that fires is returned with its type", () => {
  assert.deepEqual(applyState(new Map(), { id: "event/Bad write failed", event_type: "refused" }), {
    id: "event/Bad write failed",
    type: "refused",
  });
});

test("the snapshot of an event a phone gets on connect, with its event_types, is not a fresh event", () => {
  const snapshot = { id: "event/Bad write failed", event_type: "refused", event_types: ["refused", "timeout"] };

  assert.equal(applyState(new Map(), snapshot), null);
});

test("an entity that isn't an event returns nothing", () => {
  assert.equal(applyState(new Map(), { id: "fan/Bad", value: false, state: "OFF" }), null);
});

test("an event without a type returns nothing", () => {
  assert.equal(applyState(new Map(), { id: "event/Bad write failed" }), null);
});
