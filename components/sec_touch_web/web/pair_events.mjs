import { failWrite } from "./writes.mjs";

function collectIds(value, ids) {
  if (typeof value === "string") {
    ids.add(value);
  } else if (Array.isArray(value)) {
    value.forEach((item) => collectIds(item, ids));
  } else if (value !== null && typeof value === "object") {
    Object.values(value).forEach((item) => collectIds(item, ids));
  }
}

/**
 * The /events ids that concern `pairs` (the shown manifest pairs): every entity id their manifest entries list. A
 * pair's `name` is its display name, the only string in an entry that is no entity id.
 */
export function pairEntityIds(pairs) {
  const ids = new Set();
  for (const { name, ...entities } of pairs) {
    collectIds(entities, ids);
  }
  return ids;
}

/**
 * The pair `fired` (live_states.mjs' fired event) is the write_failed of, and this phone's write it belongs to
 * (writes.mjs failWrite) with /events as `stream`: `{ pair, write }`, or null when it belongs to no write of a pair
 * in `pairs`.
 */
export function failedPairWrite(pairs, writes, fired, protocol, stream) {
  const pair = pairs.find((p) => p.write_failed === fired.id);
  const write = pair && failWrite(writes, pair.fan_number, fired.type, protocol, stream);
  return write ? { pair, write } : null;
}
