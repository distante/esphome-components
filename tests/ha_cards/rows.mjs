// What the fan cards must show, one row per pair state. The expected values are the "What the cards show"
// table of components/sec_touch/home_assistant.md, written out by hand.
//
// sensor: undefined = no running level sensor passed to the cards, null = passed but the entity doesn't exist.
// mark: the level buttons drawn marked, as "<level>:<set|last|running>", comma-separated; "" = none.

const AUTOMATIC_TIME = "Automatic Time";
const SPEED_COUNT = { split: 6, eleven: 11 };
// The level a split-mode fan keeps showing when it can't show the running level
const KEPT_LEVEL = 3;
// The level the fan shows when it can't show the running level (readme "Fan in Automatik Zeit")
const SHOWN_WHEN_NOT_FOLLOWING = { split: KEPT_LEVEL, eleven: 10 };

const rows = [];
for (const mode of ["split", "eleven"]) {
  const fan = (state, level, preset) => ({
    state,
    attributes: {
      percentage: Math.floor((level * 100) / SPEED_COUNT[mode]),
      percentage_step: 100 / SPEED_COUNT[mode],
      preset_mode: preset,
    },
  });
  const add = (name, fanState, sensor, mark, text, label) =>
    rows.push({ mode, name, fan: fanState, sensor, mark, text, label });

  // Outside Automatik Zeit the sensor changes nothing
  for (const sensor of [undefined, "not running"]) {
    for (let n = 1; n <= 6; n++) {
      add(`Normal, on at ${n}`, fan("on", n, "Normal"), sensor, `${n}:set`, "On", `Speed ${n}`);
    }
    add("Normal, off, last level 3", fan("off", 3, "Normal"), sensor, "3:last", "Off", "Off");
    for (const [preset, level] of [["Burst", 7], ["Automatic Humidity", 8], ["Automatic CO2", 9], ["Sleep", 11]]) {
      const shownLevel = mode === "split" ? (preset === "Burst" ? 6 : KEPT_LEVEL) : level;
      add(preset, fan("on", shownLevel, preset), sensor, "", "On", preset);
    }
    if (mode === "eleven") {
      // The fan publishes the new level before the preset reads back
      add("Normal, level 7 until the preset reads back", fan("on", 7, "Normal"), sensor, "", "On", "On");
    }
    add("fan unavailable", { state: "unavailable", attributes: {} }, sensor, "", "Unavailable", "Unavailable");
  }

  const notFollowing = fan("on", SHOWN_WHEN_NOT_FOLLOWING[mode], AUTOMATIC_TIME);
  for (let n = 1; n <= 6; n++) {
    for (const sensor of [undefined, `level ${n}`]) {
      add(`Auto, runs ${n}`, fan("on", n, AUTOMATIC_TIME), sensor, `${n}:running`, `Auto · Speed ${n}`, `Auto · Speed ${n}`);
    }
  }
  for (const sensor of [undefined, "off"]) {
    add("Auto, runs 0, last level 3", fan("off", 3, AUTOMATIC_TIME), sensor, "", "Auto · Off", "Auto · Off");
  }
  for (const [sensor, text] of [
    ["Burst", "Burst"],
    ["Automatic Humidity", "Automatic Humidity"],
    ["Automatic CO2", "Automatic CO2"],
    ["none", "None"],
    ["conflict", "Conflict"],
  ]) {
    add(`Auto, ${sensor}`, notFollowing, sensor, "", `Auto · ${text}`, `Auto · ${text}`);
  }
  for (const sensor of ["unknown", "unavailable", "not running", null]) {
    add(`Auto, sensor ${sensor ?? "entity missing"}`, notFollowing, sensor, "", "Auto", "Auto");
  }
  // The documented no-sensor limit: split mode marks the kept level, eleven-speed mode knows it doesn't know
  const kept = mode === "split";
  add(
    "Auto, runs 7-9/none/conflict, no sensor",
    notFollowing,
    undefined,
    kept ? `${KEPT_LEVEL}:running` : "",
    kept ? `Auto · Speed ${KEPT_LEVEL}` : "Auto",
    kept ? `Auto · Speed ${KEPT_LEVEL}` : "Auto",
  );
  add("Auto, follow_time_program: false, runs 5", notFollowing, "level 5", "5:running", "Auto · Speed 5", "Auto · Speed 5");
}

export { SPEED_COUNT };
export default rows;
