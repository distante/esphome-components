// The header clock follows the minute, and an unconfirmed Sync ends with its toast, with no state in between.
import { chromium } from "/Users/saninn/dev/saninn/esphome-components/.claude/worktrees/176-control-page/tests/ha_cards/node_modules/playwright-core/index.mjs";

const base = `http://localhost:${process.argv[2] ?? 8765}`;
await fetch(`${base}/__reset`);
const browser = await chromium.launch();
const page = await browser.newPage();
page.setDefaultTimeout(3000);
await page.clock.install({ time: new Date(2027, 0, 1, 10, 20, 0) });
await page.goto(base);
await page.waitForSelector('[data-key="sync"]');
await page.waitForTimeout(300);
const before = await page.textContent("#clock");
await page.clock.runFor(60000);
const after = await page.textContent("#clock");
console.log(`clock ${before} -> ${after}: ${before !== after ? "PASS" : "FAIL"}`);

// The mock answers a press with a drift of 0: make it keep the old drift so the sync never shows.
await page.route("**/button/**", (route) => route.fulfill({ status: 200, body: "" }));
await page.click('[data-key="sync"]');
const spinning = await page.getAttribute('[data-key="sync"]', "class");
await page.clock.runFor(60000 + 30000 + 30000 + 1000);
const toast = await page.textContent("#toast");
const stopped = await page.getAttribute('[data-key="sync"]', "class");
console.log(`sync spinner "${spinning}" -> "${stopped}", toast "${toast}": ${spinning === "pending" && stopped === "" && toast.length > 0 ? "PASS" : "FAIL"}`);
await browser.close();
