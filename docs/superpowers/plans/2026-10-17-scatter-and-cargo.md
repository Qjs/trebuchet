# Scatter and Cargo Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the fixed ammo pool with collectible stones of varying mass,
solid trees and visual foliage scattered over each island. Stones go into a
limited cargo with E and are cycled with Q, and the aim preview accounts for
stone mass.

**Architecture:**
- New headless `treb_core` modules: `world/cargo` (the stones being carried)
  and `world/scatter` (deterministic per-seed placement of stones, trees and
  bushes, plus static trunk colliders).
- `world/trebuchet` loads stones of any mass and predicts the release speed
  with an energy model.
- `world/match` gains an island-exhausted lose rule.
- The app, renderer and HUD wire it together.

**Tech Stack:** C17, CMake ≥ 3.25, Box3D v0.1.0, SDL3, OpenGL 3.3 / GLES3,
Dear ImGui + ImPlot, Unity tests.

**Spec:** `docs/superpowers/specs/2026-10-17-scatter-and-cargo-design.md`

## Global Constraints

- **Language and warnings:** C17 for core code (`src/core`, `src/physics`,
  `src/world`). `treb_set_warnings` applies to every target. The build must be
  warning-free, natively and on web
  (`emcmake cmake -B build-web && cmake --build build-web`).
- **Headless core:** `treb_core` code never includes SDL, GL or ImGui.
- **Tests:**
  - Unity, all in the single `treb_tests` executable.
  - Each new test is declared above `/* @@DECLS@@ */` and run above
    `/* @@RUNS@@ */` in `tests/test_main.c`.
  - New test files are added to `tests/CMakeLists.txt`.
  - Run with `cmake --build build -j && ./build/tests/treb_tests`.
- **Style:** match the surrounding code:
  - `static const` tunables with units in comments;
  - `clampf` helpers local to each file;
  - no new dependencies.
- **Determinism:** scatter is deterministic for a given seed.
- **Spec defaults:**
  - `cargo_capacity` 3; `pickup_radius` 6.0 m; `stone_density` 2400.
  - `CARGO_MAX` 16.
  - Stone mass 60–400 kg; at least 6 stones per playable island.
  - `ARM_EFFICIENCY` 0.85.
  - Preview within 10% of the measured release speed.
- Each task leaves the game building and playable.

---

### Task 1: Cargo module

**Files:**
- Create: `src/world/cargo.h`, `src/world/cargo.c`, `tests/test_cargo.c`
- Modify: `CMakeLists.txt` (add `src/world/cargo.c` to `treb_core`),
  `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Produces:

```c
#define CARGO_MAX 16
typedef struct Cargo {
    float mass[CARGO_MAX]; /* kg, in pickup order */
    int count;
    int capacity; /* 1..CARGO_MAX */
    int selected; /* index of the stone to load; 0 when empty */
} Cargo;
void cargo_init(Cargo *c, int capacity);      /* empties; capacity clamped to [1, CARGO_MAX] */
bool cargo_add(Cargo *c, float mass);         /* false when full */
bool cargo_is_full(const Cargo *c);
float cargo_selected_mass(const Cargo *c);    /* 0 when empty */
void cargo_cycle(Cargo *c);                   /* selected = (selected + 1) % count; no-op when empty */
float cargo_take_selected(Cargo *c);          /* removes and returns the selected mass (0 when empty);
                                                 later stones shift down, selected clamps to count-1 (0 if empty) */
```

- [ ] **Step 1: Write the failing tests** in `tests/test_cargo.c`:

```c
#include "world/cargo.h"
#include "unity.h"

void test_cargo_respects_capacity(void) {
    Cargo c;
    cargo_init(&c, 2);
    TEST_ASSERT_TRUE(cargo_add(&c, 100.0f));
    TEST_ASSERT_TRUE(cargo_add(&c, 200.0f));
    TEST_ASSERT_TRUE(cargo_is_full(&c));
    TEST_ASSERT_FALSE(cargo_add(&c, 300.0f));
    TEST_ASSERT_EQUAL_INT(2, c.count);
}

void test_cargo_capacity_is_clamped(void) {
    Cargo c;
    cargo_init(&c, 0);
    TEST_ASSERT_EQUAL_INT(1, c.capacity);
    cargo_init(&c, CARGO_MAX + 5);
    TEST_ASSERT_EQUAL_INT(CARGO_MAX, c.capacity);
}

void test_cargo_cycle_wraps(void) {
    Cargo c;
    cargo_init(&c, 3);
    cargo_cycle(&c); /* empty: no-op */
    TEST_ASSERT_EQUAL_INT(0, c.selected);
    cargo_add(&c, 100.0f);
    cargo_add(&c, 200.0f);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, cargo_selected_mass(&c));
    cargo_cycle(&c);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, cargo_selected_mass(&c));
    cargo_cycle(&c);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, cargo_selected_mass(&c));
}

void test_cargo_take_selected_removes_and_clamps(void) {
    Cargo c;
    cargo_init(&c, 3);
    cargo_add(&c, 100.0f);
    cargo_add(&c, 200.0f);
    cargo_add(&c, 300.0f);
    cargo_cycle(&c);
    cargo_cycle(&c); /* selected = 2 (300) */
    TEST_ASSERT_EQUAL_FLOAT(300.0f, cargo_take_selected(&c));
    TEST_ASSERT_EQUAL_INT(2, c.count);
    TEST_ASSERT_EQUAL_INT(1, c.selected);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, cargo_selected_mass(&c));
    c.selected = 0;
    TEST_ASSERT_EQUAL_FLOAT(100.0f, cargo_take_selected(&c));
    TEST_ASSERT_EQUAL_FLOAT(200.0f, cargo_selected_mass(&c)); /* shifted down */
    cargo_take_selected(&c);
    TEST_ASSERT_EQUAL_INT(0, c.count);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, cargo_selected_mass(&c));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, cargo_take_selected(&c));
}
```

Register the four tests in `test_main.c` and add `test_cargo.c` to `tests/CMakeLists.txt`.

- [ ] **Step 2: Run and confirm the link fails** (undefined `cargo_*`).

- [ ] **Step 3: Implement** `src/world/cargo.c` with the behavior given in the
  interface comments. Add it to `treb_core` in `CMakeLists.txt`.

- [ ] **Step 4: Run all tests. They pass.**

- [ ] **Step 5: Commit** `feat: add cargo module for collected stones`.

---

### Task 2: Per-stone mass, mass-aware preview, cargo-driven loading

**Files:**
- Modify:
  - `src/world/trebuchet.h`, `src/world/trebuchet.c`, `tests/test_trebuchet.c`;
  - `tests/test_main.c`, `tests/test_integration.c` (only if it calls
    `trebuchet_load_stone`);
  - `src/app.c`, `src/ui/hud.cpp`, `src/platform/input.{h,c}`.

**Interfaces:**
- Consumes: the Task 1 `Cargo` API.
- Produces:
  - `TrebuchetSpec`:
    - removes `stone_radius` and `ammo`;
    - adds `int cargo_capacity` (default 3) and `float pickup_radius`
      (default 6.0f);
    - keeps `stone_density`.
  - `Trebuchet`:
    - removes `ammo`;
    - adds `float stone_mass` and `float stone_radius`, describing the stone
      currently on the arm or in flight.
  - `float trebuchet_stone_radius(const TrebuchetSpec *spec, float mass);`
    returns `cbrtf(3m / (4π·density))`.
  - `bool trebuchet_load_stone(Trebuchet *t, float mass);`
    - returns false if a stone is loaded or in flight, if the arm isn't cocked,
      or if `mass <= 0`;
    - otherwise welds a sphere of that mass to the arm tip.
  - `bool trebuchet_unload_stone(Trebuchet *t);`
    - only when a stone is loaded and the arm is cocked;
    - destroys the weld and the stone body, clears `stone_loaded`, and
      returns true.
  - `trebuchet_predict_release_velocity(t, power)`:
    - keeps its signature, but uses the energy model with `t->stone_mass`;
    - the direction is unchanged, so only the magnitude changes.
  - `InputState` gains `bool q_pressed` and `bool e_pressed` (edges, cleared
    each frame). E is unused until Task 5.

- [ ] **Step 1: Write the failing tests** in `tests/test_trebuchet.c`.

  Remove the two `ammo` tests, `test_trebuchet_load_consumes_ammo` and
  `test_trebuchet_cannot_load_without_ammo`, along with their registrations.
  Replace them with:

```c
void test_trebuchet_loads_stone_of_requested_mass(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_FALSE(trebuchet_load_stone(&t, 0.0f));
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 250.0f));
    TEST_ASSERT_FLOAT_WITHIN(2.5f, 250.0f, b3Body_GetMass(t.stone));
    TEST_ASSERT_EQUAL_FLOAT(250.0f, t.stone_mass);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, trebuchet_stone_radius(&t.spec, 250.0f), t.stone_radius);
    TEST_ASSERT_FALSE(trebuchet_load_stone(&t, 100.0f)); /* already loaded */
    physics_shutdown(&p);
}

void test_trebuchet_unload_removes_stone(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_FALSE(trebuchet_unload_stone(&t)); /* nothing loaded */
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 150.0f));
    TEST_ASSERT_TRUE(trebuchet_unload_stone(&t));
    TEST_ASSERT_FALSE(t.stone_loaded);
    TEST_ASSERT_TRUE(B3_IS_NULL(t.stone));
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 300.0f)); /* can load again */
    physics_shutdown(&p);
}

/* Measured release speed vs. the energy-model preview over the mass / release angle / power grid. */
void test_trebuchet_preview_tracks_stone_mass(void) {
    static const float MASSES[] = {60.0f, 150.0f, 250.0f, 400.0f};
    static const float RELEASE_DEG[] = {30.0f, 45.0f, 60.0f};
    static const float POWERS[] = {0.6f, 1.0f};
    for (int mi = 0; mi < 4; ++mi) {
        for (int ri = 0; ri < 3; ++ri) {
            for (int pi = 0; pi < 2; ++pi) {
                Physics p;
                Trebuchet t;
                treb_setup(&p, &t, 400.0f);
                t.release_angle = TREB_DEG(RELEASE_DEG[ri]);
                TrebuchetInput brace = {.brace = true};
                treb_sim(&p, &t, &brace, 1.0f);
                TEST_ASSERT_TRUE(trebuchet_load_stone(&t, MASSES[mi]));
                treb_sim(&p, &t, &brace, 0.5f);
                float predicted = b3Length(trebuchet_predict_release_velocity(&t, POWERS[pi]));
                TEST_ASSERT_TRUE(trebuchet_fire(&t, POWERS[pi]));
                float measured = -1.0f;
                for (int i = 0; i < 300 && measured < 0.0f; ++i) {
                    treb_step(&p, &t, &brace);
                    if (t.just_released) {
                        measured = b3Length(t.release_velocity);
                    }
                }
                TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, measured);
                TEST_ASSERT_FLOAT_WITHIN(0.10f * measured, measured, predicted);
                physics_shutdown(&p);
            }
        }
    }
}
```

  Update every existing `trebuchet_load_stone(&t)` call in the tests to
  `trebuchet_load_stone(&t, 157.0f)`. That is the old default stone:
  r = 0.25 m at 2400 kg/m³. Do this in `tests/test_integration.c` too, if it
  loads a stone.

  Any test that passed the stone radius or set `spec.ammo` should use
  `t.stone_radius` or drop that line.

- [ ] **Step 2: Run and confirm compile failures or test failures.**

- [ ] **Step 3: Implement in `trebuchet.c`.**
  - Default spec:
    `.cargo_capacity = 3, .pickup_radius = 6.0f, .stone_density = 2400.0f`
    (`stone_radius` and `ammo` removed).
  - `trebuchet_stone_radius` as specified.
  - `trebuchet_load_stone(t, mass)`:
    - same as today, but the sphere radius is
      `trebuchet_stone_radius(&t->spec, mass)`;
    - stores `t->stone_mass` and `t->stone_radius`;
    - no ammo bookkeeping.
  - `trebuchet_unload_stone`:
    - destroy the weld if valid, then destroy the stone body;
    - `t->stone = b3_nullBodyId`, `t->stone_loaded = false`.
  - The model below, with `predict_release_velocity` using
    `trebuchet_predict_release_speed`-style math on `t->stone_mass`.
    Keep the existing direction (`local = {0, cos a, sin a}` rotated by the
    chassis) and scale it by the model speed:

```c
static const float ARM_EFFICIENCY = 0.85f; /* share of motor work reaching arm + stone; fitted (preview test) */
static const float CW_HALF = 0.5f;         /* counterweight cube half extent, m (matches trebuchet_build) */

/* Arm mass properties from the two box parts built in trebuchet_build: beam centered at -0.25L,
 * counterweight cube at +0.25L. com_z is the center-of-mass offset toward the counterweight. */
static void arm_mass_props(float L, float *mass, float *com_z, float *pivot_inertia) {
    float w = 2.0f * ARM_HALF_WIDTH;
    float s = 2.0f * CW_HALF;
    float m_beam = ARM_DENSITY * w * w * L;
    float m_cw = ARM_DENSITY * s * s * s;
    float z_beam = -0.25f * L;
    float z_cw = 0.25f * L;
    *mass = m_beam + m_cw;
    *com_z = (m_beam * z_beam + m_cw * z_cw) / *mass;
    *pivot_inertia = m_beam * (L * L + w * w) / 12.0f + m_beam * z_beam * z_beam +
                     m_cw * (s * s + s * s) / 12.0f + m_cw * z_cw * z_cw;
}

/* Energy model: motor work (eta * T * dtheta) plus counterweight drop, minus lifting the stone,
 * becomes arm + stone kinetic energy; capped by the commanded arm speed. */
static float predict_release_speed(const Trebuchet *t, float mass, float power) {
    float r = throw_length(t);
    float cap = clampf(power, 0.2f, 1.0f) * t->spec.max_arm_speed;
    float arm_mass = 0.0f;
    float com = 0.0f;
    float inertia = 0.0f;
    arm_mass_props(t->spec.arm_length, &arm_mass, &com, &inertia);
    float g = -b3World_GetGravity(t->world).y;
    float lift = sinf(t->release_angle) - sinf(TREB_ARM_REST);
    float e = ARM_EFFICIENCY * t->spec.motor_torque * (t->release_angle - TREB_ARM_REST) +
              (arm_mass * com - mass * r) * g * lift;
    float w = e > 0.0f ? sqrtf(2.0f * e / (inertia + mass * r * r)) : 0.0f;
    return fminf(w, cap) * r;
}
```

  Replace the literal counterweight half extent in `trebuchet_build`
  (`(b3Vec3){0.5f, 0.5f, 0.5f}`) with `CW_HALF`, so the model and the geometry
  can't drift apart.

- [ ] **Step 4: Update the app and HUD for cargo-driven loading.** This keeps
  the game playable before scatter exists.
  - **Input:** `input.h/.c` add `q_pressed` and `e_pressed`
    (`SDL_SCANCODE_Q` / `SDL_SCANCODE_E`), edge-triggered like `r_pressed`.
  - **App state:** `app.c` gets a `Cargo cargo;` field.
  - **`app_new_match`:**
    - `cargo_init(&a->cargo, a->debug.spec.cargo_capacity)`;
    - then an **interim** pre-fill of three 157 kg stones, marked with the
      comment
      `/* Interim until island stones exist (scatter task): pre-filled cargo. */`.
  - **Replace** the `trebuchet_load_stone(&a->treb)` call at the end of
    `update_world` with this helper, called in the same place:

```c
/* While aiming, the arm carries the selected cargo stone; it stays in the cargo until released.
 * Back in DRIVING it is unloaded (it is still in the cargo). */
static void sync_loaded_stone(App *a) {
    Trebuchet *t = &a->treb;
    if (a->match.state == MATCH_DRIVING && t->stone_loaded) {
        trebuchet_unload_stone(t);
    } else if (a->match.state == MATCH_AIMING && !t->stone_loaded && !t->stone_in_flight &&
               a->cargo.count > 0) {
        trebuchet_load_stone(t, cargo_selected_mass(&a->cargo)); /* no-op until the arm is cocked */
    }
}
```

  - **Q to cycle:** in `update_world`, in the `next_aiming` branch, when
    `in->q_pressed && a->cargo.count > 1 && a->treb.stone_loaded && !a->charging`:
    `trebuchet_unload_stone`, then `cargo_cycle`. The next `sync_loaded_stone`
    loads the new selection.
  - **Release:** in the physics step loop, when `a->treb.just_released`, call
    `cargo_take_selected(&a->cargo)`.
  - **Match input:** `mi.ammo_left = a->cargo.count`.
  - **Arc preview:** `draw_arc` returns early unless `a->treb.stone_loaded`.
  - **Stone drawing:** `draw_world` draws the stone with `a->treb.stone_radius`.
  - **HUD model:** `hud_model` sets `.ammo = a->cargo.count`.
  - **Debug panel:** `hud.cpp` replaces the "Stone radius" and "Ammo" sliders
    with:
    - `ImGui::SliderInt("Cargo capacity", &d->spec.cargo_capacity, 1, CARGO_MAX);`
    - `ImGui::SliderFloat("Pickup radius", &d->spec.pickup_radius, 2.0f, 15.0f);`
    - `hud.h` must include `world/cargo.h` inside its `extern "C"` block for
      `CARGO_MAX`.

- [ ] **Step 5: Build and run all tests. Everything passes with no warnings.**
  The preview test may take a few seconds.

- [ ] **Step 6: Commit** `feat: per-stone mass, mass-aware release preview, cargo-driven loading`.

---

### Task 3: Island-exhausted lose rule

**Files:** Modify `src/world/match.h`, `src/world/match.c`, `tests/test_match.c`, `tests/test_main.c`

**Interfaces:**
- Produces: `MatchInput` gains `int stones_remaining; /* collectible stones left on the island */`.
  - `ammo_left` now means stones in the cargo, including any loaded one.

**New rule.** At the end of a flight (`MATCH_FLIGHT` and `!stone_active`):
- `ammo_left > 0`: AIMING, and the grace timer resets.
- `ammo_left == 0 && stones_remaining > 0`: DRIVING, and the grace timer
  resets.
- Otherwise: accumulate grace, then LOST with `LOSE_OUT_OF_AMMO`, as today.

- [ ] **Step 1: Write the failing test**

```c
void test_match_flight_end_goes_collecting_when_island_has_stones(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.ammo_left = 0;
    in.stones_remaining = 4;
    in.stone_active = false;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
}
```

  The existing `test_match_out_of_ammo_after_grace` must still pass. It leaves
  `stones_remaining` at 0 through `idle_input()`. Check that `idle_input()`
  zero-initializes the struct, and add `.stones_remaining = 0` explicitly if it
  doesn't.

- [ ] **Step 2: Run it and confirm it fails** (the state stays FLIGHT).
- [ ] **Step 3: Implement the rule in `match_update`.**
- [ ] **Step 4: Run all tests. They pass.**
- [ ] **Step 5: Commit** `feat: lose for ammo only when cargo and island are both empty`.

---

### Task 4: Scatter generation, tree colliders, stone queries

**Files:**
- Create: `src/world/scatter.h`, `src/world/scatter.c`, `tests/test_scatter.c`
- Modify: `CMakeLists.txt` (`treb_core`), `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Consumes:
  - `Island`, plus `island_grid_height`, `island_grid_pos` and
    `island_height_at`;
  - `Placement` (`castle_base`, `treb_pos`);
  - `Rng` (`rng_seed`, `rng_next_u32`), and `rng_next_float` if it exists;
    check `src/core/rng.h`;
  - `physics_*`, `Physics`.
- Produces:

```c
#define SCATTER_MAX_STONES 32
#define SCATTER_MAX_TREES 128
#define SCATTER_MAX_BUSHES 256
#define SCATTER_MIN_STONES 6

typedef struct ScatterStone { b3Vec3 pos; float mass; } ScatterStone;  /* pos: ground point under the stone */
typedef struct ScatterTree { b3Vec3 pos; float scale; } ScatterTree;  /* pos: ground point at the trunk base */
typedef struct ScatterBush { b3Vec3 pos; float radius; } ScatterBush;

typedef struct Scatter {
    ScatterStone stones[SCATTER_MAX_STONES];
    int stone_count;
    ScatterTree trees[SCATTER_MAX_TREES];
    int tree_count;
    ScatterBush bushes[SCATTER_MAX_BUSHES];
    int bush_count;
} Scatter;

/* Deterministic per seed. False if fewer than SCATTER_MIN_STONES stones fit (unplayable island). */
bool scatter_generate(const Island *is, const Placement *pl, uint32_t seed, Scatter *out);
/* One static body with a capsule per trunk (radius TREE_TRUNK_RADIUS * scale, height TREE_TRUNK_HEIGHT * scale). */
void scatter_create_tree_bodies(const Scatter *s, Physics *p);
/* Nearest stone with horizontal distance <= radius from center, or -1. */
int scatter_nearest_stone(const Scatter *s, b3Vec3 center, float radius);
/* Removes stones[i] (order not preserved: swap with last). */
void scatter_remove_stone(Scatter *s, int i);
```

Export `TREE_TRUNK_RADIUS` (0.35 m), `TREE_TRUNK_HEIGHT` (3.0 m) and
`TREE_CANOPY_RADIUS` (1.8 m) as `#define`s in `scatter.h`, so the mesh builder
in Task 6 uses the same numbers.

**Generation algorithm.** Constants come from the spec. Use one `Rng` seeded
with `seed ^ 0x5CA77E12ull`.

1. **Reachable mask.** Allocate a `uint8_t` mask over n×n grid points and run a
   BFS (an int queue of n·n) from the grid point nearest `pl->treb_pos`. Step
   to 4-neighbors where `h > sea_level + 1.0` and `slope <= 0.35`. Slope is
   the max absolute height difference to a 4-neighbor divided by `spacing`,
   the same as `slope_at` in `placement.c`; copy that helper locally. Free the
   mask and queue before returning.
2. **Stones.** Make up to 4000 attempts while `stone_count < 14`:
   - pick a random grid point, plus a random sub-cell jitter of ±0.5·spacing;
   - require that its grid point is reachable and its slope is at most 0.25;
   - horizontal distance ≥ 15 m from `treb_pos` and from `castle_base`;
   - ≥ 12 m from every placed stone.
   - `pos.y = island_height_at(x, z)`;
   - `mass = 60 + 340 * (u1 + u2) / 2`, where u1 and u2 are uniform in [0,1).
3. **Trees.** Up to 6000 attempts while `tree_count < 80`:
   - a random point with `1.5 <= h < 16` and slope at most 0.6;
   - ≥ 14 m from the castle, ≥ 10 m from the spawn, ≥ 4 m from every stone,
     and ≥ 5 m from every tree;
   - `scale` uniform in 0.8–1.3.
4. **Bushes.** Up to 6000 attempts while `bush_count < 200`:
   - `sea_level + 0.5 < h < 30`, slope at most 0.8;
   - ≥ 12 m from the castle, ≥ 2 m from every bush;
   - `radius` uniform in 0.4–0.9.
5. Return `stone_count >= SCATTER_MIN_STONES`.

Uniform floats come from `(rng_next_u32(&rng) >> 8) * (1.0f / 16777216.0f)`,
unless `rng.h` already provides an equivalent.

- [ ] **Step 1: Write the failing tests** in `tests/test_scatter.c`.

  They use a real island, built the same way `tests/test_placement.c` builds
  one; copy its setup for `island_generate` and `placement_choose`. Use seeds
  for which `placement_choose` succeeds; the placement tests already use some.

```c
#include "world/scatter.h"
#include "world/island.h"
#include "world/placement.h"
#include "unity.h"

#include <math.h>
#include <string.h>

static Scatter s1, s2; /* large; off the stack */

static float hdist(b3Vec3 a, b3Vec3 b) {
    return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

static bool make_island(uint32_t seed, Island *is, Placement *pl) {
    IslandParams ip = island_default_params(seed);
    if (!island_generate(is, &ip)) {
        return false;
    }
    if (!placement_choose(is, seed, pl)) {
        island_free(is);
        return false;
    }
    return true;
}

void test_scatter_is_deterministic(void) {
    Island is;
    Placement pl;
    TEST_ASSERT_TRUE(make_island(7u, &is, &pl));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s1));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s2));
    TEST_ASSERT_EQUAL_MEMORY(&s1, &s2, sizeof s1);
    island_free(&is);
}

void test_scatter_stones_respect_rules(void) {
    Island is;
    Placement pl;
    TEST_ASSERT_TRUE(make_island(7u, &is, &pl));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s1));
    TEST_ASSERT_GREATER_OR_EQUAL_INT(SCATTER_MIN_STONES, s1.stone_count);
    for (int i = 0; i < s1.stone_count; ++i) {
        const ScatterStone *st = &s1.stones[i];
        TEST_ASSERT_TRUE(st->mass >= 60.0f && st->mass <= 400.0f);
        TEST_ASSERT_GREATER_THAN_FLOAT(is.sea_level + 1.0f, st->pos.y);
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(15.0f, hdist(st->pos, pl.treb_pos));
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(15.0f, hdist(st->pos, pl.castle_base));
        for (int j = 0; j < i; ++j) {
            TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(12.0f, hdist(st->pos, s1.stones[j].pos));
        }
    }
    TEST_ASSERT_GREATER_THAN_INT(0, s1.tree_count);
    TEST_ASSERT_GREATER_THAN_INT(0, s1.bush_count);
    for (int i = 0; i < s1.tree_count; ++i) {
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(14.0f, hdist(s1.trees[i].pos, pl.castle_base));
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(10.0f, hdist(s1.trees[i].pos, pl.treb_pos));
    }
    island_free(&is);
}

void test_scatter_nearest_stone_and_remove(void) {
    memset(&s1, 0, sizeof s1);
    s1.stones[0] = (ScatterStone){{10.0f, 0.0f, 0.0f}, 100.0f};
    s1.stones[1] = (ScatterStone){{4.0f, 50.0f, 0.0f}, 200.0f}; /* height ignored: horizontal distance 4 */
    s1.stones[2] = (ScatterStone){{0.0f, 0.0f, 5.0f}, 300.0f};
    s1.stone_count = 3;
    b3Vec3 o = {0.0f, 0.0f, 0.0f};
    TEST_ASSERT_EQUAL_INT(1, scatter_nearest_stone(&s1, o, 6.0f));
    TEST_ASSERT_EQUAL_INT(-1, scatter_nearest_stone(&s1, o, 3.0f));
    scatter_remove_stone(&s1, 1);
    TEST_ASSERT_EQUAL_INT(2, s1.stone_count);
    TEST_ASSERT_EQUAL_INT(1, scatter_nearest_stone(&s1, o, 6.0f)); /* stone 2 swapped into slot 1 */
    TEST_ASSERT_EQUAL_FLOAT(300.0f, s1.stones[1].mass);
}
```

  Also add a physics test that a trunk stops the trebuchet. Put it in
  `tests/test_scatter.c`, including `world/trebuchet.h`:

```c
void test_scatter_tree_trunk_blocks_trebuchet(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    memset(&s1, 0, sizeof s1);
    s1.trees[0] = (ScatterTree){{0.0f, 0.0f, 12.0f}, 1.0f};
    s1.tree_count = 1;
    scatter_create_tree_bodies(&s1, &p);
    TrebuchetSpec spec = trebuchet_default_spec();
    Trebuchet t;
    trebuchet_build(&t, &p, &spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
    TrebuchetInput drive = {.throttle = 1.0f};
    for (int i = 0; i < 6 * 60; ++i) {
        trebuchet_apply_input(&t, &drive, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        trebuchet_update(&t, PHYSICS_DT);
    }
    /* Chassis half length 2.5 m: its center must stay short of the trunk. */
    TEST_ASSERT_LESS_THAN_FLOAT(12.0f - TREE_TRUNK_RADIUS, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}
```

  If the trebuchet in this test doesn't actually reach z ≈ 9 within 6 s, there
  is no contact, and the test proves nothing. Also assert that the chassis z
  is greater than 6.0, which shows it drove up to the tree. Adjust the
  distance if needed and note it in the report.

- [ ] **Step 2: Run and confirm the link fails.**
- [ ] **Step 3: Implement `scatter.c`** following the algorithm above, plus
  `scatter_create_tree_bodies`:
  - one static body at the origin;
  - for each tree, a `b3Capsule` from
    `pos + (0, TREE_TRUNK_RADIUS*scale, 0)` to
    `pos + (0, (TREE_TRUNK_HEIGHT - TREE_TRUNK_RADIUS)*scale, 0)` with radius
    `TREE_TRUNK_RADIUS*scale`;
  - created with `b3CreateCapsuleShape`, friction 0.8.
- [ ] **Step 4: Run all tests. They pass.**
- [ ] **Step 5: Commit** `feat: scatter stones, trees and bushes per island`.

---

### Task 5: App integration: island stones, pickup and the match rule

**Files:** Modify `src/app.c`

**Interfaces:**
- Consumes:
  - `Scatter` (`scatter_generate`, `scatter_create_tree_bodies`,
    `scatter_nearest_stone`, `scatter_remove_stone`) from Task 4;
  - the `Cargo` API from Task 1;
  - `MatchInput.stones_remaining` from Task 3;
  - `InputState.e_pressed` from Task 2.
- Produces:
  - `App` fields `Scatter scatter;` and `int nearest_stone;`. The latter is
    the index of the nearest stone in pickup range, or -1, recomputed every
    update. Tasks 6 and 7 read both.

- [ ] **Step 1: Generate scatter per island.** In `app_new_match`:
  - right after `placement_choose` succeeds, call
    `scatter_generate(&a->island, &a->placement, seed, &a->scatter)`;
  - on failure, `island_free` and `continue`, like a failed placement;
  - after `physics_create_terrain` succeeds, call
    `scatter_create_tree_bodies(&a->scatter, &a->physics)`;
  - **delete the interim pre-fill** from Task 2; the cargo starts empty.
- [ ] **Step 2: Pickup.** In `update_world`:
  - after the state-transition block, while `s` is DRIVING or AIMING, compute

```c
    b3Vec3 chassis = b3Body_GetPosition(a->treb.chassis);
    a->nearest_stone = steerable ? scatter_nearest_stone(&a->scatter, chassis, a->treb.spec.pickup_radius) : -1;
    if (in->e_pressed && a->nearest_stone >= 0 && cargo_add(&a->cargo, a->scatter.stones[a->nearest_stone].mass)) {
        scatter_remove_stone(&a->scatter, a->nearest_stone);
        a->nearest_stone = scatter_nearest_stone(&a->scatter, chassis, a->treb.spec.pickup_radius);
    }
```

  - set `nearest_stone = -1` in `app_new_match`.
- [ ] **Step 3: Match input.** `mi.stones_remaining = a->scatter.stone_count;`
- [ ] **Step 4: Build and run the tests.**
  - `TREB_CAPTURE=<scratch>/s.ppm ./build/trebuchet 7` must start and capture
    (exit 0).
  - Then run seeds 1–20 headless in a quick loop and confirm each one starts:
    `for s in $(seq 1 20); do TREB_CAPTURE=/tmp/x.ppm ./build/trebuchet $s >/dev/null || echo FAIL $s; done`.
    Use the scratchpad path instead of `/tmp` if you have one.
  - A seed that fails scatter falls through to the next seed. That's
    acceptable, but report how many seeds needed a retry.
- [ ] **Step 5: Commit** `feat: collect island stones into cargo with E`.

---

### Task 6: Render scatter, stones, highlights and the pickup ring

**Files:**
- Modify: `src/render/meshgen.h`, `src/render/meshgen.c`, `src/app.c`

**Interfaces:**
- Consumes: `Scatter`, `TREE_*` constants, `a->nearest_stone`, `a->treb.spec.pickup_radius`.
- Produces: `Vertex *meshgen_scatter(const Scatter *s, int *count);`, which returns the
  trees and bushes baked in world space (caller frees), or NULL with
  `*count = 0` on allocation failure.

- [ ] **Step 1: `meshgen_scatter`.** Build each piece by transforming unit
  primitives into the output buffer with flat normals and a set color:
  - **trunk:** an 8-sided cylinder (from `meshgen_cylinder`'s math), radius
    `TREE_TRUNK_RADIUS*scale`, spanning y from 0 to `TREE_TRUNK_HEIGHT*scale`,
    color `{0.40, 0.27, 0.15}`;
  - **canopy:** an 8-sided cone, base radius `TREE_CANOPY_RADIUS*scale` at
    `0.55*TREE_TRUNK_HEIGHT*scale`, apex at `1.9*TREE_TRUNK_HEIGHT*scale`,
    color `{0.16, 0.42, 0.18}`;
  - **bush:** a low-poly sphere (6 slices × 4 stacks), radius `r`, squashed to
    `0.6 r` in y and centered at `pos.y + 0.3 r`, color `{0.22, 0.48, 0.20}`.

  Write a small local helper:
  `append_scaled(Vertex *dst, int *n, const Vertex *src, int src_count, b3Vec3 offset, b3Vec3 scale, b3Vec3 color)`.
  It scales and offsets positions, transforms normals by `1/scale` and
  renormalizes them, and sets the colors. Generate the unit primitives once
  per call with the existing `meshgen_cylinder` / `meshgen_sphere`, plus a
  local cone builder, then free them.

  Note that `meshgen_cylinder` spans y from -1 to 1. Map it with
  `scale.y = h/2` and `offset.y = base + h/2`.
- [ ] **Step 2: App mesh lifecycle.**
  - Add a `Mesh scatter_mesh;` field.
  - Build it in `app_new_match` next to the terrain mesh, with
    `upload_and_free`. A NULL result gives an empty mesh, and rendering skips
    it.
  - Free it in `app_free_world`.
  - Draw it in `draw_world` right after the terrain, with an identity model
    matrix and `COLOR_WHITE`.
- [ ] **Step 3: Stones.** In `draw_world`, for each remaining stone:
  - `r = trebuchet_stone_radius(&a->treb.spec, mass)`, drawn with `a->sphere`
    at `pos + (0, 0.7r, 0)` and scale `(r, r, r)`;
  - the tint depends on range, using horizontal distance from the chassis:
    - `COLOR_ROCK` normally;
    - `COLOR_STONE_IN_RANGE {0.95, 0.80, 0.45, 1}` when in range;
    - `COLOR_STONE_NEAREST {1.0, 0.92, 0.55, 1}` for `a->nearest_stone`.
  - Range highlights show only while the state is DRIVING or AIMING.
- [ ] **Step 4: Pickup ring.** A new `draw_pickup_ring(App *a)`, called after
  `draw_arc`, only in `MATCH_DRIVING`:
  - 48 segments plus a closing point;
  - points at `chassis + R(cos, 0, sin)` with
    `y = island_height_at(x, z) + 0.15`;
  - `renderer_draw_line_strip` with color `{1.0, 0.9, 0.5, 0.8}`.
- [ ] **Step 5: Visual check.**
  - Build, then `TREB_CAPTURE=<scratch>/scatter.ppm ./build/trebuchet 7`.
  - Convert with `magick`, view the frame, and confirm that trees, bushes,
    stones and the ring are visible and sit on the ground.
  - Describe what you saw in the report.
- [ ] **Step 6: Run the tests** (unchanged, still passing). **Commit**
  `feat: render scatter, island stones, pickup highlights and ring`.

---

### Task 7: HUD: cargo panel, prompts, mass labels, aim readout, minimap stones

**Files:** Modify `src/ui/hud.h`, `src/ui/hud.cpp`, `src/app.c`, `README.md` (controls section only)

**Interfaces:**
- Consumes: `Cargo`, `Scatter`, `a->nearest_stone`, and the frame's view-projection matrix.
- Produces: `HudModel` fields, replacing `int ammo`:

```c
    const Cargo *cargo;                /* NULL on the error frame */
    const Scatter *scatter;            /* minimap stones + labels */
    const float *view_proj;            /* column-major 4x4 for projecting labels; NULL = no labels */
    float pickup_radius;
    int nearest_stone;                 /* -1 none */
    float selected_mass;               /* stone on the arm (aiming), 0 none */
    float predicted_speed;             /* m/s at full power for the selected stone, 0 none */
```

- [ ] **Step 1: App.**
  - Fill the new fields in `hud_model`. `view_proj` points at the `vp` array
    from `render_frame`, so `hud_model` takes it as a parameter.
  - `predicted_speed` is
    `b3Length(trebuchet_predict_release_velocity(&a->treb, 1.0f))` when
    `a->treb.stone_loaded`, otherwise 0.
  - Remove `.ammo`.
- [ ] **Step 2: Status window.** Replace "Stones: %d" with
  `Cargo: %d/%d` (count/capacity), then one line listing the masses, e.g.
  `[212] 98 140 kg`, with brackets around the selected stone.
  - **When aiming with a stone loaded**, add:
    - `Stone: %.0f kg   v0 %.0f m/s   KE %.0f kJ`, where
      KE = `0.5 * m * v² / 1000` at full power;
    - `Q: next stone` when `count > 1`.
  - **When aiming with an empty cargo**, show `No stones: drive and collect (E)`.
  - **The status window keeps `NoInputs`.**
- [ ] **Step 3: Pickup prompt and mass labels.** Add a new function,
  `stone_labels(const HudModel *m)`, that draws into
  `ImGui::GetForegroundDrawList()`.
  - For each scatter stone within `pickup_radius` of `treb_pos`, measured
    horizontally, project `pos + (0, 1.2, 0)` with `view_proj`.
    - Compute the clip coordinates, skip the stone if `w <= 0`, then map
      `ndc → (ndc.x*0.5+0.5)*DisplaySize.x, (1-(ndc.y*0.5+0.5))*DisplaySize.y`.
    - Draw `"%.0f kg"` centered there, over a dark rounded rect.
    - The nearest stone gets yellow text, and the others white.
  - Above the nearest stone's label, draw
    - `"E: pick up"` if the cargo isn't full,
    - otherwise `"Cargo full %d/%d"`.
  - Only in DRIVING or AIMING.
- [ ] **Step 4: Minimap stones.** In `minimap_window`, before the castle
  marker, draw each remaining stone as `AddCircleFilled(pt, 2.5f, IM_COL32(200, 200, 200, 255))`.
- [ ] **Step 5: README.** Add `E` (pick up stone) and `Q` (next stone, while
  aiming) to the controls list, and replace any mention of the fixed 10
  stones.
- [ ] **Step 6: Visual check.** Write a temporary, uncommitted patch to
  `app.c` that:
  - starts with `nearest_stone` in range, by placing the chassis next to stone
    0 in `app_new_match` only when the env var `TREB_DEV_NEAR_STONE` is set;
  - or uses the simpler approach of temporarily raising `pickup_radius`.

  Capture a frame showing the mass labels, the prompt, the cargo panel and the
  minimap dots. View it and describe it in the report. **Revert the patch
  before committing.**
- [ ] **Step 7: Run the tests, build web too**
  (`source /home/quincy/tools/emsdk/emsdk_env.sh && cmake --build build-web -j`).
  **Commit** `feat: HUD cargo panel, pickup prompt, stone mass labels`.
