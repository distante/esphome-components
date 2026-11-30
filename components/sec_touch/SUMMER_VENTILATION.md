# Sniffer Report: Summer Ventilation — Attribute 48

**Date:** 2026-05-30
**Device:** `esp-ventilation-controller` (sec_touch protocol)
**Method:** 4 sniffer captures (2× OFF, 2× ON) across full property range 1–208

---

## Finding

**Property ID `48` controls Summer Ventilation.**

The controller sends and expects the value as a raw string:

| State | On the wire |
|-------|-------------|
| ON    | `0A00`      |
| OFF   | `0800`      |

Consistent across all four captures. No other property changed reliably between states.

> **Important:** listeners get the raw string, and the switch reads it strictly: only
> the two values above change its state ([Unknown values](readme.md#unknown-values)). A SET
> **must** send one of the two values above as the full string: a number such as `0`/`800`
> is silently ignored by the device.

---

## Semantics

This is a **global setting** — it is not per-fan and applies to the entire controller.

---

## Implementation Notes

- **Property ID:** `48`
- **Type:** string value on the wire (`0A00` / `0800`), not a plain integer
- **Write to activate summer ventilation:** set property `48` to `0A00`
- **Write to deactivate summer ventilation:** set property `48` to `0800` (default/restore value)
- No per-fan targeting needed — a single write to property 48 affects the whole system
- Should be exposed as a global entity in the `group_settings` web server sorting group, not attached to any fan group

---

## Source Logs

| File | State |
|------|-------|
| [OFF_1.log](OFF_1.log) | OFF (first capture) |
| [OFF_2.log](OFF_2.log) | OFF (second capture) |
| [ON_1.log](ON_1.log)  | ON (first capture)  |
| [ON_2.log](ON_2.log)  | ON (second capture) |
