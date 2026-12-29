/** The fan numbers `?hide=2,5` lists in `search` (location.search). An entry that isn't a whole number is skipped. */
export function hiddenFanNumbers(search) {
  const list = new URLSearchParams(search).get("hide") ?? "";
  return new Set(list.split(",").filter((entry) => /^\d+$/.test(entry)).map(Number));
}

/** The manifest's `pairs` without those `search` hides. */
export function visiblePairs(pairs, search) {
  const hidden = hiddenFanNumbers(search);
  return pairs.filter((pair) => !hidden.has(pair.fan_number));
}
