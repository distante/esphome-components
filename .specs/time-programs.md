# Time programs in Home Assistant

## Goal

Show and edit each fan pair's **time program** (panel: Zeitprogramm) in Home Assistant: its 5 **switch times**, each with a time, a **level** and an **enabled** flag. Also show which switch time is in effect and what comes next, and set a whole program in one call.

The panel's layout of the program (one block of 11 property IDs per pair) and how sure each part is are in the sec_touch readme, "[Time programs](../components/sec_touch/readme.md#time-programs-zeitprogramm-ids-101166)". This spec doesn't repeat them.

Terms (time program, switch time, enabled, level, switch time in effect) are defined in [`GLOSSARY.md`](../GLOSSARY.md). Each section links the ticket on the map [Wayfinder: time programs in Home Assistant](https://github.com/distante/esphome-components/issues/111) that holds its full reasoning.

**Platform:** any sec_touch target. Sub-devices with `relation:` need ESPHome 2026.11.0, the only version the repo tests.

---

## Known-property catalogue

Decided in [How do the time-program blocks enter the known-property catalogue?](https://github.com/distante/esphome-components/issues/114).

All 66 IDs (101–166) become known properties in one change. From then on they drop out of the sniffer's discover goal and its write probes, and the check goal shows them.

| Array in `protocol_ids.h` | Size | IDs, pair-major |
|---|---|---|
| `TIME_PROGRAM_ENABLED_IDS` | 6 | 101, 112, 123, 134, 145, 156 |
| `TIME_PROGRAM_TIME_IDS` | 30 | 102–106, 113–117, … 157–161 |
| `TIME_PROGRAM_LEVEL_IDS` | 30 | 107–111, 118–122, … 162–166 |

- A `static_assert` checks the stride of 11 between pairs. The arrays are the IDs' one source ([Reuse existing definitions](../.claude/skills/coding-standards/SKILL.md#reuse-existing-definitions)): no `101 + 11·(n−1)` anywhere.
- `GLOBAL_SETTING_IDS` stays `{48, 1, 2}`. `is_known_property()`, `max_known_property_id()` and the page's `knownIds()` add the three arrays.
- `sniffer_page.py` parses them with its existing forms; it needs no new form.
- The `time_programs` codegen passes only the pair number (1–6) and switch-time numbers (1–5); C++ looks the IDs up.

**Meaning** (in `known_property_meaning.h` and `known_meaning.mjs`, once each, like the existing rules). This table is the only definition of each field's valid values:

| Field | Matches | Shows | Otherwise |
|---|---|---|---|
| Level | whole decimal 0–`AUTOMATIC_CO2_LEVEL` (9) | the `LEVEL_NAMES` name | `unexpected value x` (10, 11 and 255 included) |
| Enabled | 2 hex digits, either case, ≤ `1F` | `1, 2 enabled` · `none enabled` | `unexpected value x` |
| Time | exactly `HH:MM:SS`, HH 00–23, MM and SS 00–59, after the usual ASCII trim | the trimmed value, like date and clock | `unexpected value x` |

The enabled and time rules are new decode rules: the sniffer spec's [Known-property catalogue](sniffer.md#known-property-catalogue) is amended to list them.

**Check page:** each fan card gets a time-program table: switch times 1–5 × time, level, enabled, each with its meaning and the unexpected flag.

---

## Configuration

Decided in [What do a fan pair's time-program entities look like in YAML and HA?](https://github.com/distante/esphome-components/issues/113), with the entries added by [How do time-program writes from HA work safely?](https://github.com/distante/esphome-components/issues/117) and [Should sec_touch compute which switch time is in effect, and how is it shown?](https://github.com/distante/esphome-components/issues/120). The `web_server` key comes from [Time programs: a pair-level web_server sorting group for all its entities](https://github.com/distante/esphome-components/issues/145).

Time programs are **opt-in per pair**, in a list under the hub:

```yaml
sec_touch:
  time_programs_update_interval: 5min   # optional, default 5min
  time_programs:
    - fan_number: 1               # required, 1–6, once per list
      name: "Kellerraum"          # optional
      switch_times: [1, 2]        # optional, default [1, 2, 3, 4, 5]
      web_server:                 # optional, every entity of the pair
        sorting_group_id: group_1
      refresh:                    # optional button
        name: "Refresh"
      switch_time_in_effect:      # optional text_sensor
        name: "Switch time in effect"
      running_level:              # optional text_sensor
        name: "Running level"
      next_level:                 # optional text_sensor
        name: "Next level"
      next_change:                # optional timestamp text_sensor
        name: "Next change"
        time_id: ha_time          # optional with a single time source
```

| Key | Rule |
|---|---|
| `fan_number` | 1–6. A pair listed twice is a config error. Block 6 is handled like any pair. |
| Not listed | No entities and no sub-device for that pair. Its block is polled only with a live state ([Reading](#reading)). |
| `name` | The pair name ([where it shows](#sub-device)). Without it, the pair's `fan:` entry name; without a fan entry, `Fan pair N`. |
| `switch_times` | Only listed switch times get the 3 field entities. A switch time enabled on the panel but not listed stays hidden in HA. 1–5, no duplicates. |
| `web_server` | Optional. ESPHome's entity `web_server:` block (e.g. `sorting_group_id`). sec_touch copies it into every entity of the pair before the entity schemas run, like `device_id` ([Sub-device](#sub-device)). |
| `web_server` on an optional entity entry | Replaces the pair's whole block for that entity. |
| Sort order | Within a group, the v3 page sorts by `sorting_weight` (default 50), then by name, case-insensitive. |
| `next_change` | Needs a `time:` source; none is a config error. |
| Live-state entries | Need this hub's `fan:` entry for that pair, which polls the pair's level ID; none is a config error. |
| `running_level` or `switch_time_in_effect` with `filters:` | With `sec_touch_web:`, a config error on a pair the control page shows when web_server serves the entity: the page matches its raw words, `running_level`'s against the level names and `switch_time_in_effect`'s against the switch time name prefix. An entity web_server doesn't serve may keep them. |
| `time_programs_update_interval` | Positive time period. |
| `write_failed` | Not a key here: it is a config error that points to the pair's fan, where the event sits ([readme](../components/sec_touch/readme.md#write-failures), decided in [What component and YAML shape does the control page have?](https://github.com/distante/esphome-components/issues/181)). |

### Sub-device

Decided in [Can a component give its entities a sub-device without the user declaring it?](https://github.com/distante/esphome-components/issues/125) ([research](https://github.com/distante/esphome-components/blob/research/component-sub-devices/.specs/research/component-sub-devices.md)). ESPHome builds sub-devices only from `esphome: devices:`, so sec_touch can't create one itself.

```yaml
packages:
  sec_touch_devices: github://distante/esphome-components/components/sec_touch/examples/time-program-devices.yaml@stable

sec_touch:
  time_programs:
    - fan_number: 1
      device_id: sec_touch_pair_1_time_program   # optional
```

| Key | Rule |
|---|---|
| `device_id` | Optional. The ID of a device the user declares in `esphome: devices:`. ESPHome 2026.11.0 requires `relation:` on each device (`esphome/esphome/core/config.py`, `DEVICE_SCHEMA`); `relation: child` fits. sec_touch copies it into the config of every entity of that pair **before** the entity schemas are validated, so ESPHome's per-device duplicate-name check, the API and MQTT see it. |
| Without `device_id` | The pair's entities sit on the node's device, and each default name gets the pair name in front: `Kellerraum Switch time 1 time`. |
| Package | `components/sec_touch/examples/time-program-devices.yaml` declares 6 devices, `sec_touch_pair_N_time_program`, named `Fan pair N time program`, `relation: child`. A user who wants other names or fewer devices copies its block into their own `esphome: devices:` instead. |
| `device_id` on an optional entity entry (`refresh`, live-state entries) | Wins over the pair's `device_id` for that entity. The 15 field entities always follow the pair. |

---

## Entities

Decided in [Which ESPHome entity types and grouping fit a time program?](https://github.com/distante/esphome-components/issues/112) ([research](https://github.com/distante/esphome-components/blob/research/time-program-entities/.specs/research/time-program-entities.md)) and [What do a fan pair's time-program entities look like in YAML and HA?](https://github.com/distante/esphome-components/issues/113).

Per listed switch time *N*, always created:

| Field | Entity | Default name | Value |
|---|---|---|---|
| Time | `datetime`, `type: time` | `Switch time N time` | `HH:MM`; HA keeps seconds, the panel's are always `00` |
| Level | `select`, options = the `LEVEL_NAMES` names the [meaning rule](#known-property-catalogue) accepts | `Switch time N level` | option index = level |
| Enabled | `switch` | `Switch time N enabled` | bit *N−1* of the pair's enabled mask |

- Names are English. With a `device_id` they are the same on every pair, and the sub-device tells them apart; without one they get the pair-name prefix ([Sub-device](#sub-device)). The field entities keep these names; only the optional entities (`refresh`, live state) take the usual ESPHome `name:`.
- `entity_category`:

  | Entities | Category |
  |---|---|
  | 15 field entities | `config`, so HA lists them in the device page's Configuration section |
  | `refresh` | `config` |
  | live-state entities | none |

- The switches keep `restore_mode: ALWAYS_OFF` and never call `restore()`: a boot never writes to the panel.
- A value the [meaning rule](#known-property-catalogue) marks unexpected leaves the select, datetime and switches as they were (with no state before their first good value), logs a warning, and nothing is written.

Optional per pair: `refresh` (button) and the [live-state](#live-state) entities. The pair's `write_failed` event sits on its fan ([readme](../components/sec_touch/readme.md#write-failures), decided in [What component and YAML shape does the control page have?](https://github.com/distante/esphome-components/issues/181)); time-program writes fire it.

---

## Reading

Decided in [Should sec_touch compute which switch time is in effect, and how is it shown?](https://github.com/distante/esphome-components/issues/120).

- **Own poll:** every `time_programs_update_interval` (default 5 min), the hub queues GETs for each listed pair and each pair with a live state. It skips an ID whose GET is already queued, and queues none during a scan. This is separate from the 5 s fan poll and the 30 s global-settings poll.
- **Which IDs:** the enabled ID and the time and level IDs of the listed switch times. With a live state (a following [fan](#fan) or any live-state entity), the pair's **whole block** (11 IDs), whatever `switch_times` says, with or without a `time_programs:` entry, in every mode.
- **Panel clock:** with a live state on any pair, ID 2 (clock) is polled on the global-settings poll, as for `clock_drift`. ID 1 (date) only with `clock_drift`; the hub polls it right before ID 2, whatever the registration order.
- **First poll:** right after boot, like the global settings.
- **`refresh` button:** one press queues the same GETs as one poll of that pair. During a scan it queues none; the poll after the scan reads the pair. The regular poll stays on its schedule.
- Results reach the entities through the hub's existing update listeners.

---

## Writing

Decided in [How do time-program writes from HA work safely?](https://github.com/distante/esphome-components/issues/117). Every kind passed its write probe in [Experiments and write probes for times, Modus and Aktiv 3–5](https://github.com/distante/esphome-components/issues/115).

Writes are allowed at any time, whatever the pair's mode.

```mermaid
flowchart LR
  cmd[HA command] --> pub[publish new value at once]
  cmd --> set[queue SET<br/>one per ID, latest wins]
  set --> ends{SET ends<br/>ACK / NAK / timeout}
  ends --> get[queue one GET of that ID]
  get --> show[publish what it returns]
```

| Rule | Detail |
|---|---|
| No SET retry | Nothing is written twice. A failed SET is reported once; the read-back GET then publishes the truth and fires no second event. A SET whose ACK arrives corrupted is no failure: its read-back decides (`not_kept` if it didn't land). |
| Scan mode | Starting the sniffer's scan clears the queue; starting or stopping it drops the task in flight. After a start or a stop, the next task waits until the dropped one's reply or the watchdog ends it, so a late reply ends no other task. Each time-program SET dropped ends as `timeout`, with no read-back; a mask GET dropped fails as below. A SET that ends during a scan without being dropped still gets its read-back GET, but the scan takes the answer: nothing is compared, so `timeout`. |
| One queued SET per ID | A newer write to an ID with a SET still queued replaces that task's value in place. A SET already in flight isn't touched; the newer write queues behind it. Each SET carries a ticket, a new one on a replace: only the ID's latest SET gets the read-back and counts for a bulk call. An older SET still in flight that fails fires `write_failed`, nothing more. |
| Time | Written as `HH:MM:00`. Seconds from HA are dropped, never rounded. A call with only the hour or only the minute keeps the other one as shown; while the entity shows no time, such a call writes nothing. |
| Level | The select's index, 0–9, as a decimal string. |
| Enabled mask | Per pair, the hub keeps the requested bit changes (bits to set, bits to clear). When the write is due: GET the mask fresh, apply only those bits, SET. Only that GET's own answer is the fresh mask, not a poll's answer that arrives meanwhile. Bits of switch times outside `switch_times` stay as they are; a mask the [meaning rule](#known-property-catalogue) marks unexpected is never written over (Mask GET fails, below). Changes merge; per bit, the later request wins. |
| Mask GET fails | The hub retries a GET only after a dropped reply (`get_retry.h`), not after a timeout or NAK. When the write's own fresh GET fails, can't be queued, or answers a mask the [meaning rule](#known-property-catalogue) marks unexpected: write nothing, fire `mask_unreadable`, log a warning, republish the switches from the last good mask (with none read yet, clear their states). A poll's GET of the mask that fails meanwhile doesn't count. |
| Read-back | It decides `not_kept` or `timeout` as the [event types](../components/sec_touch/readme.md#write-failures) say; after a failed SET it fires nothing more. Live-state entities recompute from the read-back. |

The `write_failed` event types and when each fires: [readme](../components/sec_touch/readme.md#write-failures). An ESPHome event carries only its type; the log names the field, and in HA the entity that jumped back shows it.

HA's toast can't show these: entity commands from HA get no result back from ESPHome.

---

## Live state

Decided in [Should sec_touch compute which switch time is in effect, and how is it shown?](https://github.com/distante/esphome-components/issues/120). The panel has no property that says which switch time is in effect ([Find the ID that says which switch time is in effect](https://github.com/distante/esphome-components/issues/116)), so sec_touch computes it.

**Model** (a pure header, [Implementation notes](#implementation-notes)):

- **In effect:** as defined in the [glossary](../GLOSSARY.md#language) (Switch time in effect). "At or before" includes the panel time itself.
- **Next change:** the first enabled switch time strictly after the panel time, wrapping to the next day.
- **Assumption:** the panel never shows the level it runs, so this model can't be checked on the device. The readme says so.
- **Clock:** the panel clock (ID 2), which is what fires the switch times. Advanced with `millis()` between reads and re-anchored on each good read. Exception: a read that moves it back by less than 2 s across an enabled switch time it just passed arrived late. It is ignored, so the change doesn't flip back and forward again. Drift needs no handling.
- **Running:** the program runs only when the pair's level ID reads `AUTOMATIC_TIME_LEVEL` (10).

**Entities** (each optional, under the pair's `time_programs` entry):

| Entity | Type | States |
|---|---|---|
| Switch time in effect | text_sensor | `switch time N` (N 1–5), or a state word from the cases table |
| Running level | text_sensor | a level name ([meaning rule](#known-property-catalogue)), or a state word from the cases table |
| Next level | text_sensor | a level name ([meaning rule](#known-property-catalogue)), or a state word from the cases table |
| Next change | timestamp text_sensor | time source now + (next switch time − panel now), rounded to the minute, as ISO 8601 UTC; no state (unknown) when there is none. While the time source isn't synced, it waits. |

The state words live in the live-state model's header ([Implementation notes](#implementation-notes)), the one definition code and tests use ([Reuse existing definitions](../.claude/skills/coding-standards/SKILL.md#reuse-existing-definitions)). `not running` is used, not `off`, because `off` is level 0's name.

| Case | Switch time in effect | Running level | Next change / Next level |
|---|---|---|---|
| Not running (see **Running** above) | `not running` | `not running` | no state / `not running` |
| Automatik Zeit, no switch time enabled | `none` | `none` | no state / `none` |
| Two enabled switch times tied at the time in effect | `conflict` | `conflict` | as normal |
| The next change is a tie | as normal | as normal | valid / `conflict` |
| A tie at another time of day | no effect | no effect | no effect |
| Exactly one enabled switch time | that switch time | its level | itself 24 h later / its level |
| A needed input (see **Inputs** below) never read well: at boot, or once it becomes needed (Automatik Zeit starts before a good clock read; the mask enables a switch time whose time or level never read well) | no state (unknown): nothing published at boot; a shown value is cleared | same | same / same |
| An input read fails or is unexpected | from the last good value of that input (for the clock: the old anchor), warning logged | same | same |
| … and that input is needed and never read well yet | as a needed input never read well | same | same |

**Inputs:** the pair's enabled mask, its 5 times and 5 levels, its level ID, and the panel clock. The state needs only the inputs it uses; an input it doesn't need never holds it back:

| Pair's level ID | Needed inputs |
|---|---|
| never read well | the level ID: nothing published until it is |
| not `AUTOMATIC_TIME_LEVEL` | the level ID alone (`not running`) |
| `AUTOMATIC_TIME_LEVEL` | the level ID, the panel clock, the enabled mask, and the time and level of each enabled switch time. A disabled switch time's time and level are never needed. |

- **Recompute:** on every input read, plus one timeout set for the next change: a deadline the live state's `loop()` checks, so the scheduler allocates nothing. An entity publishes only when its value changes.
- A GET answer for an input ID while a SET of that ID is queued is skipped, as the fan and the field entities skip it.

### Fan

Decided in [sec_touch: in Automatik Zeit the HA fan follows the pair's running level](https://github.com/distante/esphome-components/issues/124).

What a following fan shows while its pair's level ID reads `AUTOMATIC_TIME_LEVEL`. The display logic is a pure header ([Implementation notes](#implementation-notes)).

| Running level (live model) | On/off | Speed | Preset |
|---|---|---|---|
| `OFF_LEVEL` | off | unchanged | Automatic Time |
| `MIN_NORMAL_LEVEL`..`MAX_NORMAL_LEVEL` | on | that level | Automatic Time |
| `BURST_LEVEL`, `AUTOMATIC_HUMIDITY_LEVEL`, `AUTOMATIC_CO2_LEVEL` | as not following | as not following | Automatic Time |
| `none`, `conflict`, no state (a needed input never read well) | as not following | as not following | Automatic Time |

"As not following" is the fan's display without this rule: on, in split mode a normal slider (kept, else `MIN_NORMAL_LEVEL`), in eleven-speed mode speed `AUTOMATIC_TIME_LEVEL`. Outside Automatik Zeit nothing changes.

| Decision | Rule |
|---|---|
| Default | Every sec_touch `fan:` entry follows unless it sets `follow_time_program: false`, with or without a `time_programs:` entry or a `time:` source. |
| Opt-out | `follow_time_program`: optional boolean on the fan entry, default `DEFAULT_FOLLOW_TIME_PROGRAM`. `false` gives the display without this rule. |
| One live state | The fan and the pair's live-state entities share one live state per pair, so they never disagree. It is built when the fan follows or any live-state entity exists, and registers its listeners and polls once ([Memory](#memory)). |
| Polling | As [Reading](#reading) says for a live state: the whole block on the time-program poll, always, and ID 2 on the global-settings poll. |
| HA commands | On, off and speed set the level ID as not following, which switches the pair to Normal and ends Automatik Zeit. A preset change works as not following, except one to Automatic Time (next row). A call that re-picks the current preset writes it again, as picking it would: in eleven-speed mode Normal restarts at `MIN_NORMAL_LEVEL`. |
| Picking Automatic Time | The fan shows at once the level its pair's program runs now, as if the pair were already in Automatik Zeit, by this table's rows. While an input that level needs (the mask, an enabled switch time's time or level, the panel clock) was never read well, it keeps what it showed until the SET's read-back. Nothing it publishes before the read-back undoes this, so it never shows on and then off. |
| Bare on | An "on" without a speed from any off fan, following or not, whose speed is not a normal level (any special level, or `NOT_CONNECTED_LEVEL`) starts at `MIN_NORMAL_LEVEL`, in split mode and in eleven-speed mode. |
| Timing | The fan republishes when the live state recomputes (an input read, the next change), and only on a change. |
| Mode change | The live state hears a level answer before the fan does. On every `not running` state the fan skips republishing and waits for its own level read, so leaving Automatik Zeit never flashes its display. |
| Boot | The fan's level is read before the clock and the block. A following fan whose pair reads `AUTOMATIC_TIME_LEVEL` publishes nothing until its live state has a state, so a reboot never shows it on for those seconds. The wait ends without a state once a GET of each input (the block, ID 2 and the level ID) has ended, answered or not: the fan then shows as not following, as the table's no-state row says. Only the first publish since boot waits: a state lost later shows as not following. |
| Mode entities | The pair's mode text sensor (`mode_text`) and mode select (`mode_select`) name the preset while the program stops the fan: `Automatic Time`, not `Off`. `Off` is for a pair whose level is `OFF_LEVEL`. |

A fan-only install goes from no block poll to the cost measured in the readme ([Fan in Automatik Zeit](../components/sec_touch/readme.md#fan-in-automatik-zeit)).

---

## Bulk-set action

Decided in [What does the bulk-set action for a pair's time program look like?](https://github.com/distante/esphome-components/issues/119).

`sec_touch.set_time_program` is an ESPHome automation action with `on_success:` and `on_error:`. It sets a pair's whole program. To call it from HA, the user wraps it in their own `api: actions:` with `api.respond`; the readme will have the block to copy ([Docs and release](#docs-and-release)). It also works on the device (template button, `on_time`).

| Argument | Type | Rule |
|---|---|---|
| `fan_number` | templatable int | Listed in `time_programs:`. A constant is checked at config time; a lambda at run time (`invalid_argument`). |
| `times` | templatable list of 5 strings | `HH:MM`, or `HH:MM:SS` with the seconds dropped |
| `levels` | templatable list of 5 ints | 0–9 |
| `enabled` | templatable list of 5 bools | |

Position *i* is switch time *i*. HA's `string[]`, `int[]` and `bool[]` pass straight through.

| Rule | Detail |
|---|---|
| Scope | Always all 5 switch times. The `switch_times` filter is ignored; it only hides entities. |
| Validation | Every argument is checked before any write. One bad value → `invalid_argument`, nothing written. |
| Order | The 5 times and 5 levels, then one mask SET built from a fresh mask GET. Only the 5 switch-time bits are replaced. |
| Writes | 11 writes: all 5 times, 5 levels and the mask, even when the cache shows the same value (it can be 5 min old). Same per-field path as [Writing](#writing). |
| Failure | Writing continues after a failed field. `on_success` fires only when every read-back matches; otherwise `on_error` gets `error`, and the pair's `write_failed` fires per failed field, except a field an entity write replaced (*One failure per field* below). |
| Overlap | A second call for the same pair while one runs → `busy`, nothing written. An entity write that replaces a bulk value shows up as `not_kept` in the bulk report. An entity SET still in flight when the call starts is not the call's: its failure isn't in the report. |
| Deadline | None. HA waits 30 s for a response by default (aioesphomeapi); past it the writes still finish and the entities show the truth. The readme notes it. |
| In an automation | Fire and forget: the action queues the writes and the next action runs at once. `on_success` / `on_error` fire later, with the call's arguments. A call that writes nothing (bad argument, `busy`) fires `on_error` at once. |
| One failure per field | The report names each failed field once, with its first failure, in write order. A read-back GET that fails, can't be queued, or whose answer a scan took leaves the field unconfirmed: `timeout`, as the event names it. A field an entity write replaced is `not_kept`; the event waits for that newer SET's read-back. |
| Scan mode | The scan's dropped tasks end each pending field as in [Writing](#writing); the call ends with `on_error` naming them and frees the pair. |
| Config time | Only the list shapes are checked (`times` strings, `levels` integers, `enabled` booleans). Counts and ranges are checked at run time for constants and lambdas alike. |

| Case | `error` |
|---|---|
| Bad argument | `invalid_argument: switch time 4 level 12 not in 0–9` |
| Bad time | `invalid_argument: switch time 2 time '25:00' not HH:MM or HH:MM:SS` |
| Wrong count | `invalid_argument: times has 4 values, not 5` |
| Pair not listed (lambda) | `invalid_argument: fan_number 7 not in time_programs` |
| Write failures | `2 of 11 writes failed: switch time 3 level refused; enabled mask mask_unreadable` |
| Overlap | `busy` |

The [readme copy block and HA call](https://github.com/distante/esphome-components/issues/119#issuecomment-7168530664) are in the deciding ticket; the readme takes them over.

---

## Memory

| Where | Storage | Why |
|---|---|---|
| GET and SET tasks | the hub's existing heap queue (`std::deque<std::unique_ptr<BaseTask>>`) | It's the hub's task design. A static queue would be a hub refactor outside this spec. |
| Latest wins per ID | none new | It overwrites the queued `SetDataTask`'s fixed `value` buffer in place. |
| Requested mask bits | static, 6 pairs × (set, clear) `uint8_t` | |
| Panel clock anchor, live-state inputs and deadline | static: members of the live-state object, which codegen places statically | |
| Bulk `error` text | `std::string`, built only when a bulk call fails | ESPHome's `api.respond` takes a `std::string` anyway ([Memory rule](../.claude/skills/coding-standards/SKILL.md#memory)). |
| Listener registrations | the hub's listener maps (`std::multimap` entries holding `std::function`s) and its task-end listener list (one entry per pair with a time program, one per sec_touch fan, which hears its level writes end, and one per live state, which counts its inputs' first reads) | One entry per registered ID: per pair 11 for the time program's block (every listed pair, for the bulk read-backs) and 12 for the live state (its block and level ID), plus ID 2 once per pair with a live state. One live state per pair, whether a following fan, live-state entities or both need it. Every entry, a fan's task-end listener too, is allocated while the entities are built, never freed. |
| The live state's state listener | one `std::function` member per live state, set by its following fan | It captures only the fan's `this`, which fits `std::function`'s own storage: no heap. |
| Bulk action list arguments | `std::vector`, ESPHome's action argument type; the action keeps a copy of each running call's arguments (one static slot per pair) until it fires `on_success` / `on_error`. A constant list is kept once, from setup. A lambda gets the call's arguments by reference; its result lives only while the call is checked. | HA's `string[]`, `int[]` and `bool[]` arrive as vectors. |
| Bulk write state | static, per pair: how each of the 11 writes ended; what each sent is in the ID's `PropertyWrite`, which compares for both | |
| Per-pair poll ID lists | static, 6 pairs × 11 IDs | |
| Task tickets and the dropped mark | a `uint32_t` ticket and a `bool` in each queued task (the heap queue above), no new allocation; the latest SET's ticket static in each ID's `PropertyWrite` | |
| Entities | static: ESPHome codegen builds each with placement new into a `static` buffer (`esphome/esphome/cpp_generator.py`, `Pvariable`) | Worst case 6 pairs × (15 + 4 + 2) = 126. Estimated 30–60 B each ([research](https://github.com/distante/esphome-components/blob/research/time-program-entities/.specs/research/time-program-entities.md#cost-of-90-extra-entities)), measured in the device check. No cap until then. |

---

## Implementation notes

Pure headers ([Tests](../.claude/skills/coding-standards/SKILL.md#tests)) hold the logic; the entities and the hub only call them:

| Seam | Holds |
|---|---|
| Time-program IDs | pair + switch time → ID lookups over the three arrays |
| Field codec | parse and format the time, the level and the enabled mask ([meaning rules](#known-property-catalogue)) |
| Mask merge | pending set / clear bits, applying them to a fresh mask |
| Live-state model | inputs → switch time in effect, running level, next change, next level, state words |
| Fan display | the pair's level and running level → what a fan shows ([Fan](#fan)) |
| Bulk validation | the argument checks and the `error` text |

The hub's queue paths (latest wins, read-back GET, mask GET-then-SET, `busy`) get host component tests.

---

## Docs and release

Ships in **v2.0.0** with the sniffer goals and experiments. The work for this section is in [Docs, v2.0.0 changelog and device checks](https://github.com/distante/esphome-components/issues/80).

**Changelog (v2.0.0), time programs:**
- **Time programs in HA**, opt-in per pair under `sec_touch: time_programs:`: time, level and enabled per switch time, read and write.
- **Live state:** switch time in effect, running level, next level and next change, computed from the program and the panel clock.
- **Breaking, fan:** in Automatik Zeit a fan follows its pair's running level: off at level 0, on at that speed at 1–6. Fans in Automatik Zeit can now show off, so HA automations on fan state may fire. Every following fan polls its pair's time-program block and the panel clock. `follow_time_program: false` on the fan keeps the old display.
- **Breaking, fan:** an "on" without a speed from any off fan whose speed is not a normal level (a special level, or not connected) starts at level 1; before, it re-sent that level: after Burst or Sleep it resumed that mode, after Automatik Zeit it could stay off. Set a preset to resume one.
- **`sec_touch.set_time_program`** sets a pair's whole program; the readme shows how to call it from HA.
- **Sniffer:** IDs 101–166 are known properties: discover skips them, check shows them on each fan card.

**Readme:**
- The `time_programs:` YAML and every key.
- That live state is computed, and its model is an assumption.
- That the fan follows the running level ([Fan](#fan)), the opt-out, and the polling cost for a fan-only install.
- The bulk-action copy block, the HA call, and HA's 30 s response timeout.
- The measured RAM cost.
- ID 2 is also polled with a live state (a following fan or any live-state entity), ID 1 only with `clock_drift` and always right before ID 2 (readme "Panel Clock" and the `GLOBAL_SETTING_IDS` note).
- The known-property list under "Sniffer page" and the "Known Ids" section gain the three time-program arrays.
- "Not in `protocol_ids.h` yet: #85 decides" under Time programs: point at this spec's [catalogue](#known-property-catalogue).

**Device check** (maintainer's controller): one heap check with 6 pairs × all switch times + every live-state entity + a following fan per pair the controller has (each pair's block and ID 2 polled) + the sniffer, plus one write per field kind and one bulk call, each checked on the panel. The heap after setup stays flat while the fans follow: the live state's state listener allocates nothing ([Memory](#memory)).

---

## Out of scope

- Naming and saving profiles ("summer" / "winter"): HA or a future custom-cards repo keeps them ([What do a fan pair's time-program entities look like in YAML and HA?](https://github.com/distante/esphome-components/issues/113)).
- Known-property names and suspected meanings in the sniffer: [Sniffer: known properties carry a name and purpose](https://github.com/distante/esphome-components/issues/85) and [Sniffer: suspected meanings for unknown IDs, shown as hints](https://github.com/distante/esphome-components/issues/86).
- An HA schedule helper as the interface.
- JSON attributes over the native API.

---

## Acceptance criteria

1. IDs 101–166 are defined as in [Known-property catalogue](#known-property-catalogue).
2. Check queries and shows IDs 101–166; discover and write probes skip them. Each fan card shows the time-program table with meanings; level 10, mask `20` and time `24:00:00` show as `unexpected value x`.
3. A pair not in `time_programs:` gets no entities, and its block is polled only with a live state (a following fan or a live-state entity). A listed pair gets 3 entities per listed switch time, named by the rules in [Configuration](#configuration), [Sub-device](#sub-device) and [Entities](#entities). A config the [Configuration](#configuration) table calls an error fails validation: a duplicate `fan_number`, a switch time outside 1–5 or listed twice, `next_change` without a time source, a `time_programs_update_interval` that isn't a positive time period. A config with the example package validates and compiles.
4. A pair's `device_id` lands on every entity of that pair before entity validation, so a name repeated on two pairs' devices is valid and repeated on one device is an error. A `device_id` on an optional entity entry wins for that entity; the 15 field entities always follow the pair. The 15 field entities always get the pair's `web_server:`, and an optional entity entry's own `web_server:` replaces the pair's block for that entity. Every entity has the `entity_category` of [Entities](#entities).
5. Time-program IDs are polled as in [Reading](#reading), and never on the fan or global-settings poll. A `refresh` press queues one poll of its pair and leaves the schedule as it was.
6. An HA write follows [Writing](#writing): published at once, one queued SET per ID (a newer value replaces the queued one), after the SET ends one GET whose value is published. No SET is retried.
7. A switch write GETs the mask, changes only the requested bits and SETs it. A failed or unexpected fresh mask GET writes nothing. `write_failed` fires each type of the [event table](../components/sec_touch/readme.md#write-failures) in its case.
8. Time writes send `HH:MM:00`. A level the [meaning rule](#known-property-catalogue) marks unexpected, read from the panel, leaves the select as it was, and nothing is written.
9. Live state follows the [model](#live-state) and every row of its cases table, and publishes only on change. Tests cover: exactly one enabled switch time, a failed or unexpected input before and after a good read, each needed input of the [Inputs](#live-state) table never read well (no state, at boot or after a value was shown) and an unneeded one (published), a switch time exactly at the panel time (in effect) and the next change strictly after it. `not running` appears whenever the program isn't [running](#live-state).
10. `sec_touch.set_time_program` follows [Bulk-set action](#bulk-set-action): validates everything first, writes times, levels, then the mask, reports `invalid_argument`, `busy` or the failed-field list in `error`, and fires `on_success` only when every read-back matches.
11. No heap use beyond the [Memory](#memory) table.
12. The device check, with a following fan per pair the controller has and their polling, is recorded with the heap numbers, and the readme states them. The heap shows no growth from the live state's state listener.
