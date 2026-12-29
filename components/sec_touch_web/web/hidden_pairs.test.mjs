import { test } from "node:test";
import assert from "node:assert/strict";

import { hiddenFanNumbers, visiblePairs } from "./hidden_pairs.mjs";

const PAIRS = [1, 2, 3, 5].map((fan_number) => ({ fan_number }));

test("hide lists fan numbers split at commas", () => {
  assert.deepEqual([...hiddenFanNumbers("?hide=2,5")], [2, 5]);
});

test("no hide hides nothing", () => {
  assert.deepEqual(visiblePairs(PAIRS, ""), PAIRS);
  assert.deepEqual(visiblePairs(PAIRS, "?ui=other"), PAIRS);
});

test("hidden pairs leave the list, the others keep their order", () => {
  assert.deepEqual(visiblePairs(PAIRS, "?hide=5,2").map((p) => p.fan_number), [1, 3]);
});

test("entries that aren't whole numbers are skipped", () => {
  assert.deepEqual([...hiddenFanNumbers("?hide=x,2.5,,-1, 3,1e1")], []);
});

test("hide sits anywhere in the query, percent-encoded commas too", () => {
  assert.deepEqual([...hiddenFanNumbers("?a=b&hide=3%2C1")], [3, 1]);
});

test("a fan number the manifest doesn't have hides nothing", () => {
  assert.deepEqual(visiblePairs(PAIRS, "?hide=4"), PAIRS);
});
