// Runs the fan cards of components/sec_touch/home_assistant.md in the real card bundles (headless Chromium)
// with Home Assistant's own Jinja, once per button-card version, and checks every row of rows.mjs.
// Setup: setup.sh. Prints a table per version; exits 1 if any check fails.
import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import rows, { SPEED_COUNT } from "./rows.mjs";
import { levelButtons, mushroomCard, sliderEntry, states } from "./docs.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const CARDS = join(HERE, ".cards");
const BUTTON_CARD_VERSIONS = ["7.1.1", "6.0.0"];
// Any http origin: card-mod reads localStorage, which about:blank refuses
const PAGE_URL = "http://ha-cards.test/";
// playwright-core reads the browsers folder when it loads
process.env.PLAYWRIGHT_BROWSERS_PATH ??= join(HERE, ".browsers");
const { chromium } = await import("playwright-core");

function startJinja() {
  const server = spawn(join(HERE, ".venv", "bin", "python"), ["-I", join(HERE, "jinja_server.py")], {
    stdio: ["pipe", "pipe", "inherit"],
  });
  const waiting = [];
  createInterface({ input: server.stdout }).on("line", (line) => waiting.shift()(JSON.parse(line)));
  return {
    render: (template, states) =>
      new Promise((resolve) => {
        waiting.push(resolve);
        server.stdin.write(JSON.stringify({ template, states }) + "\n");
      }),
    stop: () => server.stdin.end(),
  };
}

async function openPage(browser, jinja, buttonCardVersion) {
  const page = await browser.newPage({ viewport: { width: 700, height: 400 } });
  const errors = new Set();
  page.on("pageerror", (error) => errors.add(error.message));
  page.on("console", (message) => message.type() === "error" && errors.add(message.text()));
  await page.exposeFunction("renderJinja", jinja.render);
  await page.route(`${PAGE_URL}**`, (route) => route.fulfill({ contentType: "text/html", body: "<!DOCTYPE html>" }));
  await page.goto(PAGE_URL);
  await page.addScriptTag({ path: join(HERE, "stub_page.js") });
  for (const file of [
    `button-card-${buttonCardVersion}.js`,
    "custom-card-features-4.11.3.js",
    "mushroom-5.5.1.js",
    "card-mod-4.2.1.js",
  ]) {
    await page.addScriptTag({ path: join(CARDS, file), type: "module" });
  }
  await page.waitForFunction(() => ["button-card", "service-call", "mushroom-fan-card"].every((n) => customElements.get(n)));
  return { page, errors };
}

const cardsOf = (sensor) => ({ mushroom: mushroomCard(sensor), buttons: levelButtons(sensor), slider: sliderEntry(sensor) });
const show = (sensor) => (sensor === undefined ? "—" : sensor === null ? "(missing)" : sensor);

// Every row: buttons, state text and slider as the table says
async function checkRows(page) {
  const lines = [];
  let failed = 0;
  for (const row of rows) {
    await page.evaluate(([cards, s]) => window.build(cards, s), [cardsOf(row.sensor), states(row)]);
    const got = await page.evaluate(() => window.read());
    const level = /Speed (\d)$/.exec(row.label)?.[1];
    const fill = level ? (row.label.startsWith("Auto") ? "striped" : "solid") : "empty";
    const ok =
      got.buttons === row.mark &&
      got.text === row.text &&
      got.visible &&
      got.slider.label === row.label &&
      got.slider.labelShown &&
      got.slider.fill === fill &&
      got.slider.level === Number(level ?? 0);
    failed += ok ? 0 : 1;
    const text = got.visible ? got.text : `(hidden) ${got.text}`;
    const label = got.slider.labelShown ? got.slider.label : `(hidden) ${got.slider.label}`;
    const sliderFill = got.slider.fill + (got.slider.fill === "empty" ? "" : ` ${got.slider.level}`);
    lines.push([ok ? "ok" : "FAIL", row.mode, row.name, show(row.sensor), got.buttons || "none", text, label, sliderFill]);
  }
  console.log("| | Mode | Pair | Sensor | Buttons | State text | Slider label | Slider fill |");
  console.log("|---|---|---|---|---|---|---|---|");
  for (const line of lines) {
    console.log(`| ${line.join(" | ")} |`);
  }
  return failed;
}

// The slider at each level and each level button send fan.set_percentage for levels 1-6
async function checkActions(page) {
  let failed = 0;
  for (const mode of Object.keys(SPEED_COUNT)) {
    const row = rows.find((r) => r.mode === mode && r.name === "Normal, on at 2" && r.sensor === undefined);
    await page.evaluate(([cards, s]) => window.build(cards, s), [cardsOf(undefined), states(row)]);
    await page.waitForTimeout(300);
    const box = await page.locator("custom-feature-slider").boundingBox();
    const calls = [];
    const buttons = [];
    for (let n = 1; n <= 6; n++) {
      await page.evaluate(() => (window.calls = []));
      await page.mouse.click(box.x + 6 + ((box.width - 12) * (n - 1)) / 5, box.y + 20);
      await page.waitForTimeout(30);
      calls.push(...(await page.evaluate(() => window.calls.map((c) => [`${c[0]}.${c[1]}`, c[2].percentage]))));
      buttons.push(await page.evaluate((i) => window.buttonPercentage(i), n - 1));
    }
    // HA turns a percentage into a level with ceil
    const levels = (percentages) => percentages.map((p) => Math.ceil((Number(p) * SPEED_COUNT[mode]) / 100)).join(" ");
    const sent = calls.map((c) => c[1]);
    const ok = levels(sent) === "1 2 3 4 5 6" && levels(buttons) === "1 2 3 4 5 6" && calls.every((c) => c[0] === "fan.set_percentage");
    failed += ok ? 0 : 1;
    console.log(`${ok ? "ok" : "FAIL"} ${mode}: slider sends ${sent} = levels ${levels(sent)}; buttons send ${buttons} = levels ${levels(buttons)}`);
  }
  return failed;
}

// A change of the sensor alone redraws all three cards
async function checkSensorOnlyRedraw(page) {
  const row = rows.find((r) => r.mode === "split" && r.name.includes("follow_time_program"));
  const before = { ...row, sensor: "level 5" };
  const after = { ...row, sensor: "level 2" };
  await page.evaluate(([cards, s]) => window.build(cards, s), [cardsOf(before.sensor), states(before)]);
  const one = await page.evaluate(() => window.read());
  await page.evaluate((s) => window.update(s), states(after));
  const two = await page.evaluate(() => window.read());
  const ok =
    one.buttons === "5:running" &&
    two.buttons === "2:running" &&
    two.text === "Auto · Speed 2" &&
    two.slider.label === "Auto · Speed 2";
  console.log(
    `${ok ? "ok" : "FAIL"} sensor alone level 5 -> level 2: buttons ${one.buttons} -> ${two.buttons}, ` +
      `state text ${one.text} -> ${two.text}, slider ${one.slider.label} -> ${two.slider.label}`,
  );
  return ok ? 0 : 1;
}

const jinja = startJinja();
const browser = await chromium.launch();
let failed = 0;
try {
  for (const version of BUTTON_CARD_VERSIONS) {
    console.log(`\n## button-card ${version}\n`);
    const { page, errors } = await openPage(browser, jinja, version);
    const before = failed;
    failed += await checkRows(page);
    failed += await checkActions(page);
    failed += await checkSensorOnlyRedraw(page);
    console.log(`\nbutton-card ${version}: ${rows.length} rows, ${failed - before} checks failed`);
    if (errors.size) {
      console.log(`page errors: ${[...errors].join(" / ")}`);
    }
    await page.close();
  }
} finally {
  await browser.close();
  jinja.stop();
}
process.exit(failed ? 1 : 0);
