// Runs in the test page before the card bundles: the parts of the Home Assistant frontend the cards need,
// and the helpers run.mjs calls to build a row's cards and read what they show.

// Theme colours the level buttons use; read() names a button's mark by them
const COLORS = {
  accent: "rgb(255, 152, 0)",
  disabled: "rgb(189, 189, 189)",
  card: "rgb(255, 255, 255)",
};
document.documentElement.style.cssText = [
  `--accent-color: ${COLORS.accent}`,
  `--disabled-color: ${COLORS.disabled}`,
  `--card-background-color: ${COLORS.card}`,
  "--primary-text-color: rgb(20, 20, 20)",
  "--state-inactive-color: rgb(158, 158, 158)",
  "--feature-color: rgb(85, 184, 210)",
  "font: 14px sans-serif",
].join(";");

// ha-card: card-mod styles a card on its LitElement firstUpdated, so call it once when connected
customElements.define(
  "ha-card",
  class extends HTMLElement {
    constructor() {
      super();
      this.attachShadow({ mode: "open" }).innerHTML = "<style>:host{display:block}</style><slot></slot>";
    }
    connectedCallback() {
      if (!this.firstUpdateDone) {
        this.firstUpdateDone = true;
        queueMicrotask(() => this.firstUpdated?.());
      }
    }
  },
);
// Elements the cards render or card-mod waits for, with nothing to do here
for (const name of [
  "ha-icon",
  "ha-state-icon",
  "ha-ripple",
  "ha-relative-time",
  "home-assistant",
  "home-assistant-main",
  "partial-panel-resolver",
  "hui-view",
]) {
  customElements.define(name, class extends HTMLElement {});
}
window.loadCardHelpers = async () => ({});

// Live render_template subscriptions: card-mod's Jinja, rendered by Home Assistant's engine (window.renderJinja)
let currentStates = {};
const subscriptions = new Set();
const renderInto = async (subscription) => {
  const reply = await window.renderJinja(subscription.template, currentStates);
  subscription.callback(reply.error ? { error: reply.error, level: "ERROR" } : { result: reply.result });
};

window.calls = [];
function makeHass(states) {
  return {
    states,
    user: { name: "test" },
    themes: { darkMode: false, themes: {}, theme: "default" },
    locale: { language: "en", number_format: "language" },
    language: "en",
    translationMetadata: { translations: {} },
    localize: (key) => key,
    entities: {},
    devices: {},
    areas: {},
    services: {},
    config: { unit_system: {} },
    formatEntityState: (stateObj) => stateObj.state,
    formatEntityAttributeValue: (stateObj, attribute) => String(stateObj.attributes[attribute]),
    formatEntityAttributeName: (stateObj, attribute) => attribute,
    formatEntityName: () => "",
    callService: (...args) => window.calls.push(args),
    connection: {
      subscribeEvents: async () => () => {},
      sendMessagePromise: async () => ({}),
      subscribeMessage: async (callback, message) => {
        const subscription = { callback, template: message.template };
        subscriptions.add(subscription);
        await renderInto(subscription);
        return async () => subscriptions.delete(subscription);
      },
    },
  };
}

// card-mod reads hass from <home-assistant> and the panel from its shadow tree
const homeAssistant = document.createElement("home-assistant");
const main = document.createElement("home-assistant-main");
const resolver = document.createElement("partial-panel-resolver");
const panel = document.createElement("div");
panel.panel = { url_path: "lovelace", title: "test" };
panel.route = { path: "" };
homeAssistant.attachShadow({ mode: "open" }).append(main);
main.attachShadow({ mode: "open" }).append(resolver);
resolver.append(panel);
document.body.append(homeAssistant);

const area = document.createElement("div");
area.innerHTML =
  '<div id="mushroom" style="width:140px;padding:10px"></div>' +
  '<div id="buttons" style="display:grid;grid-template-columns:repeat(6,1fr);gap:8px;width:420px;padding:10px"></div>' +
  '<div id="slider" style="width:420px;padding:10px"></div>';
document.body.append(area);

const frames = async () => {
  for (let i = 0; i < 6; i++) {
    await new Promise((resolve) => requestAnimationFrame(resolve));
  }
};
const fanOf = (states) => Object.values(states).find((s) => s.entity_id.startsWith("fan."));

window.build = async ({ mushroom, buttons, slider }, states) => {
  currentStates = states;
  homeAssistant.hass = makeHass(states);
  // A template card-mod has cached would show the last row's text until the next update
  for (const key of Object.keys(window.cardMod_template_cache ?? {})) {
    delete window.cardMod_template_cache[key];
  }
  for (const id of ["mushroom", "buttons", "slider"]) {
    document.getElementById(id).innerHTML = "";
  }
  const add = (parent, tag, config) => {
    const element = document.createElement(tag);
    element.setConfig(config);
    if (tag === "service-call") {
      element.stateObj = fanOf(states);
    }
    element.hass = makeHass(states);
    document.getElementById(parent).append(element);
  };
  add("mushroom", "mushroom-fan-card", mushroom);
  for (const button of buttons) {
    add("buttons", "button-card", button);
  }
  add("slider", "service-call", slider);
  await frames();
};

// New states for the cards on the page, as HA sends them: a new hass, and every template subscription again
window.update = async (states) => {
  currentStates = states;
  homeAssistant.hass = makeHass(states);
  for (const element of document.querySelectorAll("mushroom-fan-card, button-card, service-call")) {
    if (element.localName === "service-call") {
      element.stateObj = fanOf(states);
    }
    element.hass = makeHass(states);
  }
  await Promise.all([...subscriptions].map(renderInto));
  await frames();
};

// The mushroom card's state text: card-mod replaces .primary with its ::after content
async function readStateText() {
  const card = document.querySelector("mushroom-fan-card");
  for (let tries = 0; tries < 100; tries++) {
    const primary = card.shadowRoot
      ?.querySelector("mushroom-state-info")
      ?.shadowRoot?.querySelector(".primary");
    const after = primary && getComputedStyle(primary, "::after");
    if (after && after.content !== "none") {
      return {
        text: after.content.slice(1, -1),
        visible: getComputedStyle(primary).fontSize === "0px" && after.fontSize !== "0px",
      };
    }
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  return { text: "(no state text)", visible: false };
}

function readButtons() {
  return [...document.querySelectorAll("button-card")]
    .map((element, i) => {
      const card = element.shadowRoot.querySelector("ha-card");
      if (!card) {
        return `${i + 1}:not rendered`;
      }
      const background = getComputedStyle(card).backgroundColor;
      const ring = card.style.boxShadow.includes("--accent-color");
      const icon = element.shadowRoot.querySelector("ha-icon, ha-state-icon")?.icon;
      let mark = `odd ${background} ${ring} ${icon}`;
      if (ring && icon === "mdi:clock-outline") {
        mark = "running";
      } else if (!ring && background === COLORS.accent) {
        mark = "set";
      } else if (!ring && background === COLORS.disabled) {
        mark = "last";
      } else if (!ring && background === COLORS.card && icon === "mdi:fan") {
        mark = "";
      }
      return mark && `${i + 1}:${mark}`;
    })
    .filter(Boolean)
    .join(",");
}

function readSlider() {
  const slider = document.querySelector("service-call").shadowRoot.querySelector("custom-feature-slider");
  const part = (selector) => slider.shadowRoot.querySelector(selector);
  const label = part(".label");
  const filled = getComputedStyle(part(".thumb")).visibility !== "hidden";
  const striped = getComputedStyle(part(".thumb .active")).backgroundImage.includes("gradient");
  return {
    label: label ? label.textContent.trim() : "",
    labelShown: !!label && getComputedStyle(label).display !== "none",
    fill: filled ? (striped ? "striped" : "solid") : "empty",
    level: filled ? Math.round(slider.value / slider.step) : 0,
  };
}

window.read = async () => ({ ...(await readStateText()), buttons: readButtons(), slider: readSlider() });

// What a level button's tap sends, without tapping it
window.buttonPercentage = (index) => {
  const element = document.querySelectorAll("button-card")[index];
  return element._getTemplateOrValue(element._stateObj, element._config.tap_action.data.percentage);
};
