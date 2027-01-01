---
name: review
description: "Use before or while reviewing a diff in this repo, and when briefing a reviewer subagent."
---

How to run a review, and the checks a reviewer runs on a diff. Each check enforces a rule from [coding-standards](../coding-standards/SKILL.md) or [sec-touch](../sec-touch/SKILL.md) and links to it; the rule lives there.

## Running a review

1. Start every reviewer and subagent prompt with this line, plus the issue and spec: `Read .claude/skills/coding-standards/SKILL.md first; it is, or links to, every standard of this repo.`
2. Give the reviewer the whole diff and every acceptance criterion. Known gaps go in as facts ("criterion 6 is deferred to #34"), and the reviewer decides whether to flag them.
3. Run every check below and report each hit with `file:line` and what it breaks. Have each reviewer brief say to run them too.
4. Fix every hard violation a reviewer reports, or tell the user why not. Only findings the reviewer itself called judgement calls may be skipped.

Done when every reported finding is fixed, or named to the user with a reason.

## No duplicated code, rules or IDs in component and test code

Enforces [Reuse existing definitions](../coding-standards/SKILL.md#reuse-existing-definitions) in `components/` and `tests/`.

1. Run [Checklist: before coding](../coding-standards/SKILL.md#checklist-before-coding) step 3 over every literal, list, bound and helper the diff adds under `components/` and `tests/`, and over every key of a structure the diff emits (a manifest, JSON, generated code) against the existing `CONF_*` names. Examples: a hard-coded `0-255` while `MAX_PROPERTY_ID` exists; a manifest key `SWITCH_TIMES = "switch_times"` while sec_touch has `CONF_SWITCH_TIMES`.
2. Also look for a second statement of a rule or composition, and for two hand-rolled implementations of one thing, test helpers included. Examples: a `static_assert` summing the known-ID arrays that `is_known_property()` already names; two bounded digit parsers; the same frame builder in two test files.
3. Apply the tests clause of [Reuse existing definitions](../coding-standards/SKILL.md#reuse-existing-definitions) to every expected value the diff adds in tests, the test's own constants included. Example: an expected `"id":77` in a test that feeds in `PROBE_ID`, defined as 77.

Done when each hit is reported with its `file:line` and the existing definition it duplicates.

## Removed state has no reader left

Enforces [Tests](../coding-standards/SKILL.md#tests): a removal is a change, so it lands with a test or with proof that nothing reads what it removed.

1. For every assignment, reset or field the diff removes because "no test can see it" or "it is redundant", grep every reader of that state, not only the main computation. Include paths that copy the state and override part of it before reading. Example: a start's `scan_completed_ = false` reset looked redundant because `done` is `!active && completed`, but the stop reply forces `active = false` on a copy and then read the stale `completed` as `done: true`.
2. For each reader the removal changes, ask for a test that reads the state through that path.

Done when every removed piece of state has its readers listed, and each reader the removal changes has a test.

## A wider schema reaches every raw reader

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a value the schema accepts works everywhere the config is read.

1. For each config key whose schema the diff lets accept more spellings (a quoted number, a float, a hex string), grep every reader of the unvalidated config (`CORE.raw_config`, a `full_config` read before that schema ran) for the key.
2. Check that each reader compares the value as the schema reads it. Example: `fan_number` moved from `one_of(1, …)` to `int_range`, so a quoted `"1"` passed the fan, but `_fan_entries` compared the raw `"1"` with `1` and live state reported the pair's fan entry missing.

Done when each widened key has its raw readers listed, and each reader that compares the raw spelling is reported with its `file:line`.

## Every task end reaches its listeners

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a task that ends any way but the usual one still leaves no state behind.

1. List every path in the diff that ends, drops, clears or replaces a queued or in-flight task: answer, NAK, timeout, retry give-up, scan entry and exit, queue clear. Check that each one tells the task-end listeners. Example: `exit_scan_mode` reset the in-flight task without notifying, so a bulk call stayed `busy` and a pending mask read blocked every later switch write until reboot.
2. For each pending flag or busy state the diff adds, name the task end that clears it on every path in step 1. A state with no clearing end on some path is a finding.
3. For each path that skips a step the usual end performs (a read-back, a compare), check that the outcome reports that the step was skipped, not success.

Done when each end path has its listener call, and each pending state has a clearing end on every path.

## Every wait for data has an end

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a state that waits for an input still moves on when the input never comes.

1. List every wait the diff adds: a publish, a write or a step held back until some input has a value.
2. For each input it waits on, name what ends the wait on every way that input's read can fail: no answer, NAK, timeout, retry give-up, a value the parser rejects. A failure path with no end is a finding. Example: a following fan published nothing at boot until its live state had a state, and a block ID that never read well kept it unpublished until reboot.

Done when each wait lists its inputs, and each input names the end on every failure path.

## Every codegen path builds next to every platform

Enforces the Config compile layer of [Tests](../coding-standards/SKILL.md#tests): a codegen path has a fixture that builds it.

1. For each `to_code` path the diff adds or changes, find a compiled valid fixture that enables it together with every platform of the same component. Example: time-program codegen called `select.new_select`, but once a YAML also had `select: - platform: sec_touch`, Python bound the package's `select` to `sec_touch/select/` and the build crashed; the time-program fixtures had no sec_touch platforms and `sec_touch_all_platforms` had no time programs.
2. Check that no module name a component's `__init__.py` imports matches one of its own sub-folders or `.py` files.

Done when each codegen path names its fixture, and each import that shares a name with a sub-module is reported with its `file:line`.

## A per-entry validation reports its own entry

Enforces the YAML config layer of [Tests](../coding-standards/SKILL.md#tests): the error lands on the entry that is wrong, and a fixture pins where.

1. For each validation the diff adds that ESPHome runs once per entry but that reads every entry (a `FINAL_VALIDATE_SCHEMA` over `fv.full_config`, a read of `CORE.raw_config`), check that it raises only for the entry it is validating. Example: the duplicate `fan_number` check scanned the whole `fan:` list, so the error showed under the non-duplicate fan 2 entry.
2. Check that its invalid fixture puts a valid entry first and has an `# expect-error:` line with `<fixture>.yaml:<line>]`, the source line ESPHome prints for an offending entry.

Done when each such validation is reported with its `file:line` and whether it raises for other entries, and its fixture pins the location.

## A required entry can do its job

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a config the validation accepts works.

1. For each key or sub-entity the diff makes required, list the states in which it is present but can't serve its purpose (internal, disabled, unreachable through the server it must go through).
2. Check that validation refuses each such state, and that an invalid fixture pins each one. Example: sec_touch_web required `write_failed` on every shown fan, but an `internal: true` event passed and was dropped from the page manifest, so the page never heard that pair's failed writes.

Done when each required key lists its unusable states, and each state that validation accepts is reported with its `file:line`.

## A config read picks the entry the runtime keeps

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a config the validation accepts works, so validation and codegen judge the entry the device uses.

1. For each codegen or validation read the diff adds or changes over entries that may repeat (several platform entries with one `fan_number`), find what the runtime keeps of them. A hub `register_*` that stores by ID overwrites, so the last entry wins.
2. Check that the read takes that same entry, or that validation refuses the repeat. Example: sec_touch_web's `_pair_text_sensor` read a pair's first sec_touch `text_sensor` entry while `register_text_sensor` kept the last, so a served first entry passed the `mode_text` check while the device published to an internal second one.

Done when each read over repeatable entries names the entry the runtime keeps, and each read that takes another one, with the repeat accepted, is reported with its `file:line`.

## A result that goes back to unknown clears what it showed

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a state that turns unknown leaves no stale value on display.

1. List every function the diff lets return "nothing" (nullopt, no state, an empty result) after it returned a value, such as a model that loses a needed input.
2. For each, follow its caller and check that the entities or state built from the earlier value are cleared, and that any timer armed from it is disarmed. Example: after live state began needing only some inputs, enabling a switch time whose time never read well made `compute()` return nullopt, and `recompute_()` returned early, leaving `not running` shown.

Done when each listed function has its caller traced, and each stale display is reported with its `file:line`.

## Every publish of a derived display uses its source

Enforces [Error handling](../coding-standards/SKILL.md#c-style): an entity shows the value the code computed, never a value it replaces a moment later.

1. For each entity the diff makes show a value derived from another source (a fan shown from its pair's running level), list every path that publishes it: the source's listener, its own reads, HA commands, boot.
2. For each path that publishes before the source has answered, check that it publishes what the source will say, or keeps what it showed. Example: a following fan's running level came from the SET's read-back, but picking Automatic Time from HA published the command's "on" at once, and the read-back turned it off a second later.

Done when each derived entity has its publish paths listed, and each path that shows a value the source later replaces is reported with its `file:line`.

## A derived display follows each of its inputs

Enforces [Error handling](../coding-standards/SKILL.md#c-style): an entity shows the value the code computes from its inputs now, never one an input has since replaced.

1. For each display the diff derives from more than its entity's own published state (an entity that updates only on another entity's publish, such as the mode text and mode select on the fan's state callback), list every input the derived value reads.
2. For each input, check that a change of that input alone, with the others unchanged, reaches the display. Example: the mode text read the pair's level, but only the fan's publish refreshed it, so a pair going from Not Connected to off kept showing "Not Connected": the fan's on, speed and preset didn't change, so it never published (#162).

Done when each derived display has its inputs listed, and each input whose change alone doesn't reach it is reported with its `file:line`.

## A published number fits its type

Enforces [Error handling](../coding-standards/SKILL.md#c-style): an entity shows the value the code computed.

1. For each value the diff publishes through a `float` (a `sensor` state) or converts to a narrower type, take the largest value its range allows and check that the type holds it to the precision the entity promises. Example: `next_change` published a Unix timestamp (about 1.8e9) as a sensor `float`, which holds steps of 128 s there, so 14:00:00 showed as 14:00:48 (#148).

Done when each such value names its range and the type's step at that range, and each loss is reported with its `file:line`.

## A device value is parsed from its raw text

Enforces [Error handling](../coding-standards/SKILL.md#c-style) and [Reuse existing definitions](../coding-standards/SKILL.md#reuse-existing-definitions): an entity publishes only a value the protocol defines, read by the one strict parser for it.

1. For each listener the diff adds or changes that publishes a property's value, check that it reads the raw string with the strict parsers of `known_property_meaning.h` and `time_program_codec.h` and their name tables. A decision on an `atoi` of the raw value or a hand-written range is a finding. Example: the summer switch took an `atoi` of 0 as on, so `"0B00"` and `"abc"` showed on, and the fan's range check took `"3x"` as level 3 (#162).
2. For each such listener, check that a test feeds it a value its parser rejects.

Done when each publishing listener names its parser, and each `atoi` decision, hand-written range or untested rejection is reported with its `file:line`.

## No restated rules in skills and docs for agents

Enforces [coding-standards](../coding-standards/SKILL.md)' single source (every rule lives there once) and [Reuse existing definitions](../coding-standards/SKILL.md#reuse-existing-definitions).

1. When the diff touches `.claude/skills/`, `CLAUDE.md` or `.specs/`, grep [coding-standards](../coding-standards/SKILL.md) and [sec-touch](../sec-touch/SKILL.md) for each added instruction.
2. An instruction that is already a rule there becomes a link to it, never a second wording. Example: a review check that repeated coding-standards' "grep for the concept by names, synonyms and value" step.
3. Apply [Reuse existing definitions](../coding-standards/SKILL.md#reuse-existing-definitions) to each code value written out. Example: a range written out in sec-touch's fan_number bullet while it lives in `FAN_PAIR_COUNT`.

Done when each added instruction has a grep behind it, each restatement is reported with its `file:line` and the rule it restates, and each written-out code value is reported with its `file:line` and the definition to name.

## A page reads every value an entity can carry

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a page shows a real value only for a real value.

1. For each entity a page in `components/*/web/` reads from web_server's `/events` or REST, list every value that entity can send: the state before its first publish (a text sensor sends `""`), and every value its publisher can set, fallback words included.
2. Check that the page handles each one, and that a test feeds it each value that isn't a real reading. Example: the control page took a mode text of `""` (never published) and of `Unknown` (a fan without a preset) as a connected pair, and enabled its controls.
3. For each entity whose sent value the page compares with a protocol word or number, check that the component serving the page refuses `filters:` on it, and that an invalid fixture pins the refusal. Example: `switch_time_in_effect` accepted a `substitute` filter, so its text no longer started with the switch-time word and the control page marked no row as running or next.

Done when each read entity lists its values, each value the page mistakes for a real reading is reported with its `file:line`, and each compared entity that accepts `filters:` is reported with the validation's `file:line`.

## Every page control works in a real browser

Enforces [Error handling](../coding-standards/SKILL.md#c-style) for the page glue, which the Page JS layer of [Tests](../coding-standards/SKILL.md#tests) leaves untested.

1. For each handler the diff adds or changes in a page's glue (`onclick = …`, `onblur = …`), check what it returns: a property handler that returns `false` cancels the event's default action. Example: the control page's `sheet.onclick = (event) => event.target === sheet && sheet.close()` returned `false` for every tap inside the sheet, so Done didn't close it and the Time program `<summary>` didn't unfold.
2. Bundle the changed page, serve it against a mock of the `/events` and REST it uses, and in headless Chromium use every control it shows, native ones included (`<summary>`, form buttons, time inputs, selects), alone and right after another control had the focus. Check that each does its job.
3. For each control that sends a write, make the mock fail the write while the control still has the focus, and check that the control shows the device's value again. Example: after a level pick the select kept the focus, and the page skipped redrawing it, so it showed the rejected level under a "Not saved" toast until the user tapped elsewhere.
4. Repeat step 3 with the window blurred (the user switches apps) while the control is being edited: the control loses the focus but stays the page's active element. Example: a time input sent its edit on that blur, stayed the active element, and kept the rejected time after the failure.
5. With the sheet and the page scrolled away from their top, let the mock send a state message, and check that neither scroll position moves. Example: `render()` restored the focus with `.focus()`, which scrolled the focused level button into view, so the tall sheet jumped to the top on every update.

Done when each changed handler names its return value, and each control that doesn't do its job, or scroll that moves, is reported with its `file:line`.

## A page deadline holds after the phone sleeps

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a page reports a failure only when the answer really didn't come.

1. List every deadline the diff adds or changes in a page that ends a write's outcome: a watch that fails or rolls back, a watch that already landed but still listens for a revert, a write window that drops a shown value.
2. For each, picture the phone sleeping past the deadline: on wake, the overdue timer can run before `/events` reconnects and delivers the answer. Check that the deadline waits until `/events` is live again, and that a test pins it. Example: Sync takes a minute or two; a user who locked the phone got "the panel clock did not change" for a Sync that worked.
3. Live means a message arrived after the deadline (web_server sends a `ping` every few seconds), not only an open connection: after a sleep the browser can keep a half-open stream that raises no error and delivers nothing. Check that a test pins a stream that is open but silent.

Done when each deadline is listed, and each one that can end before `/events` is live again is reported with its `file:line`.

## Stored state reads well in a later version

Enforces [Stored state](../coding-standards/SKILL.md#stored-state).

1. List everything the diff writes to browser storage or flash.
2. For each, picture a later version that adds a value (a new type, status, option) and a user whose storage the current version wrote. The new value must take its default. Example: chips stored as the ticked list leave a later-added chip unticked.

Done when each stored item is listed with what a later-added value gets.

## Page JS and HTML are formatted by hand

Enforces the Page JS and HTML bullet of [Tooling](../coding-standards/SKILL.md#tooling): no formatter checks these lines.

1. Read every added or changed line in `components/*/web/` against its neighbours: spacing after commas, wrapping, indentation. Example: `download(CSV_FILE_NAME,exportCsv(` missing the space after the comma.

Done when each hit is reported with its `file:line`.

## Every comment is an allowed kind

Enforces [Code comments](../coding-standards/SKILL.md#code-comments).

1. Read every comment the diff adds or changes in `components/` and `tests/` against the rule. Example: #149 tagged seven tests `// #139 item N:` and explained the late clock read on its constant, two methods and a test.

Done when each hit is reported with its `file:line`, the bullet it breaks, and its trimmed text or "delete".

## An ordering claim holds on every start path

Enforces [Error handling](../coding-standards/SKILL.md#c-style) and the "What the code can't say" bullet of [Code comments](../coding-standards/SKILL.md#code-comments): code that relies on an order, and a comment that states one, hold for every config.

1. For each claim the diff relies on or states about which of two parties sets up, registers or runs first (setup priorities, handler registration order, listener order), list every path on which each party starts: `setup()`, `loop()`, a later `start()`, per config (with or without networks, a fallback, a missing component).
2. Check the claim on each path. Example: a comment said the captive portal adds its HTTP handler after web_server's, true for a fallback AP started from `loop()`, but an AP-only boot starts the portal during Wi-Fi setup, before both.

Done when each ordering claim lists its start paths, and each path where it fails is reported with its `file:line`.

## A grown set leaves no stale list behind

Enforces [Reuse existing definitions](../coding-standards/SKILL.md#reuse-existing-definitions) and the "Once" bullet of [Code comments](../coding-standards/SKILL.md#code-comments).

1. For each value the diff adds to an enum, or case it adds to a rule (a check that earns a retry, an ID a filter skips), grep `components/` and `tests/` for comments that list or describe that set's members.
2. A comment that lists the members restates their definitions: cut it to name the set, so the next addition can't make it stale. Example: adding `DATA_STX_LOST` left `should_retry_get`'s doc describing every dropped reply as "a data frame".

Done when each grown set has its grep, and each listing comment is reported with its `file:line` and its trimmed text.

## A new case of a rule has its siblings' edge-case tests

Enforces [Tests](../coding-standards/SKILL.md#tests): every change lands with tests, and a new case is a change on every path its siblings take.

1. For each case the diff adds to an existing rule (a drop reason, a check that earns a retry, a task end), grep `tests/` for the tests of the cases already there and list the edge cases they pin, assertion by assertion: a new test with a sibling's name can still skip one of its assertions. Example: #184's fan SET-timeout test checked the event but not the read-back GET that `AnUnansweredSetIsATimeout` pins.
2. For each edge case a sibling pins and the new case has no test for, report it. Example: `DATA_STX_LOST` joined the CRC-mismatch drop, but had no test for a late reply after a scan-mode drop, which `MalformedReplyAfterScanStoppedIsNotRetried` pins for CRC.

Done when each new case lists its siblings' edge-case tests, and each one missing for the new case is reported with the sibling test it mirrors.

## Every call moved to a new path has a test that tells the paths apart

Enforces TDD with teeth in [Tests](../coding-standards/SKILL.md#tests): a moved call site is a change, so a test goes red when that one call goes back.

1. List every call site the diff moves from one API to another (a fire-and-forget SET to a ticketed SET with read-back, a direct publish to a queued one).
2. For each, find a test that goes red when that one call site alone goes back to the old API. A test that checks only output both paths produce (the same SET frame) is no such test. Example: #184 moved the fan's off path to the ticketed write, but the only off test checked the SET frame, which `add_set_task` sends too.

Done when each moved call site names its test, and each one without such a test is reported with its `file:line`.

## Every branch of a derived default has a test

Enforces [Tests](../coding-standards/SKILL.md#tests): each branch of a computed default is a case, and lands with its own test.

1. For each config default the diff computes from other keys rather than writing out (a `max`, a cap, a fallback for `never`), list its branches.
2. For each branch, find a test or fixture whose config lands on it and pins the value it derives. Example: `link_problem_after` defaults to `LINK_PROBLEM_AFTER_FLOOR`, `LINK_PROBLEM_AFTER_POLLS` × `update_interval` or `LINK_PROBLEM_AFTER_CAP`, and the floor for `never`, but only the cap branch was pinned (#170).

Done when each derived default lists its branches, and each branch without a test pinning its value is reported with its `file:line`.

## Every added log line is true for its case

Enforces [Error handling](../coding-standards/SKILL.md#c-style): a log line reports what happened.

1. For each log line the diff adds or changes, picture the case that prints it and read the line as printed. Every field must hold that case's value; a field a shared formatter fills with nothing (`len=0`, an empty dump) says something else happened. Example: the lost-STX warning printed `len=0 hex: ` through `describe_dropped_message` for a reply whose bytes were logged one by one as noise.

Done when each added log line is written out as it prints, and each misleading field is reported with its `file:line`.

## Docs and PR text are short and visual

Enforces [Docs and PR text](../coding-standards/SKILL.md#docs-and-pr-text) on the lines the diff adds or changes in every `.md`, plus the PR body and issue comments. Its bullets are the criteria.

1. Read each file against every bullet of the rule. Examples of hits: a "How it was confirmed" paragraph per field, where a table with one row per part and a ✅ / ⚠️ column holds the same facts; columns of offsets aligned with spaces in a text block, where a table or Mermaid diagram renders.
2. For a rewrite, set the old text beside the new and check that every fact of the old text survives.

Done when each hit is reported with its `file:line`, the bullet it breaks and its fix (for structure: the table or Mermaid diagram that replaces it).

## Stated facts match their source

Enforces the "Facts match their source" bullet of [Docs and PR text](../coding-standards/SKILL.md#docs-and-pr-text) on every `.md`, PR body and issue comment the diff adds or changes.

1. Recount every count, total and size the text states (writes per call, entities per pair, IDs per block) from the parts it lists elsewhere. Example: a spec's "2 of 16 writes failed" while its own write order sends 5 times, 5 levels and one mask: 11 SETs.
2. Look up every config key the text calls optional, recommended or required in its schema: the component's `__init__.py`, or the vendored ESPHome under `esphome/`. Example: "ideally with `relation: child`" while ESPHome 2026.11.0 has `relation` as `cv.Required`.
3. Open every source the text cites for a fact (an issue, a comment, a capture, a log) and find the fact in it. Example: a spec cited #164 for "176 IDs, 598 B" and a 6.5 KB static figure, while no #164 comment held either number.

Done when each stated number has its recount, each key its schema line and each cited fact its place in the source, and each mismatch is reported with its `file:line` and the source it contradicts.

## A spec's criteria hold after a behaviour change

Enforces the "Facts match their source" bullet of [Docs and PR text](../coding-standards/SKILL.md#docs-and-pr-text) for the specs in `.specs/`: the code is the source of what a spec's criteria and rules state.

1. For each behaviour the diff changes or adds in a component that a spec in `.specs/` describes, read that spec's acceptance criteria and rules, untouched sections included, and check that each still holds. Example: the sniffer's packed raw values could leave a value unstored, while AC 1 still said "every data message is recorded" and AC 6 said every change enters the history.
2. Check that each new behaviour (a config key, a flag, a page mark, a log) has a criterion. A new config error counts too: it needs its own row in the spec's configuration table, so the criterion covering "a config the table calls an error" covers its invalid fixture. Example: #184 made `write_failed` under `time_programs:` an error, and the table had no row for it.

Done when each changed behaviour lists the criteria it touches, and each criterion that no longer holds, or new behaviour without one, is reported with its `file:line`.

## Every doc names an ID's current readers

Enforces the "Facts match their source" bullet of [Docs and PR text](../coding-standards/SKILL.md#docs-and-pr-text) for docs the diff leaves untouched.

1. List every property ID whose pollers, readers or writers the diff changes (a feature starts or stops polling it, a listener moves, a write path is added).
2. For each, grep every `.md` in the repo (readmes, `RAW_VALUES.md`, `.specs/`, skills) for the ID and its name, and read each mention's claim about who polls, reads or writes it. Example: live state stopped polling the panel date, yet `RAW_VALUES.md` and the readme's "Date and Clock" line still named only `clock_drift` as reading IDs 1 and 2.

Done when each listed ID has its grep, and each mention naming old readers or writers is reported with its `file:line`.
