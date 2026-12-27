// The card configs of components/sec_touch/home_assistant.md, read from its YAML blocks as a user copies them.
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import * as yaml from "js-yaml";

const REPO = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
// HA_CARDS_DOC points the tests at another copy of the page, to see them fail on a broken template.
const DOC = process.env.HA_CARDS_DOC ?? join(REPO, "components", "sec_touch", "home_assistant.md");
// The fan entity the Slider Card's YAML names
const SLIDER_DOC_FAN = "fan.esp_ventilation_controller_fan_1";

export const FAN = "fan.test";
export const SENSOR = "sensor.test_running_level";

const blocks = [...readFileSync(DOC, "utf8").matchAll(/```yaml\n([\s\S]*?)```/g)].map((m) => m[1]);
const block = (start) => {
  const found = blocks.filter((b) => b.startsWith(start));
  if (found.length !== 1) {
    throw new Error(`${DOC}: ${found.length} YAML blocks start with "${start}", expected 1`);
  }
  return found[0];
};

const buttonTemplate = yaml.load(block("button_card_templates:")).button_card_templates.sec_touch_fan_button;
const controlTemplate = yaml.load(block("sec_touch_fan_control_template:")).sec_touch_fan_control_template;
const sliderCard = block("type: grid\n");

// decluttering-card's variable replacement (its deep-replace.ts): the card config with [[NAME]] filled in,
// the card's own variables first, then the template's defaults.
function declutter(sensor) {
  const variables = [{ FAN_ENTITY_ID: FAN }, ...(sensor === undefined ? [] : [{ RUNNING_LEVEL_ENTITY_ID: SENSOR }])];
  let json = JSON.stringify(controlTemplate.card);
  for (const variable of [...variables, ...(controlTemplate.default ?? [])]) {
    const [name, value] = Object.entries(variable)[0];
    json = json.replace(new RegExp(`\\[\\[${name}\\]\\]`, "gm"), value);
  }
  return JSON.parse(json);
}

// The Button Card's mushroom-fan-card config
export const mushroomCard = (sensor) => declutter(sensor).cards[0].cards[0];

// The Button Card's six level buttons, each merged with the sec_touch_fan_button template as button-card does
export const levelButtons = (sensor) =>
  declutter(sensor).cards[1].cards.map((card) => ({
    ...structuredClone(buttonTemplate),
    ...card,
    template: undefined,
    variables: { ...buttonTemplate.variables, ...card.variables },
  }));

// The Slider Card's custom-card-features slider entry, with the sensor filled in when one is passed
export function sliderEntry(sensor) {
  let text = sliderCard.replaceAll(SLIDER_DOC_FAN, FAN);
  if (sensor !== undefined) {
    text = text.replaceAll("running_level_sensor = ''", `running_level_sensor = '${SENSOR}'`);
  }
  const card = yaml.load(text);
  return card.cards.flatMap((c) => c.features ?? []).find((f) => f.type === "custom:service-call");
}

// The HA states of a row: the fan, and the sensor when it exists
export function states(row) {
  const all = { [FAN]: { entity_id: FAN, ...row.fan } };
  if (row.sensor != null) {
    all[SENSOR] = { entity_id: SENSOR, state: row.sensor, attributes: {} };
  }
  return all;
}
