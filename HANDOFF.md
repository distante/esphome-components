After reading this file, delete it and `.temp/handoff/`, and commit that deletion before any other change, so the handoff never reaches a diff.

# Handoff: wayfinder map #176, ticket #189

## Where

- Worktree `/Users/saninn/dev/saninn/esphome-components/.claude/worktrees/176-control-page`, branch `worktree-176-control-page` (the map's one long-lived branch; not pushed since #188's work).
- Venv: `. ../../../.venv/bin/activate` from the worktree.

## Goal

`/wayfinder https://github.com/distante/esphome-components/issues/176`: work the map's next frontier ticket, [Build: time program and Panel card on the control page](https://github.com/distante/esphome-components/issues/189) (claimed: assigned to the user). The map's Notes say execution is in the map; build tickets follow `coding-standards` (TDD, pre-commit, at most 3 review rounds with Sonnet + Opus, a fresh fixer subagent per round).

## Done

| Commit | What |
|---|---|
| 4123ce8 | Build: time program in the pair sheet, summer ventilation row, panel clock in the header, Panel card, link banner |
| c0d80f3 | Review round 1 fixes; page_bundle.py strips comments (control page ≈ −29 %, sniffer −40 %) |
| 962d231 | Review skill check "Every page control works in a real browser" (user approved) |
| de78e6d | Review round 2 fixes; 66/66 Chromium control checks; all suites green |

User decisions this ticket (put them in the resolution comment):

| Topic | Decision |
|---|---|
| Time program | Editable (toggle, time written on blur when edited, level picker) via stock REST; failures from the pair's `write_failed` |
| Panel clock | Phone clock + `clock_drift`, drift beside it |
| Summer / Sync | Summer: no spinner, toast on revert only. Sync: spinner until drift within tolerance, else toast |
| Refresh, program text update buttons | Left out |
| Several writes in flight per pair | Kept; a toast names the newest write |
| Bundler comment stripping | In this ticket |
| Summer confirmation at device level | New issue [#190](https://github.com/distante/esphome-components/issues/190) |

Also: `sec_touch_web` now refuses `filters:` on a served `clock_drift` / `link_problem`.

## Next

1. Review round 3 (the last): two reviewers, Sonnet and Opus, on `git diff ba4f4cf..de78e6d`, briefed as `.claude/skills/review/SKILL.md` "Running a review" says. Round 3 was started and stopped unfinished when the user left; rerun it. The brief lists the criteria and known limits below. Mock device for the browser check: `.temp/handoff/mock/` (`server.mjs`, `drive.mjs`, `tick.mjs`, `bundle.py`; Chromium via `PLAYWRIGHT_BROWSERS_PATH=<worktree>/tests/ha_cards/.browsers`, playwright-core from `tests/ha_cards/node_modules`).
2. Fix round 3's findings with a fresh fixer subagent, one commit `refactor(sec_touch_web): review round 3, …`. If a finding was missed by earlier rounds, ask the user whether to add a review check (CLAUDE.md).
3. Resolve the ticket: resolution comment on #189 (tables: what was built, decisions, known limits, tests), close it, append a line to map #176's "Decisions so far".
4. Update map #176 fog: **Device check** gets the Android blur-only time write, Sync on the real panel, summer revert; **Docs** gets the new refusals (`clock_drift`/`link_problem` filters), the panel clock assumption, #190, the known limits. Graduate fog into tickets if now specifiable (likely next: Device check, Docs).

## Known limits (for the ticket and the final PR)

- Summer ventilation: unread vs off can't be told apart; another client's change within the watch window toasts falsely (#190 is the fix).
- `mask_unreadable` with no good mask leaves the unwritten value shown (device `clear_state` drops only `has_state`).
- Time-program entities publish optimistically: spinner one round trip; SET + read-back both timing out toast without rollback.
- A row whose level read but time/mask read failed shows 00:00 / Off as real (web_server's time and switch JSON carry no `has_state`).
- `switch_times` listing a subset: bar and "next" use listed rows only. A row whose level select isn't served stays blank.
- Now mark and Sync outcome need `clock_drift`. Sync tolerance (8 s) doesn't cover SETs queued ahead. Phone clock and time zone assumed equal to the device's.
- Two overlapping writes to a pair: the toast can name the wrong one.
- Link banner has no "for N s" (#179 asked for it).
- Bundler keeps CSS/HTML indentation (≈50 B).

## Parked

- Pushing the branch and the final PR: only at the end of the map (one PR for the whole page), and only when the user says so.

## Open

- Round 3 not done, so de78e6d is unreviewed.
- Nothing tested on the real device yet (map fog "Device check").

## Running

Nothing. Round 3 reviewers were stopped; no mock servers are running.

## Pointers

- Map: https://github.com/distante/esphome-components/issues/176 · ticket: https://github.com/distante/esphome-components/issues/189
- Design: #179 resolution (layout B), #188 resolution (pair list, known limits)
- Code: `components/sec_touch_web/web/` (`program_view.mjs`, `panel_view.mjs`, `writes.mjs`, `control_page.html`), `components/sec_touch/page_bundle.py`, `components/sec_touch/time_program_live_words.h`, `components/sec_touch/time_units.h`
