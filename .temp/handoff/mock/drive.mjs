// Drives every control of the control page against the mock, with a mouse and with touch, alone and right after a
// time input or the level select had the focus. Usage: node drive.mjs <port>
import { chromium } from "/Users/saninn/dev/saninn/esphome-components/.claude/worktrees/176-control-page/tests/ha_cards/node_modules/playwright-core/index.mjs";

const port = Number(process.argv[2] ?? 8765);
const base = `http://localhost:${port}`;
const results = [];
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const posts = async () => (await fetch(`${base}/__posts`)).json();

const SEL = {
  open: '[data-key="open:1"]',
  done: "#done",
  summary: "#program-heading",
  level: (n) => `[data-key="level:${n}"]`,
  mode: (m) => `[data-key="mode:${m}"]`,
  toggle: (n) => `[data-key="enabled:${n}"]`,
  time: (n) => `#rows li:nth-child(${n}) input[type=time]`,
  select: (n) => `#rows li:nth-child(${n}) select`,
  step: (pair, d) => `[data-key="step:${pair}:${d}"]`,
  summer: '[data-key="summer"]',
  sync: '[data-key="sync"]',
};

async function fresh(page) {
  await fetch(`${base}/__reset`);
  await page.goto(base);
  await page.waitForSelector(SEL.open);
  await sleep(200);
  await fetch(`${base}/__reset`);
}

async function press(page, touch, selector) {
  if (touch) {
    await page.locator(selector).tap();
  } else {
    await page.locator(selector).click();
  }
}

const sheetOpen = (page) => page.evaluate(() => document.getElementById("sheet").open);
const programOpen = (page) => page.evaluate(() => document.getElementById("program").open);

async function openSheet(page, touch) {
  await press(page, touch, SEL.open);
  await sleep(100);
}

function record(mode, name, ok, detail) {
  results.push({ mode, name, ok, detail });
}

async function check(page, touch, mode, name, act, expect) {
  await fresh(page);
  await page.evaluate(() => (window.__prevented = []));
  try {
    await act();
    await sleep(600);
    const sent = await posts();
    const [ok, detail] = await expect(sent);
    const prevented = await page.evaluate(() => window.__prevented);
    record(mode, name, ok && prevented.length === 0, `${detail}${prevented.length ? ` PREVENTED ${prevented}` : ""}`);
  } catch (error) {
    record(mode, name, false, `error: ${error.message.split("\n")[0]}`);
  }
}

const has = (sent, part) => sent.some((p) => p.includes(part));
const effects = {
  level4: { sel: SEL.level(4), test: (s) => has(s, "/fan/Küche/turn_on?speed_level=4") },
  modeSleep: { sel: SEL.mode("Sleep"), test: (s) => has(s, "/sec_touch/mode?fan_number=1&mode=Sleep") },
  toggle2: { sel: SEL.toggle(2), test: (s) => has(s, "switch time 2 enabled/turn_off") },
};

async function run(touch) {
  const mode = touch ? "touch" : "mouse";
  const browser = await chromium.launch();
  const context = await browser.newContext({ hasTouch: touch, viewport: { width: 400, height: 800 } });
  const page = await context.newPage();
  page.setDefaultTimeout(3000);
  page.on("pageerror", (e) => record(mode, "page error", false, e.message));
  await page.addInitScript(() => {
    window.__prevented = [];
    addEventListener("click", (e) => {
      if (e.defaultPrevented) {
        window.__prevented.push(e.target.tagName + (e.target.id ? `#${e.target.id}` : ""));
      }
    });
  });

  // Alone.
  await check(page, touch, mode, "row opens the sheet", () => openSheet(page, touch), async () => [await sheetOpen(page), ""]);
  await check(page, touch, mode, "summary unfolds the time program", async () => {
    await openSheet(page, touch);
    await press(page, touch, SEL.summary);
  }, async () => [await programOpen(page), ""]);
  await check(page, touch, mode, "Done closes the sheet", async () => {
    await openSheet(page, touch);
    await press(page, touch, SEL.done);
  }, async () => [!(await sheetOpen(page)), ""]);
  await check(page, touch, mode, "backdrop closes the sheet", async () => {
    await openSheet(page, touch);
    if (touch) {
      await page.touchscreen.tap(200, 10);
    } else {
      await page.mouse.click(200, 10);
    }
  }, async () => [!(await sheetOpen(page)), ""]);
  for (const [name, effect] of Object.entries(effects)) {
    await check(page, touch, mode, `${name} alone`, async () => {
      await openSheet(page, touch);
      await page.locator(SEL.summary).click();
      await press(page, touch, effect.sel);
    }, async (s) => [effect.test(s), JSON.stringify(s)]);
  }
  await check(page, touch, mode, "time input writes on blur", async () => {
    await openSheet(page, touch);
    await page.locator(SEL.summary).click();
    await page.fill(SEL.time(1), "07:15");
    await press(page, touch, "#sheet-title");
  }, async (s) => [has(s, "switch time 1 time/set?value=07%3A15") || has(s, "switch time 1 time/set?value=07:15"), JSON.stringify(s)]);
  await check(page, touch, mode, "level select writes on change", async () => {
    await openSheet(page, touch);
    await page.locator(SEL.summary).click();
    await page.selectOption(SEL.select(2), "level 4");
  }, async (s) => [has(s, "switch time 2 level/set?option=level"), JSON.stringify(s)]);
  await check(page, touch, mode, "− and + on the list", async () => {
    await press(page, touch, SEL.step(2, 1));
    await sleep(500);
    await press(page, touch, SEL.step(2, -1));
  }, async (s) => [has(s, "/fan/Bad/turn_on?speed_level=3") && has(s, "/fan/Bad/turn_on?speed_level=2"), JSON.stringify(s)]);
  await check(page, touch, mode, "summer toggle", () => press(page, touch, SEL.summer),
    async (s) => [has(s, "/switch/Summer ventilation/turn_on"), JSON.stringify(s)]);
  await check(page, touch, mode, "Sync", () => press(page, touch, SEL.sync),
    async (s) => [has(s, "/button/Sync clock/press"), JSON.stringify(s)]);

  // Right after a time input or the level select had the focus, with and without an edit.
  const priors = [
    ["time focused", async () => press(page, touch, SEL.time(1)), (s) => !has(s, "time/set")],
    ["time edited", async () => page.fill(SEL.time(1), "07:45"), (s) => has(s, "switch time 1 time/set")],
    ["select focused", async () => page.locator(SEL.select(1)).focus(), () => true],
  ];
  for (const [prior, act, priorOk] of priors) {
    const before = async () => {
      await openSheet(page, touch);
      await page.locator(SEL.summary).click();
      await act();
    };
    for (const [name, effect] of Object.entries(effects)) {
      await check(page, touch, mode, `${prior} → ${name}`, async () => {
        await before();
        await press(page, touch, effect.sel);
      }, async (s) => [effect.test(s) && priorOk(s), JSON.stringify(s)]);
    }
    await check(page, touch, mode, `${prior} → summary folds`, async () => {
      await before();
      await press(page, touch, SEL.summary);
    }, async (s) => [!(await programOpen(page)) && priorOk(s), JSON.stringify(s)]);
    await check(page, touch, mode, `${prior} → Done`, async () => {
      await before();
      await press(page, touch, SEL.done);
    }, async (s) => [!(await sheetOpen(page)) && priorOk(s), JSON.stringify(s)]);
    await check(page, touch, mode, `${prior} → other time input`, async () => {
      await before();
      await press(page, touch, SEL.time(3));
    }, async (s) => [(await page.evaluate(() => document.activeElement.type)) === "time" && priorOk(s), JSON.stringify(s)]);
  }

  // A second edit while the first time write is in flight goes out too.
  await check(page, touch, mode, "time edited → edit another time input", async () => {
    await openSheet(page, touch);
    await page.locator(SEL.summary).click();
    await page.fill(SEL.time(1), "07:45");
    await press(page, touch, SEL.time(3));
    await page.fill(SEL.time(3), "23:10");
    await press(page, touch, "#sheet-title");
  }, async (s) => [has(s, "switch time 1 time/set") && has(s, "switch time 3 time/set"), JSON.stringify(s)]);
  await check(page, touch, mode, "time edited → pick a level select", async () => {
    await openSheet(page, touch);
    await page.locator(SEL.summary).click();
    await page.fill(SEL.time(1), "07:45");
    await press(page, touch, SEL.select(3));
    await page.selectOption(SEL.select(3), "level 5");
  }, async (s) => [has(s, "switch time 1 time/set") && has(s, "switch time 3 level/set?option=level%205"),
    JSON.stringify(s)]);

  // Another phone changes the focused time: the unedited input writes nothing and then shows the new time.
  await check(page, touch, mode, "unedited focused time keeps another phone's change", async () => {
    await openSheet(page, touch);
    await page.locator(SEL.summary).click();
    await press(page, touch, SEL.time(1));
    const id = encodeURIComponent("time/Küche switch time 1 time");
    await fetch(`${base}/__set?id=${id}&value=${encodeURIComponent(JSON.stringify("08:00:00"))}`);
    await sleep(200);
    await press(page, touch, "#sheet-title");
  }, async (s) => {
    const shown = await page.locator(SEL.time(1)).inputValue();
    return [!has(s, "time/set") && shown === "08:00", `${JSON.stringify(s)} shown ${shown}`];
  });

  await browser.close();
}

await run(false);
await run(true);
for (const r of results) {
  console.log(`${r.ok ? "PASS" : "FAIL"} [${r.mode}] ${r.name}${r.ok ? "" : ` — ${r.detail}`}`);
}
console.log(`${results.filter((r) => r.ok).length}/${results.length} passed`);
