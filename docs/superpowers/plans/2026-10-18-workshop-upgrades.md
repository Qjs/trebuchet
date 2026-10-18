# Workshop and Upgrades Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn islands into a roguelite run. Clearing an island pays Scrap and
score. Scrap buys physical trebuchet upgrades in a workshop between islands.

**Architecture:**

- All tuning lives in X-macro tables in `src/world/run_tuning.h`.
- A headless `run` module (rules, rewards, `run_spec`) sits beside `match` in
  `treb_core`.
- `TrebuchetSpec` grows fields for what the upgrades change, so
  `trebuchet_build` produces the upgraded Box3D rig.
- Scatter gains hidden caches.
- The app adds a workshop screen mode, island statistics and the rescue
  action.
- The HUD draws the workshop, the reward breakdown and the run summary.

**Tech Stack:** C17 with Box3D, Unity tests, C++17 Dear ImGui for the HUD, and
CMake.

**Spec:** `docs/superpowers/specs/2026-10-18-workshop-upgrades-design.md`

## Global Constraints

- Every price, number and bonus comes from `src/world/run_tuning.h`. Nothing
  else hard-codes them.
- `trebuchet_default_spec()` reproduces today's rig exactly, and all existing
  tests keep passing unchanged.
- The build stays warning-free (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`).
- New tests go in the single `treb_tests` executable. Each needs a declaration
  and a `RUN_TEST` line in `tests/test_main.c`.
- The scatter stone and tree layouts for a given seed must not change.

---

### Task 1: Spec fields for upgradable parts

**Files:** `src/world/trebuchet.{h,c}`, `tests/test_trebuchet.c`, `tests/test_main.c`

**Produces:**

- New `TrebuchetSpec` fields:
  - `float counterweight_half` (0.5);
  - `float drive_torque` (30000);
  - `float max_wheel_speed` (8.0);
  - `float wheel_x` (1.8);
  - `float wheel_friction` (1.2);
  - `float max_steer` (30° in radians);
  - `float extra_chassis_mass` (0).
- `trebuchet_build`, `trebuchet_apply_input` and `arm_mass_props` read these
  fields instead of the constants `CW_HALF`, `DRIVE_TORQUE`, `MAX_WHEEL_SPEED`,
  `WHEEL_X`, `WHEEL_FRICTION` and `MAX_STEER`, which are removed.
- When `extra_chassis_mass > 0`, the build adds a rack box on the rear deck: a
  chassis part with half extents (1.2, 0.15, 0.5), centered at (0, 0.45, -1.7),
  with density = mass / volume.

**Steps:**

- [ ] Write the failing tests:
  - `test_trebuchet_spec_wheel_track`: with `wheel_x = 2.3`, the wheel 0 body
    sits at chassis-local x ≈ 2.3.
  - `test_trebuchet_spec_counterweight_mass`: with `counterweight_half = 0.7`,
    the arm mass ≈ the default arm mass + 100·(1.4³ − 1.0³).
  - `test_trebuchet_spec_extra_chassis_mass`: with 300 extra, the chassis mass
    is the default + 300 (±1).
  - `test_trebuchet_spec_gearing_faster`: with `max_wheel_speed × 1.3` and
    `drive_torque × 0.75`, the rig covers more distance in 6 s on flat ground
    than the default.
- [ ] Run them and confirm they fail to compile because the fields are missing.
- [ ] Add the fields and defaults, replace the constants, and add the rack
  part.
- [ ] Run all tests and confirm they pass, the existing ones unchanged.
- [ ] Commit: "feat: trebuchet spec fields for upgradable parts".

### Task 2: Rescue (`trebuchet_reset_pose`, `match_rescue`)

**Files:** `src/world/trebuchet.{h,c}`, `src/world/match.{h,c}`, tests

**Produces:**

- `void trebuchet_reset_pose(Trebuchet *t, b3Vec3 pos, float yaw)`:
  - At build, it stores the wheels' and the arm's transforms relative to the
    chassis (`rel_wheel[4]`, `rel_arm`).
  - Reset places the chassis at (pos, yaw) and puts each stored body back at
    chassis × rel.
  - It zeroes linear and angular velocity on all of them.
  - It sets `arm_state = ARM_COCKED`, `leg_deploy = 0` and re-poses the legs.
  - A loaded stone is not touched; the app unloads it first.
- `void match_rescue(Match *m)`: DRIVING or AIMING becomes DRIVING; any other
  state is left alone.

**Steps:**

- [ ] Write the failing tests:
  - `test_trebuchet_reset_pose_restores_rig`: settle the rig, then teleport the
    chassis to (30, 5, 0) tilted 60° about z and step 0.5 s. Reset to the
    spawn and step 1 s idle. The chassis should be within 0.3 m horizontally
    of the spawn, with up.y > 0.99 and `arm_state == ARM_COCKED`.
  - `test_match_rescue_returns_to_driving`: AIMING → DRIVING; FLIGHT and WON
    are unchanged.
- [ ] Implement, run the tests, and commit: "feat: rescue resets the rig to
  spawn".

### Task 3: Tuning tables and the run module

**Files:**

- Create `src/world/run_tuning.h`, `src/world/run.{h,c}` and
  `tests/test_run.c`.
- Modify `CMakeLists.txt` (add `src/world/run.c` to `treb_core`),
  `tests/CMakeLists.txt` (add `test_run.c`), `tests/test_main.c` and
  `tests/test_trebuchet.c`.

**Produces:** the API from the spec's Run section, exactly as written:

- `Run`, `IslandStats`, `RewardLine`, `UpgradeInfo`, `RewardInfo`;
- the `UPGRADES[]` and `REWARDS[]` tables;
- `run_start`, `run_mass_used`, `run_can_buy`, `run_buy`, `run_refund`,
  `run_begin_visit`, `run_next_island`, `run_spec` and `run_award`;
- `run_buy_block(const Run*, UpgradeId)`, which returns why a purchase is
  blocked: `RUN_BUY_OK`, `RUN_BUY_OWNED`, `RUN_BUY_SCRAP` or `RUN_BUY_MASS`.

The tuning header is the X-macro block from the spec, verbatim.

**Steps:**

- [ ] Write the failing tests in `test_run.c`:
  - `test_run_start_resets`;
  - `test_run_buy_rules` (succeeds, then Owned, then not enough Scrap);
  - `test_run_buy_respects_mass_capacity` (Counterweight + Rack fits at 8;
    adding Arm is blocked by mass);
  - `test_run_refund_only_this_visit`;
  - `test_run_award_minimal_win` (one CLEARED line: +50 Scrap, +1000 score);
  - `test_run_award_all_bonuses` (first shot, a 160 m range, 100 s, 2 stones,
    3 caches: the per-unit sums and the fast score `10 × 80`);
  - `test_run_spec_identity_and_each_upgrade`.
- [ ] In `test_trebuchet.c`, add `test_trebuchet_preview_with_all_upgrades`:
  release speed within 10% at power 1.0, at 45°, for 157 kg and 400 kg, with
  `run_spec(default, all bits)`.
- [ ] Implement, run, and commit: "feat: run module with X-macro tuning".

### Task 4: Hidden caches in scatter

**Files:** `src/world/scatter.{h,c}`, `tests/test_scatter.c`, `tests/test_main.c`

**Produces:**

- `ScatterCache { b3Vec3 pos; }`;
- `SCATTER_MAX_CACHES` (8) in `Scatter`, with `caches[]` and `cache_count`;
- `scatter_nearest_cache` and `scatter_remove_cache`.

Placement follows the spec. It runs last, from a separate RNG
(`seed ^ SCATTER_CACHE_SALT`), with up to `RUN_CACHE_COUNT` caches.

**Steps:**

- [ ] Write the failing tests:
  - `test_scatter_caches_respect_rules`: deterministic, count ≥ 1 on seed 1,
    reachable, route clearance ≥ 30, spacing honored.
  - `test_scatter_caches_leave_stones_unchanged`: the stone positions match a
    copy generated with the cache step skipped. Compare with a known stone
    count and the first stone's position recorded from the current main.
- [ ] Implement, run, and commit: "feat: hidden scrap caches".

### Task 5: App integration

**Files:** `src/app.c`, `src/platform/input.{h,c}` (Enter), `src/ui/hud.h`
(model fields and actions)

**Steps:**

- [ ] **App state.** Add to `App`:
  - `Run run`;
  - `IslandStats stats`;
  - `bool island_paid`;
  - `RewardLine rewards[REWARD_COUNT]` and `int reward_count`;
  - `bool workshop`;
  - `int nearest_cache`.
- [ ] **Start and new islands.**
  - `run_start` happens in `app_create`.
  - `app_new_match` builds with `run_spec(&a->debug.spec, a->run.owned)`.
  - It resets the stats, `island_paid` and the rewards.
- [ ] **Pickup.**
  - E picks whichever of the nearest stone and nearest cache is closer.
  - Opening a cache increments `stats.caches_found` and removes it.
- [ ] **Stats.**
  - Releases increment `stats.shots_fired`.
  - `stats.seconds += dt` while the state isn't WON or LOST.
  - `pending_launch.pos` is set from `trebuchet_predict_release_point`.
- [ ] **On the first frame of WON:**
  - fill `toppled_by_first = shots_fired == 1`;
  - fill `topple_shot_range` = the horizontal distance from `shot.launch.pos`
    to `castle_base` (0 if no shots);
  - fill `stones_in_cargo = cargo.count`;
  - call `run_award` and set `island_paid`.
- [ ] **R handling.**
  - **DRIVING / AIMING (rescue):** unload any loaded stone, call
    `trebuchet_reset_pose(placement)` and `match_rescue`, and reset charging.
  - **WON:** call `run_begin_visit` and set `workshop = true`.
  - **LOST:** call `run_start` and `app_new_match(seed + 1)`.
- [ ] **Workshop frame.** No world update. Render the world, then the HUD.
  Act on the returned `HudActions`: buy, refund, or sail (`run_next_island`,
  `workshop = false`, `app_new_match(seed + 1)`). Enter also sails.
- [ ] **Drawing.**
  - Each cache is drawn as a 0.3 m-half cube in a crate color.
  - The HUD model gets `run`, `workshop`, `rewards` and `reward_count`,
    `nearest_cache`, and `show_caches` (Lens owned) with
    `cache_reveal_radius`.
- [ ] Commit: "feat: run flow, rescue, caches and rewards in the app".

### Task 6: HUD (workshop, breakdown, run summary, status)

**Files:** `src/ui/hud.{h,cpp}`, `README.md`

**Steps:**

- [ ] **Status card.** The title becomes "ISLAND N". Add a "Scrap" line in
  monospace. The R hint reads "rescue".
- [ ] **Stone labels.** The nearest cache gets an "E: open cache" label.
- [ ] **Minimap.** With `show_caches`, caches within `cache_reveal_radius` of
  the rig are drawn as gold squares.
- [ ] **Victory panel.**
  - Add the reward lines: label, ×count when the count is above 1, `+N Scrap`
    and `+N`.
  - Add run totals.
  - The hint becomes `[R] to the workshop`.
- [ ] **Defeat panel.** "RUN OVER", islands cleared, final score, and
  `[R] start a new run`.
- [ ] **Workshop window.**
  - A centered ImGui window styled like the cards.
  - Header: island just cleared, Scrap, score, and a mass meter.
  - A grid of six upgrade cards. Each shows the name, the benefit (green), the
    drawback (red), "Mass N" and the cost.
  - Each card's button reads Buy, Remove (for this visit's purchases), or a
    disabled reason ("Owned", "Need N Scrap", "Too heavy").
  - A Sail button, also triggered by Enter.
  - The window sets `HudActions`.
- [ ] **README.** Update the controls (R and Enter) and add a short section on
  the workshop.
- [ ] Visually check the workshop, victory and defeat screens with
  TREB_CAPTURE and temporary state hacks, reverted afterwards.
- [ ] Commit: "feat: workshop and run HUD".
