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

/**
 * The text the page shows in place of an empty pair list, from `strings`: the manifest has no `pairs`, or `?hide=`
 * hid every one of them, leaving `shown`. Null when a pair is shown.
 */
export function emptyListText(pairs, shown, strings) {
  if (shown.length > 0) {
    return null;
  }
  return pairs.length === 0 ? strings.no_pairs : strings.all_hidden;
}
