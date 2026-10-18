# Menus, Campaign and Endless Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a main menu, a pause menu, Options, a 12-island campaign with
endless continuation, and saved settings and bests.

**Architecture:**

- A headless `settings` module, built from X-macro tables, handles
  `Settings`, `Bests` and the `key=value` format.
- A platform `storage` module saves and loads it: a file natively,
  `localStorage` on the web.
- `run` gains a mode and the campaign end.
- The app gets a screen state (menu or play) and a paused flag.
- `hud.cpp` gains the menu, pause, options and campaign-complete windows.

**Spec:** `docs/superpowers/specs/2026-10-18-menus-campaign-design.md`

## Global Constraints

- Settings and bests are X-macro tables. `RUN_CAMPAIGN_ISLANDS` lives in the
  tuning header.
- Esc never quits; only closing the window does.
- The build stays warning-free on native and web, and all tests go in
  `treb_tests`.

### Task 1: Settings, bests and run modes (headless)

**Steps:**

- [ ] Add `settings.{h,c}` with tests: defaults, round-trip, garbage,
  clamping, bests flags.
- [ ] Run changes:
  - `RunMode`;
  - a mode parameter on `run_start`;
  - `run_campaign_won`;
  - `run_keep_going`.
- [ ] Update the run tests and callers.

### Task 2: Storage, input and app screen flow

**Steps:**

- [ ] Add `storage.{h,c}`: native through SDL, web through `EM_JS`.
- [ ] Add an `escape_pressed` input edge.
- [ ] App changes:
  - screen state and paused flag;
  - an orbiting camera on the menu;
  - load settings at start and save on change;
  - apply the settings to the camera, fullscreen and the shot graph;
  - campaign-won handling;
  - recording bests on defeat and abandon in endless mode, and on campaign
    clear.

### Task 3: HUD windows

**Steps:**

- [ ] Add the main menu, pause menu, Options, campaign complete, run-over
  "New best!" lines and the bests footer.
- [ ] Apply the UI scale to `layout_scale`.
- [ ] Update the README controls.
- [ ] Check every screen with a screenshot.
