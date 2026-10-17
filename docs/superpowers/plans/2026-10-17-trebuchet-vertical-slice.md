# Trebuchet Vertical Slice Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A playable slice: drive a Box3D-simulated wheeled trebuchet across a libmapgenq-generated 3D island, fire stones at a single-block castle, topple it, and move on to the next island (seed + 1).

**Architecture:** `treb_core` is a headless C17 static library (rng, physics wrapper, island, placement, castle, trebuchet, match rules) linking libmapgenq and Box3D, tested with Unity under CTest. The `trebuchet` executable adds SDL3 windowing and input, a small GL 3.3 / GLES 3.0 renderer shared by native and WebGL2, a chase camera, and an ImGui HUD.

**Tech Stack:** C17, C++17 (ImGui only), CMake ≥ 3.25, SDL3 (system package natively, `--use-port=sdl3` on web), OpenGL 3.3 core / WebGL2, Box3D v0.1.0, libmapgenq, Dear ImGui (from the cimgui submodule), Unity test framework, Emscripten.

**Spec:** `docs/superpowers/specs/2026-10-17-trebuchet-vertical-slice-design.md`. Read its final section, "Revisions made during implementation planning", first.

## Global Constraints

- Language: C17 (`CMAKE_C_STANDARD 17`, extensions off). The only C++ file is `src/ui/hud.cpp`.
- Warnings on every Trebuchet target, via `treb_set_warnings()`: `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes` (C only). Never apply them to submodules. Submodules are added with `SYSTEM` so their headers don't warn.
- Code must build warning-free natively. Use explicit casts for int↔float and size_t↔int conversions.
- Dependencies are git submodules under `external/`, pinned to commits, with no configure-time fetching. Box3D is pinned to tag `v0.1.0`.
- `treb_core` must not include SDL or GL headers.
- Units are meters, kilograms and seconds. Y is up. Gravity is `(0, -9.81, 0)`. Trebuchet forward is local +Z, and yaw rotates about +Y (forward = `(sin yaw, 0, cos yaw)`).
- Physics: fixed `PHYSICS_DT = 1/60` with 4 sub-steps, at most 5 steps per frame.
- Island defaults: `grid_n = 129`, `size_m = 400`, `height_m = 40`, sea level 0.
- Placement: castle pad radius 10 m, castle at least 30 m from water, trebuchet 120–180 m from the castle on slope < 0.25.
- Castle toppled: up-axis more than 60° from world up, or center below `start_pos.y - half.y`.
- Match: 10 shots of ammo, 3 s grace after the last stone before a loss, WON → seed + 1, LOST → same seed.
- Box3D API notes, verified against v0.1.0 headers:
  - The wheel joint suspends and steers along frame A's local **x** and spins about frame B's local **z**.
  - The revolute joint rotates about frame A's local **z**.
  - `b3CreateCylinder(height, radius, yOffset, sides)` builds along local **y**.
  - The height field uses `heights[row * countX + column]`, with x = column and z = row. It copies the heights, but the `b3HeightFieldData` must outlive the shape.
  - Use `b3CreateTransformedHullShape` for every hull, because it clones the geometry.
- Build directories: native `build/`, web `build-web/`.

## File Structure

```
CMakeLists.txt                 top-level build (Task 1, extended in Tasks 2–12)
cmake/TrebWarnings.cmake       treb_set_warnings(target)
.gitignore
external/{libmapgenq,box3d,cimgui,Unity}   submodules
src/core/rng.{h,c}             splitmix64 RNG
src/physics/physics.{h,c}      b3World wrapper, terrain from grid, box helper
src/world/trebuchet.{h,c}      rig build, drive, brace, aim, load, fire, release
src/world/castle.{h,c}         block list + toppled rule
src/world/island.{h,c}         libmapgenq → smoothed height grid, queries, pad flatten
src/world/placement.{h,c}      castle + trebuchet spawn selection
src/world/match.{h,c}          pure state machine (no physics)
src/render/gl.{h,c}            GL loader (native) / GLES3 header (web)
src/render/mat4.h              column-major matrix helpers
src/render/renderer.{h,c}      lit shader, line shader, mesh upload, draw
src/render/meshgen.{h,c}       cube, cylinder, sphere, terrain, water vertex arrays
src/render/camera.{h,c}        chase camera with orbit and zoom
src/platform/input.{h,c}       SDL events → InputState
src/ui/hud.{h,cpp}             ImGui HUD, overlays, debug panel
src/app.{h,c}                  window, world lifecycle, frame loop
src/main.c                     entry point (native loop / emscripten loop)
web/shell.html                 Emscripten page
tests/CMakeLists.txt, tests/test_main.c, tests/test_*.c
```

---

### Task 1: Project scaffold, submodules, RNG

**Files:**
- Create: `.gitignore`, `CMakeLists.txt`, `cmake/TrebWarnings.cmake`, `src/core/rng.h`, `src/core/rng.c`, `tests/CMakeLists.txt`, `tests/test_main.c`, `tests/test_rng.c`
- Create (submodules): `external/libmapgenq`, `external/box3d`, `external/cimgui`, `external/Unity`

**Interfaces:**
- Produces: `void rng_seed(Rng *rng, uint64_t seed)`, `uint32_t rng_next_u32(Rng *rng)`, `float rng_next_f32(Rng *rng)` (in [0,1)). It also produces the target `treb_core`, the test executable `treb_tests` (CTest name `treb.unit`), and the insertion markers `/* @@DECLS@@ */` and `/* @@RUNS@@ */` in `tests/test_main.c`.

- [ ] **Step 1: Add submodules**

```bash
cd /home/quincy/code/Trebuchet
git submodule add git@github.com:Qjs/libmapgenq.git external/libmapgenq
git submodule add https://github.com/erincatto/box3d.git external/box3d
git -C external/box3d checkout v0.1.0
git submodule add https://github.com/cimgui/cimgui.git external/cimgui
git -C external/cimgui submodule update --init imgui
git submodule add https://github.com/ThrowTheSwitch/Unity.git external/Unity
git -C external/Unity checkout "$(git -C external/Unity tag --sort=-v:refname | head -1)"
```

Do **not** init libmapgenq's own submodules (SDL, cimgui). They are only needed for its examples.

- [ ] **Step 2: Write `.gitignore`**

```
build*/
.fetchcontent-cache/
imgui.ini
```

- [ ] **Step 3: Write `cmake/TrebWarnings.cmake`**

```cmake
function(treb_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(TREB_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wshadow
            $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes>
        )
        if(TREB_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
```

- [ ] **Step 4: Write top-level `CMakeLists.txt`**

```cmake
cmake_minimum_required(VERSION 3.25)

project(trebuchet VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TREB_BUILD_GAME "Build the SDL3/OpenGL game executable" ON)
option(TREB_WARNINGS_AS_ERRORS "Treat Trebuchet warnings as errors" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(TrebWarnings)

set(MAPGENQ_BUILD_TESTS OFF CACHE BOOL "Disable libmapgenq tests" FORCE)
set(MAPGENQ_BUILD_SDL3 OFF CACHE BOOL "Disable libmapgenq SDL adapter" FORCE)
set(MAPGENQ_BUILD_EXAMPLES OFF CACHE BOOL "Disable libmapgenq examples" FORCE)
add_subdirectory(external/libmapgenq EXCLUDE_FROM_ALL SYSTEM)

# Pinned git submodule: Box3D v0.1.0. Samples/tests are only built when Box3D is top level.
add_subdirectory(external/box3d EXCLUDE_FROM_ALL SYSTEM)

add_library(treb_core STATIC
    src/core/rng.c
)
target_include_directories(treb_core PUBLIC src)
target_link_libraries(treb_core PUBLIC mapgenq box3d::box3d m)
treb_set_warnings(treb_core)

if(NOT EMSCRIPTEN)
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(external/Unity EXCLUDE_FROM_ALL SYSTEM)
        add_subdirectory(tests)
    endif()
endif()
```

- [ ] **Step 5: Write `tests/CMakeLists.txt` and `tests/test_main.c`**

`tests/CMakeLists.txt`:

```cmake
add_executable(treb_tests
    test_main.c
    test_rng.c
)
target_link_libraries(treb_tests PRIVATE treb_core unity::framework)
treb_set_warnings(treb_tests)

add_test(NAME treb.unit COMMAND treb_tests)
```

`tests/test_main.c`:

```c
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* test_rng.c */
void test_rng_repeats_sequence_for_same_seed(void);
void test_rng_differs_for_different_seeds(void);
void test_rng_f32_in_unit_range(void);
/* @@DECLS@@ */

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_rng_repeats_sequence_for_same_seed);
    RUN_TEST(test_rng_differs_for_different_seeds);
    RUN_TEST(test_rng_f32_in_unit_range);
    /* @@RUNS@@ */
    return UNITY_END();
}
```

Every later task adds its declarations directly above `/* @@DECLS@@ */` and its `RUN_TEST` lines directly above `/* @@RUNS@@ */`.

- [ ] **Step 6: Write the failing RNG test `tests/test_rng.c`**

```c
#include "core/rng.h"
#include "unity.h"

void test_rng_repeats_sequence_for_same_seed(void) {
    Rng a;
    Rng b;
    rng_seed(&a, 123456u);
    rng_seed(&b, 123456u);
    for (int i = 0; i < 16; ++i) {
        TEST_ASSERT_EQUAL_UINT32(rng_next_u32(&a), rng_next_u32(&b));
    }
}

void test_rng_differs_for_different_seeds(void) {
    Rng a;
    Rng b;
    rng_seed(&a, 1u);
    rng_seed(&b, 2u);
    int same = 0;
    for (int i = 0; i < 16; ++i) {
        if (rng_next_u32(&a) == rng_next_u32(&b)) {
            ++same;
        }
    }
    TEST_ASSERT_LESS_THAN_INT(2, same);
}

void test_rng_f32_in_unit_range(void) {
    Rng r;
    rng_seed(&r, 42u);
    for (int i = 0; i < 256; ++i) {
        float v = rng_next_f32(&r);
        TEST_ASSERT_TRUE(v >= 0.0f);
        TEST_ASSERT_TRUE(v < 1.0f);
    }
}
```

Also create an empty-bodied header so the test compiles but fails to link. `src/core/rng.h`:

```c
#ifndef TREB_CORE_RNG_H
#define TREB_CORE_RNG_H

#include <stdint.h>

typedef struct Rng {
    uint64_t state;
} Rng;

void rng_seed(Rng *rng, uint64_t seed);
uint32_t rng_next_u32(Rng *rng);
float rng_next_f32(Rng *rng);

#endif
```

Create `src/core/rng.c` containing only `#include "core/rng.h"` for now.

- [ ] **Step 7: Configure and build. Expect a link failure.**

Run: `cmake -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build -j`
Expected: configure succeeds (it compiles nothing from SDL). Linking `treb_tests` fails with `undefined reference to 'rng_seed'`.

- [ ] **Step 8: Implement `src/core/rng.c`**

```c
#include "core/rng.h"

static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void rng_seed(Rng *rng, uint64_t seed) {
    rng->state = seed;
}

uint32_t rng_next_u32(Rng *rng) {
    return (uint32_t)(splitmix64(&rng->state) >> 32);
}

float rng_next_f32(Rng *rng) {
    return (float)(rng_next_u32(rng) >> 8) * (1.0f / 16777216.0f);
}
```

- [ ] **Step 9: Build and run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: `100% tests passed`, and `treb_tests` reports `3 Tests 0 Failures`. Also confirm the build output contains no warnings from `src/` or `tests/`.

- [ ] **Step 10: Commit**

```bash
git add .gitignore .gitmodules CMakeLists.txt cmake src tests external
git commit -m "feat: project scaffold with submodules, warnings, Unity tests, RNG"
```

---

### Task 2: Physics wrapper and grid terrain

**Files:**
- Create: `src/physics/physics.h`, `src/physics/physics.c`, `tests/test_physics.c`
- Modify: `CMakeLists.txt` (treb_core sources), `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Produces:
  - `#define PHYSICS_DT (1.0f / 60.0f)`
  - `#define PHYSICS_SUBSTEPS 4`
  - `typedef struct Physics { b3WorldId world; b3BodyId terrain; b3HeightFieldData *terrain_data; } Physics;`
  - `typedef struct TerrainDesc { const float *heights; int count_x; int count_z; float spacing; b3Vec3 origin; float min_height; float max_height; } TerrainDesc;` (`heights[z * count_x + x]`; `origin` is the world position of grid point (0,0); the grid extends toward +x and +z)
  - `void physics_init(Physics *p);`
  - `void physics_shutdown(Physics *p);`
  - `void physics_step(Physics *p, float dt);`
  - `bool physics_create_terrain(Physics *p, const TerrainDesc *desc);`
  - `bool physics_create_flat_ground(Physics *p, float size);` (33×33 grid at y = 0 centered on the origin)
  - `b3BodyId physics_create_box(Physics *p, b3Vec3 pos, b3Quat rot, b3Vec3 half, float density, float friction, bool dynamic);`

- [ ] **Step 1: Write the failing tests `tests/test_physics.c`**

```c
#include "physics/physics.h"
#include "unity.h"

#include <stdlib.h>

static void step_seconds(Physics *p, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        physics_step(p, PHYSICS_DT);
    }
}

void test_physics_box_rests_on_flat_ground(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 100.0f));
    b3BodyId box = physics_create_box(&p, (b3Vec3){0.0f, 3.0f, 0.0f}, b3Quat_identity,
                                      (b3Vec3){1.0f, 1.0f, 1.0f}, 100.0f, 0.8f, true);
    step_seconds(&p, 3.0f);
    b3Vec3 pos = b3Body_GetPosition(box);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.0f, pos.y);
    physics_shutdown(&p);
}

void test_physics_terrain_columns_follow_x(void) {
    const int n = 33;
    const float spacing = 2.0f;
    float *h = malloc(sizeof(float) * (size_t)(n * n));
    TEST_ASSERT_NOT_NULL(h);
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            h[z * n + x] = 0.5f * (float)x; /* rises along +x only */
        }
    }
    Physics p;
    physics_init(&p);
    TerrainDesc d = {.heights = h, .count_x = n, .count_z = n, .spacing = spacing,
                     .origin = {-32.0f, 0.0f, -32.0f}, .min_height = -1.0f, .max_height = 20.0f};
    TEST_ASSERT_TRUE(physics_create_terrain(&p, &d));
    free(h); /* the height field copies the heights */

    /* World x = 8 is grid column 20, so the ground height is 10 m. */
    b3BodyId box = physics_create_box(&p, (b3Vec3){8.0f, 13.0f, 0.0f}, b3Quat_identity,
                                      (b3Vec3){0.5f, 0.5f, 0.5f}, 100.0f, 0.9f, true);
    step_seconds(&p, 3.0f);
    b3Vec3 pos = b3Body_GetPosition(box);
    TEST_ASSERT_FLOAT_WITHIN(0.4f, 10.5f, pos.y);
    physics_shutdown(&p);
}
```

Register them. Add `test_physics.c` to `add_executable(treb_tests ...)` in `tests/CMakeLists.txt`. In `tests/test_main.c`, add above `/* @@DECLS@@ */`:

```c
/* test_physics.c */
void test_physics_box_rests_on_flat_ground(void);
void test_physics_terrain_columns_follow_x(void);
```

and above `/* @@RUNS@@ */`:

```c
    RUN_TEST(test_physics_box_rests_on_flat_ground);
    RUN_TEST(test_physics_terrain_columns_follow_x);
```

- [ ] **Step 2: Build. It must fail.**

Run: `cmake --build build -j`
Expected: compile error, `physics/physics.h: No such file or directory`.

- [ ] **Step 3: Write `src/physics/physics.h`**

```c
#ifndef TREB_PHYSICS_PHYSICS_H
#define TREB_PHYSICS_PHYSICS_H

#include <box3d/box3d.h>
#include <stdbool.h>

#define PHYSICS_DT (1.0f / 60.0f)
#define PHYSICS_SUBSTEPS 4

typedef struct Physics {
    b3WorldId world;
    b3BodyId terrain;
    b3HeightFieldData *terrain_data; /* owned; must outlive the terrain shape */
} Physics;

/* Regular height grid. heights[z * count_x + x]; grid point (0,0) sits at origin,
 * columns advance along +x and rows along +z, both by spacing meters. */
typedef struct TerrainDesc {
    const float *heights;
    int count_x;
    int count_z;
    float spacing;
    b3Vec3 origin;
    float min_height;
    float max_height;
} TerrainDesc;

void physics_init(Physics *p);
void physics_shutdown(Physics *p);
void physics_step(Physics *p, float dt);

bool physics_create_terrain(Physics *p, const TerrainDesc *desc);
bool physics_create_flat_ground(Physics *p, float size);

b3BodyId physics_create_box(Physics *p, b3Vec3 pos, b3Quat rot, b3Vec3 half, float density,
                            float friction, bool dynamic);

#endif
```

- [ ] **Step 4: Write `src/physics/physics.c`**

```c
#include "physics/physics.h"

#include <stdint.h>
#include <stdlib.h>

static const float TERRAIN_FRICTION = 0.9f;
static const int FLAT_GROUND_COUNT = 33;

void physics_init(Physics *p) {
    b3WorldDef wd = b3DefaultWorldDef();
    wd.gravity = (b3Vec3){0.0f, -9.81f, 0.0f};
    p->world = b3CreateWorld(&wd);
    p->terrain = b3_nullBodyId;
    p->terrain_data = NULL;
}

void physics_shutdown(Physics *p) {
    if (B3_IS_NON_NULL(p->world)) {
        b3DestroyWorld(p->world);
    }
    p->world = b3_nullWorldId;
    if (p->terrain_data) {
        b3DestroyHeightField(p->terrain_data);
        p->terrain_data = NULL;
    }
    p->terrain = b3_nullBodyId;
}

void physics_step(Physics *p, float dt) {
    b3World_Step(p->world, dt, PHYSICS_SUBSTEPS);
}

bool physics_create_terrain(Physics *p, const TerrainDesc *desc) {
    if (!desc->heights || desc->count_x < 2 || desc->count_z < 2 || p->terrain_data) {
        return false;
    }
    size_t cells = (size_t)(desc->count_x - 1) * (size_t)(desc->count_z - 1);
    uint8_t *materials = calloc(cells, 1);
    if (!materials) {
        return false;
    }
    b3HeightFieldDef def = {0};
    def.heights = (float *)desc->heights; /* Box3D copies; it does not write */
    def.materialIndices = materials;
    def.scale = (b3Vec3){desc->spacing, 1.0f, desc->spacing};
    def.countX = desc->count_x;
    def.countZ = desc->count_z;
    def.globalMinimumHeight = desc->min_height;
    def.globalMaximumHeight = desc->max_height;
    def.clockwiseWinding = false;
    p->terrain_data = b3CreateHeightField(&def);
    free(materials);
    if (!p->terrain_data) {
        return false;
    }

    b3BodyDef bd = b3DefaultBodyDef();
    bd.position = desc->origin;
    p->terrain = b3CreateBody(p->world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.baseMaterial.friction = TERRAIN_FRICTION;
    b3CreateHeightFieldShape(p->terrain, &sd, p->terrain_data);
    return true;
}

bool physics_create_flat_ground(Physics *p, float size) {
    const int n = FLAT_GROUND_COUNT;
    float *heights = calloc((size_t)(n * n), sizeof(float));
    if (!heights) {
        return false;
    }
    TerrainDesc d = {.heights = heights,
                     .count_x = n,
                     .count_z = n,
                     .spacing = size / (float)(n - 1),
                     .origin = {-0.5f * size, 0.0f, -0.5f * size},
                     .min_height = -1.0f,
                     .max_height = 1.0f};
    bool ok = physics_create_terrain(p, &d);
    free(heights);
    return ok;
}

b3BodyId physics_create_box(Physics *p, b3Vec3 pos, b3Quat rot, b3Vec3 half, float density,
                            float friction, bool dynamic) {
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = dynamic ? b3_dynamicBody : b3_staticBody;
    bd.position = pos;
    bd.rotation = rot;
    b3BodyId id = b3CreateBody(p->world, &bd);

    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = density;
    sd.baseMaterial.friction = friction;
    b3BoxHull box = b3MakeBoxHull(half.x, half.y, half.z);
    b3CreateTransformedHullShape(id, &sd, &box.base, b3Transform_identity, (b3Vec3){1.0f, 1.0f, 1.0f});
    return id;
}
```

If `b3_nullWorldId` is not defined in `box3d/id.h`, use `(b3WorldId){0}`.

Add `src/physics/physics.c` to `add_library(treb_core ...)` in `CMakeLists.txt`:

```cmake
add_library(treb_core STATIC
    src/core/rng.c
    src/physics/physics.c
)
```

- [ ] **Step 5: Build and run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: all tests pass (5 tests).

If `test_physics_terrain_columns_follow_x` reports y ≈ 8.5, the height field's x/z interpretation differs from the header notes. Stop and report this before any later task, because Island and the renderer both depend on that layout.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/physics tests
git commit -m "feat: Box3D physics wrapper with grid height-field terrain"
```

---

### Task 3: Trebuchet rig — chassis, wheels, driving, steering

This is the de-risking spike for Box3D v0.1.0 wheel joints. If the tests in Step 5 cannot pass after reasonable tuning of the constants (suspension Hz, torques, wheel density), stop and report. The fallback is raycast suspension behind the same `trebuchet.h` API, which needs user sign-off.

**Files:**
- Create: `src/world/trebuchet.h`, `src/world/trebuchet.c`, `tests/test_trebuchet.c`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Consumes: `Physics`, `physics_init`, `physics_create_flat_ground`, `physics_step`, `PHYSICS_DT` (Task 2).
- Produces (full header, including the Task 4 functions so the header doesn't change later):

```c
typedef struct TrebuchetSpec { float arm_length; float motor_torque; float max_arm_speed;
                               float stone_radius; float stone_density; int ammo; } TrebuchetSpec;
typedef struct TrebuchetInput { float throttle; float steer; bool brace; float aim_yaw_nudge; } TrebuchetInput;
typedef enum ArmState { ARM_COCKED, ARM_SWINGING, ARM_RESETTING } ArmState;
typedef enum TrebPartKind { TREB_PART_BOX, TREB_PART_WHEEL } TrebPartKind;
typedef struct TrebPart { b3BodyId body; TrebPartKind kind; b3Transform local; b3Vec3 half; } TrebPart;
typedef struct Trebuchet { ... see header below ... } Trebuchet;
TrebuchetSpec trebuchet_default_spec(void);
void  trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw, float kill_y);
void  trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt);
void  trebuchet_update(Trebuchet *t, float dt);
bool  trebuchet_load_stone(Trebuchet *t);
bool  trebuchet_fire(Trebuchet *t, float power);
float trebuchet_arm_angle(const Trebuchet *t);
float trebuchet_yaw(const Trebuchet *t);
bool  trebuchet_is_sunk(const Trebuchet *t);
b3Vec3 trebuchet_predict_release_point(const Trebuchet *t);
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power);
#define TREB_RELEASE_MIN (15 deg)  TREB_RELEASE_MAX (75 deg)  TREB_ARM_REST (-30 deg)
```

`steer > 0` turns left, toward +X when facing +Z. For wheel parts, `half` is `(radius, width/2, radius)`, and `local` rotates the renderer's y-axis cylinder onto the axle.

- [ ] **Step 1: Write `src/world/trebuchet.h`**

```c
#ifndef TREB_WORLD_TREBUCHET_H
#define TREB_WORLD_TREBUCHET_H

#include "physics/physics.h"

#include <stdbool.h>

#define TREB_MAX_PARTS 16
#define TREB_DEG(d) ((d) * (B3_PI / 180.0f))
#define TREB_ARM_REST TREB_DEG(-30.0f)
#define TREB_RELEASE_MIN TREB_DEG(15.0f)
#define TREB_RELEASE_MAX TREB_DEG(75.0f)

/* Tunables. Milestone 2 upgrades modify this struct. */
typedef struct TrebuchetSpec {
    float arm_length;    /* m; the throwing side is 0.75 * arm_length */
    float motor_torque;  /* N*m, arm motor */
    float max_arm_speed; /* rad/s at power 1.0 */
    float stone_radius;  /* m */
    float stone_density; /* kg/m^3 */
    int ammo;
} TrebuchetSpec;

typedef struct TrebuchetInput {
    float throttle;      /* -1..1, ignored while braced */
    float steer;         /* -1..1, >0 turns left (+X when facing +Z) */
    bool brace;          /* lock wheels for aiming/firing */
    float aim_yaw_nudge; /* -1..1, rotates the braced rig, >0 turns left */
} TrebuchetInput;

typedef enum ArmState { ARM_COCKED, ARM_SWINGING, ARM_RESETTING } ArmState;

typedef enum TrebPartKind { TREB_PART_BOX, TREB_PART_WHEEL } TrebPartKind;

/* One renderable piece: draw mesh(kind) scaled by half, transformed by local, then by body. */
typedef struct TrebPart {
    b3BodyId body;
    TrebPartKind kind;
    b3Transform local;
    b3Vec3 half;
} TrebPart;

typedef struct Trebuchet {
    TrebuchetSpec spec;
    b3WorldId world;
    b3BodyId chassis;
    b3BodyId wheels[4]; /* 0,1 front (+z); 2,3 rear */
    b3BodyId arm;
    b3BodyId stone;     /* null when no stone exists */
    b3JointId wheel_joints[4];
    b3JointId arm_joint;
    b3JointId stone_weld;
    TrebPart parts[TREB_MAX_PARTS];
    int part_count;
    ArmState arm_state;
    float release_angle; /* arm joint angle at which the stone lets go */
    bool braced;
    bool stone_loaded;    /* stone welded to the arm */
    bool stone_in_flight; /* stone released and still alive */
    bool just_released;   /* true only for the update in which release happened */
    b3Vec3 release_velocity;
    float stone_age;
    int ammo;             /* stones not yet loaded */
    float kill_y;         /* below this the chassis is sunk and stones despawn */
} Trebuchet;

TrebuchetSpec trebuchet_default_spec(void);

void trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw,
                     float kill_y);

/* Call before each physics step. */
void trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt);
/* Call after each physics step. */
void trebuchet_update(Trebuchet *t, float dt);

bool trebuchet_load_stone(Trebuchet *t);
bool trebuchet_fire(Trebuchet *t, float power);

float trebuchet_arm_angle(const Trebuchet *t);
float trebuchet_yaw(const Trebuchet *t);
bool trebuchet_is_sunk(const Trebuchet *t);

b3Vec3 trebuchet_predict_release_point(const Trebuchet *t);
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power);

#endif
```

- [ ] **Step 2: Write the failing driving tests `tests/test_trebuchet.c`**

```c
#include "world/trebuchet.h"
#include "unity.h"

#include <math.h>

static void treb_setup(Physics *p, Trebuchet *t, float ground_size) {
    physics_init(p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(p, ground_size));
    TrebuchetSpec spec = trebuchet_default_spec();
    trebuchet_build(t, p, &spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
}

static void treb_step(Physics *p, Trebuchet *t, const TrebuchetInput *in) {
    trebuchet_apply_input(t, in, PHYSICS_DT);
    physics_step(p, PHYSICS_DT);
    trebuchet_update(t, PHYSICS_DT);
}

static void treb_sim(Physics *p, Trebuchet *t, const TrebuchetInput *in, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        treb_step(p, t, in);
    }
}

void test_trebuchet_settles_on_flat_ground(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 2.0f);
    b3Vec3 pos = b3Body_GetPosition(t.chassis);
    b3Vec3 vel = b3Body_GetLinearVelocity(t.chassis);
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(t.chassis), b3Vec3_axisY);
    TEST_ASSERT_LESS_THAN_FLOAT(0.05f, b3Length(vel));
    TEST_ASSERT_GREATER_THAN_FLOAT(0.99f, up.y);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.8f, pos.y);
    TEST_ASSERT_LESS_THAN_FLOAT(1.5f, pos.y);
    physics_shutdown(&p);
}

void test_trebuchet_throttle_drives_forward(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TrebuchetInput go = {.throttle = 1.0f};
    treb_sim(&p, &t, &go, 3.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(5.0f, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}

void test_trebuchet_reverse_drives_backward(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TrebuchetInput back = {.throttle = -1.0f};
    treb_sim(&p, &t, &back, 3.0f);
    TEST_ASSERT_LESS_THAN_FLOAT(-2.0f, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}

void test_trebuchet_steer_left_turns_toward_positive_x(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TrebuchetInput turn = {.throttle = 1.0f, .steer = 1.0f};
    treb_sim(&p, &t, &turn, 4.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.26f, trebuchet_yaw(&t)); /* > 15 degrees */
    physics_shutdown(&p);
}

void test_trebuchet_brace_holds_position(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    b3Vec3 before = b3Body_GetPosition(t.chassis);
    TrebuchetInput braced = {.throttle = 1.0f, .brace = true};
    treb_sim(&p, &t, &braced, 2.0f);
    b3Vec3 after = b3Body_GetPosition(t.chassis);
    TEST_ASSERT_LESS_THAN_FLOAT(0.1f, b3Distance(before, after));
    physics_shutdown(&p);
}
```

Register them in `tests/test_main.c`:

```c
/* test_trebuchet.c */
void test_trebuchet_settles_on_flat_ground(void);
void test_trebuchet_throttle_drives_forward(void);
void test_trebuchet_reverse_drives_backward(void);
void test_trebuchet_steer_left_turns_toward_positive_x(void);
void test_trebuchet_brace_holds_position(void);
```

```c
    RUN_TEST(test_trebuchet_settles_on_flat_ground);
    RUN_TEST(test_trebuchet_throttle_drives_forward);
    RUN_TEST(test_trebuchet_reverse_drives_backward);
    RUN_TEST(test_trebuchet_steer_left_turns_toward_positive_x);
    RUN_TEST(test_trebuchet_brace_holds_position);
```

Add `test_trebuchet.c` to `tests/CMakeLists.txt`.

- [ ] **Step 3: Build. It must fail with undefined references to `trebuchet_*`.**

Run: `cmake --build build -j`

- [ ] **Step 4: Write `src/world/trebuchet.c`, the whole file including the Task 4 functions**

Task 4 only adds tests, because building the arm is part of `trebuchet_build`.

```c
#include "world/trebuchet.h"

#include <math.h>
#include <stddef.h>

/* ---- Geometry (chassis-local, meters). Forward is +Z, up is +Y. ---- */
static const b3Vec3 CHASSIS_HALF = {1.5f, 0.3f, 2.5f};
static const float CHASSIS_DENSITY = 1500.0f;
static const b3Vec3 UPRIGHT_HALF = {0.15f, 2.0f, 0.15f};
static const float UPRIGHT_X = 1.2f;
static const float UPRIGHT_Y = 2.3f;
static const float FRAME_DENSITY = 300.0f;
static const b3Vec3 PIVOT = {0.0f, 4.2f, 0.0f};

static const float WHEEL_RADIUS = 0.8f;
static const float WHEEL_WIDTH = 0.4f;
static const float WHEEL_X = 1.8f;
static const float WHEEL_Y = -0.3f;
static const float WHEEL_Z = 1.8f;
static const float WHEEL_DENSITY = 500.0f;
static const float WHEEL_FRICTION = 1.2f;

/* ---- Drive ---- */
static const float MAX_WHEEL_SPEED = 8.0f; /* rad/s */
static const float DRIVE_TORQUE = 30000.0f;
static const float BRAKE_TORQUE = 60000.0f;
static const float MAX_STEER = TREB_DEG(30.0f);
static const float STEER_TORQUE = 20000.0f;
static const float YAW_NUDGE_RATE = 0.4f; /* rad/s */

/* ---- Arm ---- */
static const float ARM_HALF_WIDTH = 0.15f;
static const float ARM_DENSITY = 100.0f;
static const float ARM_UPPER = TREB_DEG(120.0f);
static const float ARM_RESET_SPEED = 1.5f;
static const float ARM_HOLD_GAIN = 4.0f;
static const float ARM_COCKED_TOLERANCE = 0.03f;
static const float THROW_FRACTION = 0.75f;

static const float STONE_LIFETIME = 8.0f;
static const int TREB_GROUP = -1; /* rig parts never collide with each other */

/* Wheel joint frame A: local x -> chassis up (suspension/steer), local z -> chassis +x (axle).
 * This is the 120 degree rotation about (1,1,1). */
static const b3Quat WHEEL_FRAME_Q = {{0.5f, 0.5f, 0.5f}, 0.5f};

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Revolute frame: local z -> chassis +x, so positive joint angle rotates the arm about +X. */
static b3Quat arm_axis_q(void) {
    return b3MakeQuatFromAxisAngle(b3Vec3_axisY, 0.5f * B3_PI);
}

static float throw_length(const Trebuchet *t) {
    return THROW_FRACTION * t->spec.arm_length;
}

static b3BodyId make_body(b3WorldId world, b3Vec3 pos, b3Quat rot) {
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = pos;
    bd.rotation = rot;
    bd.enableSleep = false; /* player vehicle: motors must always respond */
    return b3CreateBody(world, &bd);
}

static b3ShapeDef part_shape_def(float density, float friction) {
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = density;
    sd.baseMaterial.friction = friction;
    sd.filter.groupIndex = TREB_GROUP;
    return sd;
}

static void push_part(Trebuchet *t, b3BodyId body, TrebPartKind kind, b3Transform local, b3Vec3 half) {
    if (t->part_count < TREB_MAX_PARTS) {
        t->parts[t->part_count++] = (TrebPart){body, kind, local, half};
    }
}

static void add_box_part(Trebuchet *t, b3BodyId body, b3Vec3 half, b3Vec3 offset, float density) {
    b3ShapeDef sd = part_shape_def(density, 0.6f);
    b3BoxHull box = b3MakeBoxHull(half.x, half.y, half.z);
    b3Transform local = {offset, b3Quat_identity};
    b3CreateTransformedHullShape(body, &sd, &box.base, local, (b3Vec3){1.0f, 1.0f, 1.0f});
    push_part(t, body, TREB_PART_BOX, local, half);
}

TrebuchetSpec trebuchet_default_spec(void) {
    return (TrebuchetSpec){
        .arm_length = 8.0f,
        .motor_torque = 160000.0f,
        .max_arm_speed = 6.5f,
        .stone_radius = 0.25f,
        .stone_density = 2400.0f,
        .ammo = 10,
    };
}

void trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw,
                     float kill_y) {
    *t = (Trebuchet){0};
    t->spec = *spec;
    t->world = p->world;
    t->ammo = spec->ammo;
    t->kill_y = kill_y;
    t->release_angle = TREB_DEG(45.0f);
    t->arm_state = ARM_COCKED;

    b3Quat cq = b3MakeQuatFromAxisAngle(b3Vec3_axisY, yaw);
    b3Transform cx = {pos, cq};

    /* Chassis: base + two uprights + crossbar at the pivot. */
    t->chassis = make_body(t->world, pos, cq);
    add_box_part(t, t->chassis, CHASSIS_HALF, (b3Vec3){0.0f, 0.0f, 0.0f}, CHASSIS_DENSITY);
    add_box_part(t, t->chassis, UPRIGHT_HALF, (b3Vec3){UPRIGHT_X, UPRIGHT_Y, 0.0f}, FRAME_DENSITY);
    add_box_part(t, t->chassis, UPRIGHT_HALF, (b3Vec3){-UPRIGHT_X, UPRIGHT_Y, 0.0f}, FRAME_DENSITY);
    add_box_part(t, t->chassis, (b3Vec3){UPRIGHT_X + 0.15f, 0.12f, 0.12f}, PIVOT, FRAME_DENSITY);

    /* Wheels: cylinder hull built along y, rotated so its axis is the body's local z (axle). */
    b3HullData *cyl = b3CreateCylinder(WHEEL_WIDTH, WHEEL_RADIUS, -0.5f * WHEEL_WIDTH, 16);
    b3Transform cyl_local = {{0.0f, 0.0f, 0.0f}, b3MakeQuatFromAxisAngle(b3Vec3_axisX, 0.5f * B3_PI)};
    b3Vec3 wheel_half = {WHEEL_RADIUS, 0.5f * WHEEL_WIDTH, WHEEL_RADIUS};
    b3Quat wheel_q = b3MulQuat(cq, WHEEL_FRAME_Q);
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? -1.0f : 1.0f;
        bool front = i < 2;
        float sz = front ? 1.0f : -1.0f;
        b3Vec3 mount = {sx * WHEEL_X, WHEEL_Y, sz * WHEEL_Z};

        b3BodyId wheel = make_body(t->world, b3TransformPoint(cx, mount), wheel_q);
        b3ShapeDef sd = part_shape_def(WHEEL_DENSITY, WHEEL_FRICTION);
        b3CreateTransformedHullShape(wheel, &sd, cyl, cyl_local, (b3Vec3){1.0f, 1.0f, 1.0f});
        push_part(t, wheel, TREB_PART_WHEEL, cyl_local, wheel_half);

        b3WheelJointDef jd = b3DefaultWheelJointDef();
        jd.base.bodyIdA = t->chassis;
        jd.base.bodyIdB = wheel;
        jd.base.localFrameA = (b3Transform){mount, WHEEL_FRAME_Q};
        jd.base.localFrameB = b3Transform_identity;
        jd.enableSuspensionSpring = true;
        jd.suspensionHertz = 3.0f;
        jd.suspensionDampingRatio = 0.8f;
        jd.enableSuspensionLimit = true;
        jd.lowerSuspensionLimit = -0.25f;
        jd.upperSuspensionLimit = 0.25f;
        jd.enableSpinMotor = true;
        jd.maxSpinTorque = front ? 0.0f : DRIVE_TORQUE;
        jd.spinSpeed = 0.0f;
        jd.enableSteering = front;
        jd.steeringHertz = 5.0f;
        jd.steeringDampingRatio = 0.9f;
        jd.maxSteeringTorque = STEER_TORQUE;
        jd.targetSteeringAngle = 0.0f;
        jd.enableSteeringLimit = front;
        jd.lowerSteeringLimit = -MAX_STEER;
        jd.upperSteeringLimit = MAX_STEER;

        t->wheels[i] = wheel;
        t->wheel_joints[i] = b3CreateWheelJoint(t->world, &jd);
    }
    b3DestroyHull(cyl);

    /* Arm: pivot at the body origin, throwing tip at local (0,0,-0.75L), counterweight at +0.25L. */
    float L = spec->arm_length;
    b3Quat aq = b3MulQuat(cq, b3MakeQuatFromAxisAngle(b3Vec3_axisX, TREB_ARM_REST));
    t->arm = make_body(t->world, b3TransformPoint(cx, PIVOT), aq);
    add_box_part(t, t->arm, (b3Vec3){ARM_HALF_WIDTH, ARM_HALF_WIDTH, 0.5f * L},
                 (b3Vec3){0.0f, 0.0f, -0.25f * L}, ARM_DENSITY);
    add_box_part(t, t->arm, (b3Vec3){0.5f, 0.5f, 0.5f}, (b3Vec3){0.0f, 0.0f, 0.25f * L}, ARM_DENSITY);

    b3RevoluteJointDef rd = b3DefaultRevoluteJointDef();
    rd.base.bodyIdA = t->chassis;
    rd.base.bodyIdB = t->arm;
    rd.base.localFrameA = (b3Transform){PIVOT, arm_axis_q()};
    rd.base.localFrameB = (b3Transform){{0.0f, 0.0f, 0.0f}, arm_axis_q()};
    rd.enableLimit = true;
    rd.lowerAngle = TREB_ARM_REST - TREB_DEG(5.0f);
    rd.upperAngle = ARM_UPPER;
    rd.enableMotor = true;
    rd.maxMotorTorque = spec->motor_torque;
    rd.motorSpeed = 0.0f;
    t->arm_joint = b3CreateRevoluteJoint(t->world, &rd);
}

static void rotate_body_about(b3BodyId body, b3Vec3 pivot, b3Quat r) {
    b3Vec3 pos = b3Body_GetPosition(body);
    b3Quat rot = b3Body_GetRotation(body);
    b3Vec3 new_pos = b3Add(pivot, b3RotateVector(r, b3Sub(pos, pivot)));
    b3Body_SetTransform(body, new_pos, b3NormalizeQuat(b3MulQuat(r, rot)));
}

static void rotate_rig(Trebuchet *t, float dyaw) {
    b3Quat r = b3MakeQuatFromAxisAngle(b3Vec3_axisY, dyaw);
    b3Vec3 pivot = b3Body_GetPosition(t->chassis);
    rotate_body_about(t->chassis, pivot, r);
    for (int i = 0; i < 4; ++i) {
        rotate_body_about(t->wheels[i], pivot, r);
    }
    rotate_body_about(t->arm, pivot, r);
    if (t->stone_loaded) {
        rotate_body_about(t->stone, pivot, r);
    }
}

void trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt) {
    t->braced = in->brace;
    float throttle = clampf(in->throttle, -1.0f, 1.0f);
    float steer = clampf(in->steer, -1.0f, 1.0f);
    for (int i = 0; i < 4; ++i) {
        b3JointId j = t->wheel_joints[i];
        bool front = i < 2;
        if (in->brace) {
            b3WheelJoint_SetSpinMotorSpeed(j, 0.0f);
            b3WheelJoint_SetMaxSpinTorque(j, BRAKE_TORQUE);
        } else if (front) {
            b3WheelJoint_SetSpinMotorSpeed(j, 0.0f);
            b3WheelJoint_SetMaxSpinTorque(j, 0.0f);
        } else {
            /* Positive spin about the axle (+x) rolls the vehicle toward +z. */
            b3WheelJoint_SetSpinMotorSpeed(j, throttle * MAX_WHEEL_SPEED);
            b3WheelJoint_SetMaxSpinTorque(j, DRIVE_TORQUE);
        }
        if (front) {
            b3WheelJoint_SetTargetSteeringAngle(j, in->brace ? 0.0f : steer * MAX_STEER);
        }
    }
    if (in->brace && in->aim_yaw_nudge != 0.0f) {
        rotate_rig(t, clampf(in->aim_yaw_nudge, -1.0f, 1.0f) * YAW_NUDGE_RATE * dt);
    }
}

static void arm_drive_toward(Trebuchet *t, float target, float angle) {
    float speed = clampf(ARM_HOLD_GAIN * (target - angle), -ARM_RESET_SPEED, ARM_RESET_SPEED);
    b3RevoluteJoint_SetMaxMotorTorque(t->arm_joint, t->spec.motor_torque);
    b3RevoluteJoint_SetMotorSpeed(t->arm_joint, speed);
}

static void release_stone(Trebuchet *t) {
    if (b3Joint_IsValid(t->stone_weld)) {
        b3DestroyJoint(t->stone_weld, true);
    }
    t->stone_weld = b3_nullJointId;
    t->stone_loaded = false;
    t->stone_in_flight = true;
    t->stone_age = 0.0f;
    t->just_released = true;
    t->release_velocity = b3Body_GetLinearVelocity(t->stone);
}

static void despawn_stone(Trebuchet *t) {
    if (b3Body_IsValid(t->stone)) {
        b3DestroyBody(t->stone);
    }
    t->stone = b3_nullBodyId;
    t->stone_in_flight = false;
}

void trebuchet_update(Trebuchet *t, float dt) {
    t->just_released = false;
    float angle = trebuchet_arm_angle(t);
    switch (t->arm_state) {
    case ARM_SWINGING:
        if (angle >= t->release_angle) {
            if (t->stone_loaded) {
                release_stone(t);
            }
            t->arm_state = ARM_RESETTING;
            arm_drive_toward(t, TREB_ARM_REST, angle);
        }
        break;
    case ARM_RESETTING:
        arm_drive_toward(t, TREB_ARM_REST, angle);
        if (fabsf(angle - TREB_ARM_REST) < ARM_COCKED_TOLERANCE) {
            t->arm_state = ARM_COCKED;
        }
        break;
    case ARM_COCKED:
        arm_drive_toward(t, TREB_ARM_REST, angle);
        break;
    }

    if (t->stone_in_flight) {
        t->stone_age += dt;
        b3Vec3 sp = b3Body_GetPosition(t->stone);
        if (!b3Body_IsAwake(t->stone) || sp.y < t->kill_y || t->stone_age > STONE_LIFETIME) {
            despawn_stone(t);
        }
    }
}

bool trebuchet_load_stone(Trebuchet *t) {
    if (t->ammo <= 0 || t->stone_loaded || t->stone_in_flight || t->arm_state != ARM_COCKED) {
        return false;
    }
    b3Vec3 tip_local = {0.0f, 0.0f, -throw_length(t)};
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = b3Body_GetWorldPoint(t->arm, tip_local);
    bd.rotation = b3Body_GetRotation(t->arm);
    bd.isBullet = true;
    t->stone = b3CreateBody(t->world, &bd);
    b3ShapeDef sd = part_shape_def(t->spec.stone_density, 0.6f);
    b3Sphere sphere = {{0.0f, 0.0f, 0.0f}, t->spec.stone_radius};
    b3CreateSphereShape(t->stone, &sd, &sphere);

    b3WeldJointDef wd = b3DefaultWeldJointDef();
    wd.base.bodyIdA = t->arm;
    wd.base.bodyIdB = t->stone;
    wd.base.localFrameA = (b3Transform){tip_local, b3Quat_identity};
    wd.base.localFrameB = b3Transform_identity;
    t->stone_weld = b3CreateWeldJoint(t->world, &wd);

    t->stone_loaded = true;
    t->ammo -= 1;
    return true;
}

bool trebuchet_fire(Trebuchet *t, float power) {
    if (!t->stone_loaded || t->arm_state != ARM_COCKED) {
        return false;
    }
    float pw = clampf(power, 0.2f, 1.0f);
    t->arm_state = ARM_SWINGING;
    b3RevoluteJoint_SetMaxMotorTorque(t->arm_joint, t->spec.motor_torque);
    b3RevoluteJoint_SetMotorSpeed(t->arm_joint, pw * t->spec.max_arm_speed);
    return true;
}

float trebuchet_arm_angle(const Trebuchet *t) {
    return b3RevoluteJoint_GetAngle(t->arm_joint);
}

float trebuchet_yaw(const Trebuchet *t) {
    b3Vec3 f = b3RotateVector(b3Body_GetRotation(t->chassis), b3Vec3_axisZ);
    return atan2f(f.x, f.z);
}

bool trebuchet_is_sunk(const Trebuchet *t) {
    return b3Body_GetPosition(t->chassis).y < t->kill_y;
}

/* Tip at joint angle a (chassis-local): pivot + (0, r sin a, -r cos a). */
b3Vec3 trebuchet_predict_release_point(const Trebuchet *t) {
    float r = throw_length(t);
    float a = t->release_angle;
    b3Vec3 local = {PIVOT.x, PIVOT.y + r * sinf(a), PIVOT.z - r * cosf(a)};
    return b3Body_GetWorldPoint(t->chassis, local);
}

/* Tip velocity omega * r * (0, cos a, sin a), assuming the arm reached its target speed. */
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power) {
    float w = clampf(power, 0.2f, 1.0f) * t->spec.max_arm_speed;
    float r = throw_length(t);
    float a = t->release_angle;
    b3Vec3 local = {0.0f, w * r * cosf(a), w * r * sinf(a)};
    return b3RotateVector(b3Body_GetRotation(t->chassis), local);
}
```

Add `src/world/trebuchet.c` to `treb_core`.

- [ ] **Step 5: Build and run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: all trebuchet driving tests pass.

If a test fails, debug it with a temporary `printf` of chassis position, velocity and yaw per second inside the test. Common fixes, one at a time:
- Wrong drive direction: negate the spin speed.
- Turns the wrong way: negate the steering target.
- Settle jitter: raise `suspensionDampingRatio` to 1.0.
- Too slow: raise `DRIVE_TORQUE`.

Remove the debug prints once the tests pass. Any sign flips go in `trebuchet.c` with a comment explaining them.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/world/trebuchet.h src/world/trebuchet.c tests
git commit -m "feat: Box3D trebuchet rig with wheel-joint driving, steering and brake"
```

---

### Task 4: Trebuchet throwing — load, fire, release, despawn, aim

**Files:**
- Modify: `tests/test_trebuchet.c` (append), `tests/test_main.c`
- Modify only if tuning is required: `src/world/trebuchet.c`

**Interfaces:**
- Consumes: everything in `trebuchet.h` from Task 3.
- Produces: no new API. This task pins down the throw behavior that the match and app rely on.

- [ ] **Step 1: Append the throw tests to `tests/test_trebuchet.c`**

```c
static float horiz_dist(b3Vec3 a, b3Vec3 b) {
    float dx = a.x - b.x;
    float dz = a.z - b.z;
    return sqrtf(dx * dx + dz * dz);
}

void test_trebuchet_arm_rests_at_cocked_angle(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(TREB_DEG(3.0f), TREB_ARM_REST, trebuchet_arm_angle(&t));
    TEST_ASSERT_EQUAL_INT(ARM_COCKED, t.arm_state);
    physics_shutdown(&p);
}

void test_trebuchet_load_consumes_ammo(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    int before = t.ammo;
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t));
    TEST_ASSERT_TRUE(t.stone_loaded);
    TEST_ASSERT_EQUAL_INT(before - 1, t.ammo);
    TEST_ASSERT_FALSE(trebuchet_load_stone(&t)); /* already loaded */
    physics_shutdown(&p);
}

void test_trebuchet_fire_requires_loaded_stone(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TEST_ASSERT_FALSE(trebuchet_fire(&t, 1.0f));
    physics_shutdown(&p);
}

void test_trebuchet_full_power_throw_lands_far(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t));
    treb_sim(&p, &t, &brace, 0.5f);
    b3Vec3 start = b3Body_GetPosition(t.chassis);
    b3Vec3 predicted = trebuchet_predict_release_velocity(&t, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));

    bool released = false;
    float landing = -1.0f;
    for (int i = 0; i < 600 && landing < 0.0f; ++i) {
        treb_step(&p, &t, &brace);
        if (t.just_released) {
            released = true;
            float lp = b3Length(predicted);
            TEST_ASSERT_FLOAT_WITHIN(0.2f * lp, lp, b3Length(t.release_velocity));
            TEST_ASSERT_GREATER_THAN_FLOAT(0.9f, b3Dot(b3Normalize(predicted), b3Normalize(t.release_velocity)));
        }
        if (t.stone_in_flight && b3Body_GetPosition(t.stone).y < 0.5f) {
            landing = horiz_dist(b3Body_GetPosition(t.stone), start);
        }
    }
    TEST_ASSERT_TRUE(released);
    TEST_ASSERT_GREATER_THAN_FLOAT(80.0f, landing);
    physics_shutdown(&p);
}

void test_trebuchet_braced_throw_keeps_chassis_still(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t));
    treb_sim(&p, &t, &brace, 0.5f);
    b3Vec3 before = b3Body_GetPosition(t.chassis);
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    treb_sim(&p, &t, &brace, 3.0f);
    TEST_ASSERT_LESS_THAN_FLOAT(0.5f, horiz_dist(before, b3Body_GetPosition(t.chassis)));
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(t.chassis), b3Vec3_axisY);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.98f, up.y);
    physics_shutdown(&p);
}

void test_trebuchet_stone_despawns_and_arm_recocks(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t));
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    treb_sim(&p, &t, &brace, 10.0f);
    TEST_ASSERT_FALSE(t.stone_in_flight);
    TEST_ASSERT_TRUE(B3_IS_NULL(t.stone));
    TEST_ASSERT_EQUAL_INT(ARM_COCKED, t.arm_state);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t)); /* can load the next one */
    physics_shutdown(&p);
}

void test_trebuchet_cannot_load_without_ammo(void) {
    Physics p;
    Trebuchet t;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 600.0f));
    TrebuchetSpec spec = trebuchet_default_spec();
    spec.ammo = 1;
    trebuchet_build(&t, &p, &spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t));
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    treb_sim(&p, &t, &brace, 10.0f);
    TEST_ASSERT_EQUAL_INT(0, t.ammo);
    TEST_ASSERT_FALSE(trebuchet_load_stone(&t));
    physics_shutdown(&p);
}

void test_trebuchet_yaw_nudge_rotates_braced_rig(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    float before = trebuchet_yaw(&t);
    TrebuchetInput nudge = {.brace = true, .aim_yaw_nudge = 1.0f};
    treb_sim(&p, &t, &nudge, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.4f, trebuchet_yaw(&t) - before);
    physics_shutdown(&p);
}

void test_trebuchet_predicted_velocity_matches_geometry(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    t.release_angle = TREB_DEG(45.0f);
    b3Vec3 v = trebuchet_predict_release_velocity(&t, 1.0f);
    float expected = t.spec.max_arm_speed * 0.75f * t.spec.arm_length;
    TEST_ASSERT_FLOAT_WITHIN(0.01f * expected, expected, b3Length(v));
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, v.y);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, v.z); /* forward at yaw 0 */
    TEST_ASSERT_FLOAT_WITHIN(0.5f, v.y, v.z);   /* 45 degrees */
    physics_shutdown(&p);
}
```

Register these in `tests/test_main.c`:

```c
void test_trebuchet_arm_rests_at_cocked_angle(void);
void test_trebuchet_load_consumes_ammo(void);
void test_trebuchet_fire_requires_loaded_stone(void);
void test_trebuchet_full_power_throw_lands_far(void);
void test_trebuchet_braced_throw_keeps_chassis_still(void);
void test_trebuchet_stone_despawns_and_arm_recocks(void);
void test_trebuchet_cannot_load_without_ammo(void);
void test_trebuchet_yaw_nudge_rotates_braced_rig(void);
void test_trebuchet_predicted_velocity_matches_geometry(void);
```

```c
    RUN_TEST(test_trebuchet_arm_rests_at_cocked_angle);
    RUN_TEST(test_trebuchet_load_consumes_ammo);
    RUN_TEST(test_trebuchet_fire_requires_loaded_stone);
    RUN_TEST(test_trebuchet_full_power_throw_lands_far);
    RUN_TEST(test_trebuchet_braced_throw_keeps_chassis_still);
    RUN_TEST(test_trebuchet_stone_despawns_and_arm_recocks);
    RUN_TEST(test_trebuchet_cannot_load_without_ammo);
    RUN_TEST(test_trebuchet_yaw_nudge_rotates_braced_rig);
    RUN_TEST(test_trebuchet_predicted_velocity_matches_geometry);
```

- [ ] **Step 2: Run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`

Expected: these tests exercise code written in Task 3, so they may pass immediately. Any that fail point at a wrong assumption about the Box3D joint conventions.

- [ ] **Step 3: Fix any failures by diagnosing, not by loosening asserts**

Allowed adjustments, in `trebuchet.c` only, each with a one-line comment:
- **Arm rest angle off by a sign, or reads near 0:** Box3D measures the revolute angle relative to the creation pose. In that case keep `TREB_ARM_REST` as the physical rest pose, store `float angle_offset = TREB_ARM_REST` in the struct, and make `trebuchet_arm_angle()` return `b3RevoluteJoint_GetAngle() + angle_offset`. Set the joint limits relative to the creation pose (`lowerAngle = -TREB_DEG(5)`, `upperAngle = ARM_UPPER - TREB_ARM_REST`).
- **Arm swings backward:** negate the motor speeds and use `-angle`.
- **Release speed below 80% of prediction:** raise `motor_torque` in `trebuchet_default_spec` in steps of 20 kN·m, up to 240 kN·m.
- **Chassis tips over during the throw:** raise `CHASSIS_DENSITY` in steps of 500.

Do not change the test thresholds. They encode the spec's requirements.

- [ ] **Step 4: Run all the tests again**

Run: `ctest --test-dir build --output-on-failure`
Expected: all pass.

- [ ] **Step 5: Commit**

```bash
git add src/world/trebuchet.c src/world/trebuchet.h tests
git commit -m "test: trebuchet throw, release, despawn, ammo and aim behavior"
```

---

### Task 5: Castle

**Files:**
- Create: `src/world/castle.h`, `src/world/castle.c`, `tests/test_castle.c`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Consumes: `Physics`, `physics_create_box`, `physics_create_flat_ground` (Task 2).
- Produces:
  - `#define CASTLE_MAX_BLOCKS 64`
  - `typedef struct CastleBlock { b3BodyId body; b3Vec3 half; b3Vec3 start_pos; } CastleBlock;`
  - `typedef struct Castle { CastleBlock blocks[CASTLE_MAX_BLOCKS]; int block_count; int keep_index; } Castle;`
  - `void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos);` (`base_pos` is the ground point under the castle's center)
  - `bool castle_is_toppled(const Castle *c);`

- [ ] **Step 1: Write the failing tests `tests/test_castle.c`**

```c
#include "world/castle.h"
#include "unity.h"

#include <math.h>

static void castle_sim(Physics *p, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        physics_step(p, PHYSICS_DT);
    }
}

void test_castle_stands_on_its_own(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    TEST_ASSERT_EQUAL_INT(1, c.block_count);
    castle_sim(&p, 5.0f);
    TEST_ASSERT_FALSE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_tilted_block_reports_toppled(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    b3BodyId keep = c.blocks[c.keep_index].body;
    b3Body_SetTransform(keep, b3Body_GetPosition(keep),
                        b3MakeQuatFromAxisAngle(b3Vec3_axisX, 70.0f * (B3_PI / 180.0f)));
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_dropped_block_reports_toppled(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    CastleBlock *b = &c.blocks[c.keep_index];
    b3Vec3 low = {b->start_pos.x, b->start_pos.y - b->half.y - 0.5f, b->start_pos.z};
    b3Body_SetTransform(b->body, low, b3Quat_identity);
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_topples_from_full_power_hit(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    castle_sim(&p, 0.5f);

    /* A default stone (r = 0.25 m, 2400 kg/m^3) at 35 m/s into the upper third. */
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = (b3Vec3){-8.0f, 9.0f, 0.0f};
    bd.linearVelocity = (b3Vec3){35.0f, 0.0f, 0.0f};
    bd.gravityScale = 0.0f;
    bd.isBullet = true;
    b3BodyId stone = b3CreateBody(p.world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = 2400.0f;
    b3Sphere s = {{0.0f, 0.0f, 0.0f}, 0.25f};
    b3CreateSphereShape(stone, &sd, &s);

    castle_sim(&p, 5.0f);
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}
```

Register them (decls and `RUN_TEST`s) for:
- `test_castle_stands_on_its_own`
- `test_castle_tilted_block_reports_toppled`
- `test_castle_dropped_block_reports_toppled`
- `test_castle_topples_from_full_power_hit`

Add `test_castle.c` to `tests/CMakeLists.txt`.

- [ ] **Step 2: Build. It must fail.** Expected: `world/castle.h: No such file or directory`.

- [ ] **Step 3: Write `src/world/castle.h`**

```c
#ifndef TREB_WORLD_CASTLE_H
#define TREB_WORLD_CASTLE_H

#include "physics/physics.h"

#include <stdbool.h>
#include <stdint.h>

#define CASTLE_MAX_BLOCKS 64

typedef struct CastleBlock {
    b3BodyId body;
    b3Vec3 half;
    b3Vec3 start_pos;
} CastleBlock;

typedef struct Castle {
    CastleBlock blocks[CASTLE_MAX_BLOCKS];
    int block_count;
    int keep_index; /* the block whose fall wins the match */
} Castle;

/* base_pos: ground point under the castle center. seed is reserved for future layouts. */
void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos);
bool castle_is_toppled(const Castle *c);

#endif
```

- [ ] **Step 4: Write `src/world/castle.c`**

```c
#include "world/castle.h"

/* Tuned so one solid full-power hit in the upper third topples the keep
 * (test_castle_topples_from_full_power_hit) while it still stands on its own. */
static const b3Vec3 KEEP_HALF = {2.5f, 6.0f, 2.5f};
static const float KEEP_DENSITY = 8.0f;
static const float KEEP_FRICTION = 0.8f;
static const float TOPPLE_COS = 0.5f; /* cos(60 degrees) */

void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos) {
    (void)seed;
    *c = (Castle){0};
    b3Vec3 center = {base_pos.x, base_pos.y + KEEP_HALF.y, base_pos.z};
    CastleBlock *keep = &c->blocks[0];
    keep->half = KEEP_HALF;
    keep->start_pos = center;
    keep->body = physics_create_box(p, center, b3Quat_identity, KEEP_HALF, KEEP_DENSITY, KEEP_FRICTION, true);
    c->block_count = 1;
    c->keep_index = 0;
}

bool castle_is_toppled(const Castle *c) {
    const CastleBlock *keep = &c->blocks[c->keep_index];
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(keep->body), b3Vec3_axisY);
    if (up.y < TOPPLE_COS) {
        return true;
    }
    return b3Body_GetPosition(keep->body).y < keep->start_pos.y - keep->half.y;
}
```

Add `src/world/castle.c` to `treb_core`.

- [ ] **Step 5: Run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: all pass.

If `test_castle_topples_from_full_power_hit` fails, lower `KEEP_DENSITY` in steps of 2, but not below 2. If the block still won't topple, or `test_castle_stands_on_its_own` starts failing, stop and report.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/world/castle.* tests
git commit -m "feat: single-block castle with toppled detection"
```

---

### Task 6: Island generation

**Files:**
- Create: `src/world/island.h`, `src/world/island.c`, `tests/test_island.c`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Consumes:
  - libmapgenq: `mg_map_init`, `mg_map_generate`, `mg_sample_heightmap`, `mg_map_free`, `Map.params.{seed,site_count,raster_w,raster_h}`.
  - `TerrainDesc` (Task 2).
- Produces:
  - `typedef struct IslandParams { uint32_t seed; int grid_n; float size_m; float height_m; int smooth_passes; } IslandParams;`
  - `IslandParams island_default_params(uint32_t seed);` (129, 400, 40, 4)
  - `typedef struct Island { IslandParams params; float *heights; float spacing; float origin_x; float origin_z; float sea_level; } Island;`
  - `bool island_generate(Island *out, const IslandParams *p);`
  - `void island_free(Island *island);`
  - `float island_grid_height(const Island *is, int ix, int iz);`
  - `b3Vec3 island_grid_pos(const Island *is, int ix, int iz);` (y = height)
  - `float island_height_at(const Island *is, float x, float z);` (bilinear, clamped)
  - `bool island_is_land(const Island *is, float x, float z);` (height > sea_level + 0.5)
  - `void island_flatten_pad(Island *is, float x, float z, float radius, float height);`
  - `TerrainDesc island_terrain_desc(const Island *is);`

- [ ] **Step 1: Write the failing tests `tests/test_island.c`**

```c
#include "world/island.h"
#include "unity.h"

#include <string.h>

void test_island_same_seed_is_identical(void) {
    IslandParams ip = island_default_params(7u);
    Island a;
    Island b;
    TEST_ASSERT_TRUE(island_generate(&a, &ip));
    TEST_ASSERT_TRUE(island_generate(&b, &ip));
    size_t bytes = sizeof(float) * (size_t)(ip.grid_n * ip.grid_n);
    TEST_ASSERT_EQUAL_MEMORY(a.heights, b.heights, bytes);
    island_free(&a);
    island_free(&b);
}

void test_island_different_seeds_differ(void) {
    IslandParams pa = island_default_params(7u);
    IslandParams pb = island_default_params(8u);
    Island a;
    Island b;
    TEST_ASSERT_TRUE(island_generate(&a, &pa));
    TEST_ASSERT_TRUE(island_generate(&b, &pb));
    size_t bytes = sizeof(float) * (size_t)(pa.grid_n * pa.grid_n);
    TEST_ASSERT_TRUE(memcmp(a.heights, b.heights, bytes) != 0);
    island_free(&a);
    island_free(&b);
}

void test_island_heights_in_range_with_land_and_sea(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    float lo = 1e9f;
    float hi = -1e9f;
    for (int i = 0; i < ip.grid_n * ip.grid_n; ++i) {
        lo = is.heights[i] < lo ? is.heights[i] : lo;
        hi = is.heights[i] > hi ? is.heights[i] : hi;
    }
    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(-2.0f, lo);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(ip.height_m, hi);
    TEST_ASSERT_GREATER_THAN_FLOAT(5.0f, hi);
    /* corners are open sea */
    TEST_ASSERT_LESS_THAN_FLOAT(is.sea_level, island_grid_height(&is, 0, 0));
    TEST_ASSERT_LESS_THAN_FLOAT(is.sea_level, island_grid_height(&is, ip.grid_n - 1, ip.grid_n - 1));
    island_free(&is);
}

void test_island_height_at_matches_grid_points(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    for (int iz = 0; iz < ip.grid_n; iz += 16) {
        for (int ix = 0; ix < ip.grid_n; ix += 16) {
            b3Vec3 g = island_grid_pos(&is, ix, iz);
            TEST_ASSERT_FLOAT_WITHIN(1e-3f, g.y, island_height_at(&is, g.x, g.z));
        }
    }
    b3Vec3 last = island_grid_pos(&is, ip.grid_n - 1, ip.grid_n - 1);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f * ip.size_m, last.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f * ip.size_m, last.z);
    island_free(&is);
}

void test_island_flatten_pad_levels_center(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    island_flatten_pad(&is, 0.0f, 0.0f, 10.0f, 12.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.0f, island_height_at(&is, 0.0f, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.0f, island_height_at(&is, 6.0f, -6.0f));
    island_free(&is);
}

void test_island_terrain_desc_matches_grid(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    TerrainDesc d = island_terrain_desc(&is);
    TEST_ASSERT_EQUAL_PTR(is.heights, d.heights);
    TEST_ASSERT_EQUAL_INT(ip.grid_n, d.count_x);
    TEST_ASSERT_EQUAL_INT(ip.grid_n, d.count_z);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, is.spacing, d.spacing);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.5f * ip.size_m, d.origin.x);
    island_free(&is);
}
```

Register all six (decls and `RUN_TEST`s). Add `test_island.c` to `tests/CMakeLists.txt`.

- [ ] **Step 2: Build. It must fail.** Expected: missing `world/island.h`.

- [ ] **Step 3: Write `src/world/island.h`**

```c
#ifndef TREB_WORLD_ISLAND_H
#define TREB_WORLD_ISLAND_H

#include "physics/physics.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct IslandParams {
    uint32_t seed;
    int grid_n;        /* grid points per side */
    float size_m;      /* world size of the square grid */
    float height_m;    /* height of normalized elevation 1.0 */
    int smooth_passes; /* 3x3 box blur passes over the Voronoi samples */
} IslandParams;

/* Square height grid centered on the world origin. heights[iz * grid_n + ix]. */
typedef struct Island {
    IslandParams params;
    float *heights;
    float spacing;
    float origin_x; /* world x of column 0 */
    float origin_z; /* world z of row 0 */
    float sea_level;
} Island;

IslandParams island_default_params(uint32_t seed);
bool island_generate(Island *out, const IslandParams *p);
void island_free(Island *island);

float island_grid_height(const Island *is, int ix, int iz);
b3Vec3 island_grid_pos(const Island *is, int ix, int iz);
float island_height_at(const Island *is, float x, float z);
bool island_is_land(const Island *is, float x, float z);
void island_flatten_pad(Island *is, float x, float z, float radius, float height);
TerrainDesc island_terrain_desc(const Island *is);

#endif
```

- [ ] **Step 4: Write `src/world/island.c`**

```c
#include "world/island.h"

#include <mapgenq/mg.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const float SEABED_DEPTH = 2.0f;
static const float LAND_MARGIN = 0.5f;
static const float PAD_BLEND = 6.0f;
static const float MIN_PEAK = 5.0f;
static const unsigned MAPGEN_SITES = 4000;
static const unsigned MAPGEN_RASTER = 64; /* raster output is unused; keep it cheap */

IslandParams island_default_params(uint32_t seed) {
    return (IslandParams){.seed = seed, .grid_n = 129, .size_m = 400.0f, .height_m = 40.0f, .smooth_passes = 4};
}

static void blur3(float *h, float *tmp, int n) {
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            float sum = 0.0f;
            int count = 0;
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int xx = x + dx;
                    int zz = z + dz;
                    if (xx < 0 || zz < 0 || xx >= n || zz >= n) {
                        continue;
                    }
                    sum += h[zz * n + xx];
                    ++count;
                }
            }
            tmp[z * n + x] = sum / (float)count;
        }
    }
    memcpy(h, tmp, sizeof(float) * (size_t)n * (size_t)n);
}

bool island_generate(Island *out, const IslandParams *p) {
    memset(out, 0, sizeof *out);
    if (p->grid_n < 2) {
        return false;
    }
    int n = p->grid_n;
    size_t count = (size_t)n * (size_t)n;
    float *h = malloc(count * sizeof(float));
    float *tmp = malloc(count * sizeof(float));
    if (!h || !tmp) {
        free(h);
        free(tmp);
        return false;
    }

    Map map;
    mg_map_init(&map);
    map.params.seed = p->seed;
    map.params.site_count = MAPGEN_SITES;
    map.params.raster_w = MAPGEN_RASTER;
    map.params.raster_h = MAPGEN_RASTER;
    mg_map_generate(&map);
    bool ok = mg_sample_heightmap(&map.graph, (u32)n, (u32)n, h);
    mg_map_free(&map);
    if (!ok) {
        free(h);
        free(tmp);
        return false;
    }

    for (int i = 0; i < p->smooth_passes; ++i) {
        blur3(h, tmp, n);
    }
    free(tmp);

    float peak = -1e9f;
    for (size_t i = 0; i < count; ++i) {
        h[i] = h[i] * p->height_m - SEABED_DEPTH;
        peak = fmaxf(peak, h[i]);
    }

    out->params = *p;
    out->heights = h;
    out->spacing = p->size_m / (float)(n - 1);
    out->origin_x = -0.5f * p->size_m;
    out->origin_z = -0.5f * p->size_m;
    out->sea_level = 0.0f;
    if (peak < MIN_PEAK) {
        island_free(out);
        return false;
    }
    return true;
}

void island_free(Island *island) {
    free(island->heights);
    island->heights = NULL;
}

float island_grid_height(const Island *is, int ix, int iz) {
    return is->heights[iz * is->params.grid_n + ix];
}

b3Vec3 island_grid_pos(const Island *is, int ix, int iz) {
    return (b3Vec3){is->origin_x + (float)ix * is->spacing, island_grid_height(is, ix, iz),
                    is->origin_z + (float)iz * is->spacing};
}

float island_height_at(const Island *is, float x, float z) {
    int n = is->params.grid_n;
    float max_index = (float)(n - 1);
    float fx = fminf(fmaxf((x - is->origin_x) / is->spacing, 0.0f), max_index);
    float fz = fminf(fmaxf((z - is->origin_z) / is->spacing, 0.0f), max_index);
    int x0 = (int)fx;
    int z0 = (int)fz;
    if (x0 > n - 2) {
        x0 = n - 2;
    }
    if (z0 > n - 2) {
        z0 = n - 2;
    }
    float tx = fx - (float)x0;
    float tz = fz - (float)z0;
    float h00 = island_grid_height(is, x0, z0);
    float h10 = island_grid_height(is, x0 + 1, z0);
    float h01 = island_grid_height(is, x0, z0 + 1);
    float h11 = island_grid_height(is, x0 + 1, z0 + 1);
    float a = h00 + (h10 - h00) * tx;
    float b = h01 + (h11 - h01) * tx;
    return a + (b - a) * tz;
}

bool island_is_land(const Island *is, float x, float z) {
    return island_height_at(is, x, z) > is->sea_level + LAND_MARGIN;
}

void island_flatten_pad(Island *is, float x, float z, float radius, float height) {
    int n = is->params.grid_n;
    float reach = radius + PAD_BLEND;
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            b3Vec3 g = island_grid_pos(is, ix, iz);
            float d = sqrtf((g.x - x) * (g.x - x) + (g.z - z) * (g.z - z));
            if (d >= reach) {
                continue;
            }
            float w = d <= radius ? 1.0f : 1.0f - (d - radius) / PAD_BLEND;
            float *h = &is->heights[iz * n + ix];
            *h += (height - *h) * w;
        }
    }
}

TerrainDesc island_terrain_desc(const Island *is) {
    return (TerrainDesc){
        .heights = is->heights,
        .count_x = is->params.grid_n,
        .count_z = is->params.grid_n,
        .spacing = is->spacing,
        .origin = {is->origin_x, 0.0f, is->origin_z},
        .min_height = -SEABED_DEPTH - 1.0f,
        .max_height = is->params.height_m + 1.0f,
    };
}
```

Add `src/world/island.c` to `treb_core`.

- [ ] **Step 5: Run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: all pass. The island tests should take under about 3 s in total.

If seed 7 produces no land (`island_generate` returns false), that's a libmapgenq parameter problem. Print the peak height and report it. Don't change the seed to hide it.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/world/island.* tests
git commit -m "feat: smoothed libmapgenq island height grid with queries and pad flattening"
```

---

### Task 7: Placement

**Files:**
- Create: `src/world/placement.h`, `src/world/placement.c`, `tests/test_placement.c`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Consumes: `Island` API (Task 6), `Rng` (Task 1).
- Produces:
  - `typedef struct Placement { b3Vec3 castle_base; b3Vec3 treb_pos; float treb_yaw; } Placement;`
  - `bool placement_choose(Island *island, uint32_t seed, Placement *out);` This flattens the castle pad in `island`. `treb_pos` is the chassis spawn point (ground + 1.3 m), and `treb_yaw` faces the castle.
  - Constants exported for tests: `PLACEMENT_MIN_DIST 120.0f`, `PLACEMENT_MAX_DIST 180.0f`, `PLACEMENT_MAX_SLOPE 0.25f`, `PLACEMENT_SPAWN_CLEARANCE 1.3f`.

- [ ] **Step 1: Write the failing tests `tests/test_placement.c`**

```c
#include "world/placement.h"
#include "unity.h"

#include <math.h>

/* Returns the first seed in [1,16] whose island admits a placement, or 0. */
static uint32_t find_placeable(Island *is, Placement *pl) {
    for (uint32_t seed = 1u; seed <= 16u; ++seed) {
        IslandParams ip = island_default_params(seed);
        if (!island_generate(is, &ip)) {
            continue;
        }
        if (placement_choose(is, seed, pl)) {
            return seed;
        }
        island_free(is);
    }
    return 0u;
}

void test_placement_finds_a_valid_layout(void) {
    Island is;
    Placement pl;
    uint32_t seed = find_placeable(&is, &pl);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, seed);

    TEST_ASSERT_TRUE(island_is_land(&is, pl.castle_base.x, pl.castle_base.z));
    TEST_ASSERT_TRUE(island_is_land(&is, pl.treb_pos.x, pl.treb_pos.z));
    float dx = pl.castle_base.x - pl.treb_pos.x;
    float dz = pl.castle_base.z - pl.treb_pos.z;
    float d = sqrtf(dx * dx + dz * dz);
    TEST_ASSERT_TRUE(d >= PLACEMENT_MIN_DIST && d <= PLACEMENT_MAX_DIST);

    /* yaw faces the castle: forward = (sin yaw, 0, cos yaw) */
    float fx = sinf(pl.treb_yaw);
    float fz = cosf(pl.treb_yaw);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.99f, (fx * dx + fz * dz) / d);

    /* pad is flat and the castle sits on it */
    for (int k = 0; k < 4; ++k) {
        float ox = (k & 1) ? 5.0f : -5.0f;
        float oz = (k & 2) ? 5.0f : -5.0f;
        TEST_ASSERT_FLOAT_WITHIN(0.01f, pl.castle_base.y,
                                 island_height_at(&is, pl.castle_base.x + ox, pl.castle_base.z + oz));
    }
    TEST_ASSERT_FLOAT_WITHIN(0.01f, island_height_at(&is, pl.treb_pos.x, pl.treb_pos.z) + PLACEMENT_SPAWN_CLEARANCE,
                             pl.treb_pos.y);
    island_free(&is);
}

void test_placement_is_deterministic(void) {
    Island a;
    Island b;
    Placement pa;
    Placement pb;
    uint32_t sa = find_placeable(&a, &pa);
    uint32_t sb = find_placeable(&b, &pb);
    TEST_ASSERT_EQUAL_UINT32(sa, sb);
    TEST_ASSERT_EQUAL_MEMORY(&pa, &pb, sizeof pa);
    island_free(&a);
    island_free(&b);
}
```

Register both tests. Add `test_placement.c` to `tests/CMakeLists.txt`.

- [ ] **Step 2: Build. It must fail.** Expected: missing `world/placement.h`.

- [ ] **Step 3: Write `src/world/placement.h`**

```c
#ifndef TREB_WORLD_PLACEMENT_H
#define TREB_WORLD_PLACEMENT_H

#include "world/island.h"

#include <stdbool.h>
#include <stdint.h>

#define PLACEMENT_MIN_DIST 120.0f
#define PLACEMENT_MAX_DIST 180.0f
#define PLACEMENT_MAX_SLOPE 0.25f
#define PLACEMENT_SPAWN_CLEARANCE 1.3f

typedef struct Placement {
    b3Vec3 castle_base; /* ground point under the castle center (on the flattened pad) */
    b3Vec3 treb_pos;    /* chassis spawn position */
    float treb_yaw;     /* faces the castle */
} Placement;

/* Picks the castle site (highest land >= 30 m from water), flattens its pad in island,
 * then picks a trebuchet site 120-180 m away on gentle land. Deterministic per seed. */
bool placement_choose(Island *island, uint32_t seed, Placement *out);

#endif
```

- [ ] **Step 4: Write `src/world/placement.c`**

```c
#include "world/placement.h"

#include "core/rng.h"

#include <math.h>
#include <stdlib.h>

static const float CASTLE_COAST_CLEARANCE = 30.0f;
static const float CASTLE_PAD_RADIUS = 10.0f;
static const float LAND_MIN = 1.0f;
static const int TREB_CLEAR_CELLS = 2;
static const uint64_t PLACEMENT_SALT = 0x7EB0C4E7ull;

static bool land_height(const Island *is, float h) {
    return h > is->sea_level + LAND_MIN;
}

static bool clear_of_water(const Island *is, int ix, int iz, int r) {
    int n = is->params.grid_n;
    for (int dz = -r; dz <= r; ++dz) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dz * dz > r * r) {
                continue;
            }
            int xx = ix + dx;
            int zz = iz + dz;
            if (xx < 0 || zz < 0 || xx >= n || zz >= n) {
                return false;
            }
            if (!land_height(is, island_grid_height(is, xx, zz))) {
                return false;
            }
        }
    }
    return true;
}

static float slope_at(const Island *is, int ix, int iz) {
    static const int OFFS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int n = is->params.grid_n;
    float h = island_grid_height(is, ix, iz);
    float worst = 0.0f;
    for (int k = 0; k < 4; ++k) {
        int xx = ix + OFFS[k][0];
        int zz = iz + OFFS[k][1];
        if (xx < 0 || zz < 0 || xx >= n || zz >= n) {
            continue;
        }
        worst = fmaxf(worst, fabsf(island_grid_height(is, xx, zz) - h) / is->spacing);
    }
    return worst;
}

bool placement_choose(Island *is, uint32_t seed, Placement *out) {
    int n = is->params.grid_n;
    int clear_cells = (int)ceilf(CASTLE_COAST_CLEARANCE / is->spacing);

    int best = -1;
    float best_h = -1e9f;
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            float h = island_grid_height(is, ix, iz);
            if (h > best_h && land_height(is, h) && clear_of_water(is, ix, iz, clear_cells)) {
                best = iz * n + ix;
                best_h = h;
            }
        }
    }
    if (best < 0) {
        return false;
    }
    b3Vec3 castle = island_grid_pos(is, best % n, best / n);
    island_flatten_pad(is, castle.x, castle.z, CASTLE_PAD_RADIUS, best_h);

    int *cands = malloc(sizeof(int) * (size_t)(n * n));
    if (!cands) {
        return false;
    }
    int count = 0;
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            b3Vec3 g = island_grid_pos(is, ix, iz);
            float d = sqrtf((g.x - castle.x) * (g.x - castle.x) + (g.z - castle.z) * (g.z - castle.z));
            if (d < PLACEMENT_MIN_DIST || d > PLACEMENT_MAX_DIST) {
                continue;
            }
            if (!clear_of_water(is, ix, iz, TREB_CLEAR_CELLS) || slope_at(is, ix, iz) > PLACEMENT_MAX_SLOPE) {
                continue;
            }
            cands[count++] = iz * n + ix;
        }
    }
    if (count == 0) {
        free(cands);
        return false;
    }
    Rng rng;
    rng_seed(&rng, (uint64_t)seed ^ PLACEMENT_SALT);
    int pick = cands[rng_next_u32(&rng) % (uint32_t)count];
    free(cands);

    b3Vec3 tg = island_grid_pos(is, pick % n, pick / n);
    out->castle_base = (b3Vec3){castle.x, best_h, castle.z};
    out->treb_pos = (b3Vec3){tg.x, island_height_at(is, tg.x, tg.z) + PLACEMENT_SPAWN_CLEARANCE, tg.z};
    out->treb_yaw = atan2f(castle.x - tg.x, castle.z - tg.z);
    return true;
}
```

Add `src/world/placement.c` to `treb_core`.

- [ ] **Step 5: Run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: all pass.

If no seed in 1..16 places successfully, print each seed's castle height and candidate count, then stop and report. The islands may be too small for the 120–180 m band. The likely fix is `size_m = 512` in `island_default_params`, which is a user decision.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/world/placement.* tests
git commit -m "feat: deterministic castle and trebuchet placement"
```

---

### Task 8: Match state machine

**Files:**
- Create: `src/world/match.h`, `src/world/match.c`, `tests/test_match.c`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_main.c`

**Interfaces:**
- Produces:
  - `typedef enum MatchState { MATCH_DRIVING, MATCH_AIMING, MATCH_FIRING, MATCH_FLIGHT, MATCH_WON, MATCH_LOST } MatchState;`
  - `typedef enum LoseReason { LOSE_NONE, LOSE_OUT_OF_AMMO, LOSE_SUNK } LoseReason;`
  - `typedef struct MatchInput { bool brace_toggled; bool fire_pressed; bool stone_released; bool stone_active; int ammo_left; bool castle_toppled; bool trebuchet_sunk; } MatchInput;`
    - `fire_pressed` is true only when `trebuchet_fire` accepted the shot.
    - `stone_active` means a released stone is still alive.
    - `ammo_left` counts unloaded stones plus a loaded one.
  - `typedef struct Match { MatchState state; LoseReason lose_reason; float grace_timer; uint32_t seed; } Match;`
  - `#define MATCH_GRACE_SECONDS 3.0f`
  - `void match_start(Match *m, uint32_t seed);`
  - `void match_update(Match *m, const MatchInput *in, float dt);`
  - `uint32_t match_next_seed(const Match *m);`
  - `const char *match_state_name(MatchState s);`

- [ ] **Step 1: Write the failing tests `tests/test_match.c`**

```c
#include "world/match.h"
#include "unity.h"

static MatchInput idle_input(void) {
    MatchInput in = {0};
    in.ammo_left = 5;
    return in;
}

static void to_flight(Match *m) {
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(m, &in, 0.016f);
    in = idle_input();
    in.fire_pressed = true;
    match_update(m, &in, 0.016f);
    in = idle_input();
    in.stone_released = true;
    in.stone_active = true;
    match_update(m, &in, 0.016f);
}

void test_match_starts_driving(void) {
    Match m;
    match_start(&m, 9u);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_NONE, m.lose_reason);
    TEST_ASSERT_EQUAL_UINT32(9u, m.seed);
}

void test_match_brace_toggles_aiming(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_AIMING, m.state);
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
}

void test_match_fire_ignored_while_driving(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.fire_pressed = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
}

void test_match_fire_release_flight_then_aiming(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    MatchInput in = idle_input();
    in.stone_active = true;
    match_update(&m, &in, 0.5f);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    in.stone_active = false;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_AIMING, m.state);
}

void test_match_out_of_ammo_after_grace(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.ammo_left = 0;
    in.stone_active = false;
    match_update(&m, &in, 2.9f);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    match_update(&m, &in, 0.2f);
    TEST_ASSERT_EQUAL_INT(MATCH_LOST, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_OUT_OF_AMMO, m.lose_reason);
}

void test_match_topple_during_grace_wins(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.ammo_left = 0;
    match_update(&m, &in, 2.0f);
    in.castle_toppled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_WON, m.state);
}

void test_match_sunk_loses_from_driving(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.trebuchet_sunk = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_LOST, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_SUNK, m.lose_reason);
}

void test_match_won_is_terminal(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.castle_toppled = true;
    match_update(&m, &in, 0.016f);
    in = idle_input();
    in.trebuchet_sunk = true;
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_WON, m.state);
}

void test_match_next_seed(void) {
    Match m;
    match_start(&m, 41u);
    MatchInput in = idle_input();
    in.castle_toppled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_UINT32(42u, match_next_seed(&m));

    match_start(&m, 41u);
    in = idle_input();
    in.trebuchet_sunk = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_UINT32(41u, match_next_seed(&m));
}
```

Register all nine. Add `test_match.c` to `tests/CMakeLists.txt`.

- [ ] **Step 2: Build. It must fail.** Expected: missing `world/match.h`.

- [ ] **Step 3: Write `src/world/match.h`**

```c
#ifndef TREB_WORLD_MATCH_H
#define TREB_WORLD_MATCH_H

#include <stdbool.h>
#include <stdint.h>

#define MATCH_GRACE_SECONDS 3.0f

typedef enum MatchState { MATCH_DRIVING, MATCH_AIMING, MATCH_FIRING, MATCH_FLIGHT, MATCH_WON, MATCH_LOST } MatchState;

typedef enum LoseReason { LOSE_NONE, LOSE_OUT_OF_AMMO, LOSE_SUNK } LoseReason;

/* Everything the rules need for one frame; filled by the app from input + simulation. */
typedef struct MatchInput {
    bool brace_toggled;  /* Space pressed this frame */
    bool fire_pressed;   /* the trebuchet accepted a fire command this frame */
    bool stone_released; /* the stone left the arm this frame */
    bool stone_active;   /* a released stone is still alive */
    int ammo_left;       /* unloaded stones + loaded stone */
    bool castle_toppled;
    bool trebuchet_sunk;
} MatchInput;

typedef struct Match {
    MatchState state;
    LoseReason lose_reason;
    float grace_timer;
    uint32_t seed;
} Match;

void match_start(Match *m, uint32_t seed);
void match_update(Match *m, const MatchInput *in, float dt);
uint32_t match_next_seed(const Match *m);
const char *match_state_name(MatchState s);

#endif
```

- [ ] **Step 4: Write `src/world/match.c`**

```c
#include "world/match.h"

static void lose(Match *m, LoseReason reason) {
    m->state = MATCH_LOST;
    m->lose_reason = reason;
}

void match_start(Match *m, uint32_t seed) {
    *m = (Match){.state = MATCH_DRIVING, .lose_reason = LOSE_NONE, .grace_timer = 0.0f, .seed = seed};
}

void match_update(Match *m, const MatchInput *in, float dt) {
    if (m->state == MATCH_WON || m->state == MATCH_LOST) {
        return;
    }
    if (in->castle_toppled) {
        m->state = MATCH_WON;
        return;
    }
    if (in->trebuchet_sunk) {
        lose(m, LOSE_SUNK);
        return;
    }

    if (m->state == MATCH_DRIVING && in->brace_toggled) {
        m->state = MATCH_AIMING;
    } else if (m->state == MATCH_AIMING && in->brace_toggled) {
        m->state = MATCH_DRIVING;
    } else if (m->state == MATCH_AIMING && in->fire_pressed) {
        m->state = MATCH_FIRING;
    }

    if (m->state == MATCH_FIRING && in->stone_released) {
        m->state = MATCH_FLIGHT;
        return;
    }

    if (m->state == MATCH_FLIGHT && !in->stone_active) {
        if (in->ammo_left > 0) {
            m->state = MATCH_AIMING;
            m->grace_timer = 0.0f;
        } else {
            m->grace_timer += dt;
            if (m->grace_timer >= MATCH_GRACE_SECONDS) {
                lose(m, LOSE_OUT_OF_AMMO);
            }
        }
    }
}

uint32_t match_next_seed(const Match *m) {
    return m->state == MATCH_WON ? m->seed + 1u : m->seed;
}

const char *match_state_name(MatchState s) {
    switch (s) {
    case MATCH_DRIVING:
        return "Driving";
    case MATCH_AIMING:
        return "Aiming";
    case MATCH_FIRING:
        return "Firing";
    case MATCH_FLIGHT:
        return "Stone in flight";
    case MATCH_WON:
        return "Castle destroyed!";
    case MATCH_LOST:
        return "Defeat";
    }
    return "?";
}
```

Add `src/world/match.c` to `treb_core`.

- [ ] **Step 5: Run the tests**

Run: `cmake --build build -j && ctest --test-dir build --output-on-failure`
Expected: all pass.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/world/match.* tests
git commit -m "feat: match rules state machine"
```

---

### Task 9: Window, GL renderer, meshes, chase camera — the island renders

**Files:**
- Create: `src/render/gl.h`, `src/render/gl.c`, `src/render/mat4.h`, `src/render/renderer.h`, `src/render/renderer.c`, `src/render/meshgen.h`, `src/render/meshgen.c`, `src/render/camera.h`, `src/render/camera.c`, `src/app.h`, `src/app.c`, `src/main.c`
- Modify: `CMakeLists.txt` (the game target)

**Interfaces:**
- Consumes: all of `treb_core`.
- Produces:
  - `bool gl_load(void);`
  - mat4 helpers: `mat4_identity`, `mat4_mul(out, a, b)` (out = a·b, column-major, aliasing-safe), `mat4_perspective(m, fovy, aspect, zn, zf)`, `mat4_look_at(m, eye, target, up)`, `mat4_from_transform(m, b3Vec3 p, b3Quat q, b3Vec3 scale)`
  - `typedef struct Vertex { float pos[3]; float normal[3]; float color[3]; } Vertex;`
  - `typedef struct Mesh { unsigned int vao; unsigned int vbo; int count; } Mesh;`
  - `bool renderer_init(Renderer *r);`, `void renderer_shutdown(Renderer *r);`
  - `Mesh renderer_upload(const Vertex *v, int count);`, `void renderer_free_mesh(Mesh *m);`
  - `void renderer_begin(Renderer *r, int w, int h, const float view_proj[16]);`
  - `void renderer_draw(Renderer *r, const Mesh *m, const float model[16], const float tint[4]);` (alpha < 1 draws blended, without depth write)
  - `void renderer_draw_line_strip(Renderer *r, const float *xyz, int count, const float color[4]);`
  - `Vertex *meshgen_cube(int *count)`, `Vertex *meshgen_cylinder(int sides, int *count)`, `Vertex *meshgen_sphere(int slices, int stacks, int *count)`, `Vertex *meshgen_terrain(const Island *is, int *count)`, `Vertex *meshgen_water(float half_size, float y, int *count)`. All return `malloc`'d arrays that the caller frees.
  - `ChaseCamera` with `camera_init`, `camera_orbit(c, dx_px, dy_px)`, `camera_zoom(c, wheel)`, `camera_update(c, focus, focus_yaw, dt)`, `camera_view_proj(c, aspect, out)`. The `snapped` field set to false forces a snap on the next update.
  - `App *app_create(uint32_t seed)`, `bool app_frame(App *app)`, `void app_destroy(App *app)`

- [ ] **Step 1: Add the game target to `CMakeLists.txt`**

Put this between the `treb_core` block and the `if(NOT EMSCRIPTEN)` test block:

```cmake
if(TREB_BUILD_GAME)
    add_library(treb_sdl INTERFACE)
    if(EMSCRIPTEN)
        target_compile_options(treb_sdl INTERFACE --use-port=sdl3)
        target_link_options(treb_sdl INTERFACE --use-port=sdl3)
    else()
        find_package(SDL3 CONFIG REQUIRED)
        find_package(OpenGL REQUIRED)
        target_link_libraries(treb_sdl INTERFACE SDL3::SDL3 OpenGL::GL)
    endif()

    add_executable(trebuchet
        src/main.c
        src/app.c
        src/render/gl.c
        src/render/renderer.c
        src/render/meshgen.c
        src/render/camera.c
    )
    target_include_directories(trebuchet PRIVATE src)
    target_link_libraries(trebuchet PRIVATE treb_core treb_sdl)
    treb_set_warnings(trebuchet)

    if(EMSCRIPTEN)
        set(TREB_SHELL ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
        set_target_properties(trebuchet PROPERTIES SUFFIX ".html" LINK_DEPENDS ${TREB_SHELL})
        target_link_options(trebuchet PRIVATE
            "-sMAX_WEBGL_VERSION=2"
            "-sMIN_WEBGL_VERSION=2"
            "-sALLOW_MEMORY_GROWTH=1"
            "-sSTACK_SIZE=4MB"
            "--shell-file=${TREB_SHELL}"
        )
    endif()
endif()
```

- [ ] **Step 2: Write `src/render/gl.h` and `src/render/gl.c`**

`src/render/gl.h`:

```c
#ifndef TREB_RENDER_GL_H
#define TREB_RENDER_GL_H

#include <stdbool.h>

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <SDL3/SDL_opengl.h>

/* GL > 1.1 entry points, loaded at runtime through SDL_GL_GetProcAddress.
 * GL 1.1 functions (glClear, glViewport, glDrawArrays, ...) come from libGL. */
#define TREB_GL_FUNCS(X)                                       \
    X(PFNGLCREATESHADERPROC, glCreateShader)                   \
    X(PFNGLSHADERSOURCEPROC, glShaderSource)                   \
    X(PFNGLCOMPILESHADERPROC, glCompileShader)                 \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv)                     \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)           \
    X(PFNGLDELETESHADERPROC, glDeleteShader)                   \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                 \
    X(PFNGLATTACHSHADERPROC, glAttachShader)                   \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram)                     \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                   \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)         \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram)                 \
    X(PFNGLUSEPROGRAMPROC, glUseProgram)                       \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)       \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)           \
    X(PFNGLUNIFORM3FPROC, glUniform3f)                         \
    X(PFNGLUNIFORM4FPROC, glUniform4f)                         \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)             \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)             \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)       \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                       \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                       \
    X(PFNGLBUFFERDATAPROC, glBufferData)                       \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                 \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)

#define TREB_GL_DECLARE(type, name) extern type treb_##name;
TREB_GL_FUNCS(TREB_GL_DECLARE)
#undef TREB_GL_DECLARE

#define glCreateShader treb_glCreateShader
#define glShaderSource treb_glShaderSource
#define glCompileShader treb_glCompileShader
#define glGetShaderiv treb_glGetShaderiv
#define glGetShaderInfoLog treb_glGetShaderInfoLog
#define glDeleteShader treb_glDeleteShader
#define glCreateProgram treb_glCreateProgram
#define glAttachShader treb_glAttachShader
#define glLinkProgram treb_glLinkProgram
#define glGetProgramiv treb_glGetProgramiv
#define glGetProgramInfoLog treb_glGetProgramInfoLog
#define glDeleteProgram treb_glDeleteProgram
#define glUseProgram treb_glUseProgram
#define glGetUniformLocation treb_glGetUniformLocation
#define glUniformMatrix4fv treb_glUniformMatrix4fv
#define glUniform3f treb_glUniform3f
#define glUniform4f treb_glUniform4f
#define glGenVertexArrays treb_glGenVertexArrays
#define glBindVertexArray treb_glBindVertexArray
#define glDeleteVertexArrays treb_glDeleteVertexArrays
#define glGenBuffers treb_glGenBuffers
#define glBindBuffer treb_glBindBuffer
#define glBufferData treb_glBufferData
#define glDeleteBuffers treb_glDeleteBuffers
#define glEnableVertexAttribArray treb_glEnableVertexAttribArray
#define glVertexAttribPointer treb_glVertexAttribPointer
#endif

/* Must be called with a current GL context. Returns false if an entry point is missing. */
bool gl_load(void);

#endif
```

`src/render/gl.c`:

```c
#include "render/gl.h"

#ifdef __EMSCRIPTEN__
bool gl_load(void) {
    return true;
}
#else
#include <SDL3/SDL.h>
#include <stdio.h>

#define TREB_GL_DEFINE(type, name) type treb_##name;
TREB_GL_FUNCS(TREB_GL_DEFINE)
#undef TREB_GL_DEFINE

bool gl_load(void) {
#define TREB_GL_LOAD(type, name)                                    \
    treb_##name = (type)SDL_GL_GetProcAddress(#name);               \
    if (!treb_##name) {                                             \
        fprintf(stderr, "GL: missing entry point %s\n", #name);     \
        return false;                                               \
    }
    TREB_GL_FUNCS(TREB_GL_LOAD)
#undef TREB_GL_LOAD
    return true;
}
#endif
```

- [ ] **Step 3: Write `src/render/mat4.h`**

```c
#ifndef TREB_RENDER_MAT4_H
#define TREB_RENDER_MAT4_H

#include <box3d/math_functions.h>
#include <math.h>
#include <string.h>

/* Column-major 4x4 matrices: m[col * 4 + row]. */

static inline void mat4_identity(float m[16]) {
    memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static inline void mat4_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) {
                s += a[k * 4 + row] * b[c * 4 + k];
            }
            r[c * 4 + row] = s;
        }
    }
    memcpy(out, r, sizeof r);
}

static inline void mat4_perspective(float m[16], float fovy, float aspect, float zn, float zf) {
    float f = 1.0f / tanf(0.5f * fovy);
    memset(m, 0, sizeof(float) * 16);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1.0f;
    m[14] = 2.0f * zf * zn / (zn - zf);
}

static inline void mat4_look_at(float m[16], b3Vec3 eye, b3Vec3 target, b3Vec3 up) {
    b3Vec3 f = b3Normalize(b3Sub(target, eye));
    b3Vec3 s = b3Normalize(b3Cross(f, up));
    b3Vec3 u = b3Cross(s, f);
    m[0] = s.x;
    m[4] = s.y;
    m[8] = s.z;
    m[12] = -b3Dot(s, eye);
    m[1] = u.x;
    m[5] = u.y;
    m[9] = u.z;
    m[13] = -b3Dot(u, eye);
    m[2] = -f.x;
    m[6] = -f.y;
    m[10] = -f.z;
    m[14] = b3Dot(f, eye);
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

/* Translation * Rotation(q) * Scale */
static inline void mat4_from_transform(float m[16], b3Vec3 p, b3Quat q, b3Vec3 scale) {
    float x = q.v.x, y = q.v.y, z = q.v.z, w = q.s;
    m[0] = (1.0f - 2.0f * (y * y + z * z)) * scale.x;
    m[1] = (2.0f * (x * y + w * z)) * scale.x;
    m[2] = (2.0f * (x * z - w * y)) * scale.x;
    m[3] = 0.0f;
    m[4] = (2.0f * (x * y - w * z)) * scale.y;
    m[5] = (1.0f - 2.0f * (x * x + z * z)) * scale.y;
    m[6] = (2.0f * (y * z + w * x)) * scale.y;
    m[7] = 0.0f;
    m[8] = (2.0f * (x * z + w * y)) * scale.z;
    m[9] = (2.0f * (y * z - w * x)) * scale.z;
    m[10] = (1.0f - 2.0f * (x * x + y * y)) * scale.z;
    m[11] = 0.0f;
    m[12] = p.x;
    m[13] = p.y;
    m[14] = p.z;
    m[15] = 1.0f;
}

#endif
```

- [ ] **Step 4: Write `src/render/renderer.h` and `src/render/renderer.c`**

`src/render/renderer.h`:

```c
#ifndef TREB_RENDER_RENDERER_H
#define TREB_RENDER_RENDERER_H

#include <stdbool.h>

typedef struct Vertex {
    float pos[3];
    float normal[3];
    float color[3];
} Vertex;

typedef struct Mesh {
    unsigned int vao;
    unsigned int vbo;
    int count;
} Mesh;

typedef struct Renderer {
    unsigned int lit_prog;
    int lit_mvp;
    int lit_model;
    int lit_sun;
    int lit_tint;
    unsigned int line_prog;
    int line_mvp;
    int line_color;
    unsigned int line_vao;
    unsigned int line_vbo;
    float view_proj[16];
} Renderer;

bool renderer_init(Renderer *r);
void renderer_shutdown(Renderer *r);
Mesh renderer_upload(const Vertex *v, int count);
void renderer_free_mesh(Mesh *m);
void renderer_begin(Renderer *r, int width, int height, const float view_proj[16]);
/* tint multiplies vertex color; tint[3] < 1 draws blended without depth writes. */
void renderer_draw(Renderer *r, const Mesh *m, const float model[16], const float tint[4]);
void renderer_draw_line_strip(Renderer *r, const float *xyz, int count, const float color[4]);

#endif
```

`src/render/renderer.c`:

```c
#include "render/renderer.h"

#include "render/gl.h"
#include "render/mat4.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
static const char *SHADER_HEADER = "#version 300 es\nprecision highp float;\n";
#else
static const char *SHADER_HEADER = "#version 330 core\n";
#endif

static const char *LIT_VS =
    "layout(location = 0) in vec3 a_pos;\n"
    "layout(location = 1) in vec3 a_normal;\n"
    "layout(location = 2) in vec3 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_model;\n"
    "out vec3 v_normal;\n"
    "out vec3 v_color;\n"
    "void main() {\n"
    "    v_normal = mat3(u_model) * a_normal;\n"
    "    v_color = a_color;\n"
    "    gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
    "}\n";

static const char *LIT_FS =
    "in vec3 v_normal;\n"
    "in vec3 v_color;\n"
    "uniform vec3 u_sun_dir;\n"
    "uniform vec4 u_tint;\n"
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec3 n = normalize(v_normal);\n"
    "    float d = max(dot(n, -u_sun_dir), 0.0);\n"
    "    o_color = vec4(v_color * u_tint.rgb * (0.35 + 0.65 * d), u_tint.a);\n"
    "}\n";

static const char *LINE_VS =
    "layout(location = 0) in vec3 a_pos;\n"
    "uniform mat4 u_mvp;\n"
    "void main() { gl_Position = u_mvp * vec4(a_pos, 1.0); }\n";

static const char *LINE_FS =
    "uniform vec4 u_color;\n"
    "out vec4 o_color;\n"
    "void main() { o_color = u_color; }\n";

static GLuint compile_shader(GLenum type, const char *body) {
    GLuint sh = glCreateShader(type);
    const char *srcs[2] = {SHADER_HEADER, body};
    glShaderSource(sh, 2, srcs, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, (GLsizei)sizeof log, NULL, log);
        fprintf(stderr, "shader compile failed:\n%s\n", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint link_program(const char *vs_body, const char *fs_body) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_body);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_body);
    if (!vs || !fs) {
        return 0;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(prog, (GLsizei)sizeof log, NULL, log);
        fprintf(stderr, "program link failed:\n%s\n", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool renderer_init(Renderer *r) {
    r->lit_prog = link_program(LIT_VS, LIT_FS);
    r->line_prog = link_program(LINE_VS, LINE_FS);
    if (!r->lit_prog || !r->line_prog) {
        return false;
    }
    r->lit_mvp = glGetUniformLocation(r->lit_prog, "u_mvp");
    r->lit_model = glGetUniformLocation(r->lit_prog, "u_model");
    r->lit_sun = glGetUniformLocation(r->lit_prog, "u_sun_dir");
    r->lit_tint = glGetUniformLocation(r->lit_prog, "u_tint");
    r->line_mvp = glGetUniformLocation(r->line_prog, "u_mvp");
    r->line_color = glGetUniformLocation(r->line_prog, "u_color");

    glGenVertexArrays(1, &r->line_vao);
    glGenBuffers(1, &r->line_vbo);
    glBindVertexArray(r->line_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->line_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, (GLsizei)(3 * sizeof(float)), (const void *)0);
    glBindVertexArray(0);
    return true;
}

void renderer_shutdown(Renderer *r) {
    glDeleteBuffers(1, &r->line_vbo);
    glDeleteVertexArrays(1, &r->line_vao);
    glDeleteProgram(r->lit_prog);
    glDeleteProgram(r->line_prog);
}

Mesh renderer_upload(const Vertex *v, int count) {
    Mesh m = {0};
    m.count = count;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * sizeof(Vertex)), v, GL_STATIC_DRAW);
    GLsizei stride = (GLsizei)sizeof(Vertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(uintptr_t)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(uintptr_t)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(uintptr_t)offsetof(Vertex, color));
    glBindVertexArray(0);
    return m;
}

void renderer_free_mesh(Mesh *m) {
    if (m->vbo) {
        glDeleteBuffers(1, &m->vbo);
    }
    if (m->vao) {
        glDeleteVertexArrays(1, &m->vao);
    }
    *m = (Mesh){0};
}

void renderer_begin(Renderer *r, int width, int height, const float view_proj[16]) {
    memcpy(r->view_proj, view_proj, sizeof r->view_proj);
    glViewport(0, 0, width, height);
    glClearColor(0.55f, 0.75f, 0.95f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
}

void renderer_draw(Renderer *r, const Mesh *m, const float model[16], const float tint[4]) {
    float mvp[16];
    mat4_mul(mvp, r->view_proj, model);
    bool transparent = tint[3] < 0.999f;
    if (transparent) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    glUseProgram(r->lit_prog);
    glUniformMatrix4fv(r->lit_mvp, 1, GL_FALSE, mvp);
    glUniformMatrix4fv(r->lit_model, 1, GL_FALSE, model);
    glUniform3f(r->lit_sun, -0.40f, -0.82f, -0.41f);
    glUniform4f(r->lit_tint, tint[0], tint[1], tint[2], tint[3]);
    glBindVertexArray(m->vao);
    glDrawArrays(GL_TRIANGLES, 0, m->count);
    glBindVertexArray(0);
    if (transparent) {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }
}

void renderer_draw_line_strip(Renderer *r, const float *xyz, int count, const float color[4]) {
    if (count < 2) {
        return;
    }
    glUseProgram(r->line_prog);
    glUniformMatrix4fv(r->line_mvp, 1, GL_FALSE, r->view_proj);
    glUniform4f(r->line_color, color[0], color[1], color[2], color[3]);
    glBindVertexArray(r->line_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->line_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * 3u * sizeof(float)), xyz, GL_STREAM_DRAW);
    glDrawArrays(GL_LINE_STRIP, 0, count);
    glBindVertexArray(0);
}
```

- [ ] **Step 5: Write `src/render/meshgen.h` and `src/render/meshgen.c`**

`src/render/meshgen.h`:

```c
#ifndef TREB_RENDER_MESHGEN_H
#define TREB_RENDER_MESHGEN_H

#include "render/renderer.h"
#include "world/island.h"

/* All functions return malloc'd vertex arrays (flat-shaded triangles); caller frees. */
Vertex *meshgen_cube(int *count);                        /* [-1,1]^3, white */
Vertex *meshgen_cylinder(int sides, int *count);         /* axis y, radius 1, y in [-1,1], white */
Vertex *meshgen_sphere(int slices, int stacks, int *count); /* radius 1, white */
Vertex *meshgen_terrain(const Island *is, int *count);   /* colored by height band */
Vertex *meshgen_water(float half_size, float y, int *count);

#endif
```

`src/render/meshgen.c`:

```c
#include "render/meshgen.h"

#include <math.h>
#include <stdlib.h>

typedef enum FaceRule { FACE_OUTWARD, FACE_UP } FaceRule;

static const b3Vec3 WHITE = {1.0f, 1.0f, 1.0f};

static b3Vec3 safe_normalize(b3Vec3 v) {
    float len = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-8f) {
        return (b3Vec3){0.0f, 1.0f, 0.0f};
    }
    return (b3Vec3){v.x / len, v.y / len, v.z / len};
}

static void push_tri(Vertex *out, int *n, b3Vec3 a, b3Vec3 b, b3Vec3 c, b3Vec3 color, FaceRule rule) {
    b3Vec3 nrm = safe_normalize(b3Cross(b3Sub(b, a), b3Sub(c, a)));
    if (rule == FACE_OUTWARD) {
        b3Vec3 centroid = {(a.x + b.x + c.x) / 3.0f, (a.y + b.y + c.y) / 3.0f, (a.z + b.z + c.z) / 3.0f};
        if (b3Dot(nrm, centroid) < 0.0f) {
            nrm = b3Neg(nrm);
        }
    } else if (nrm.y < 0.0f) {
        nrm = b3Neg(nrm);
    }
    b3Vec3 pts[3] = {a, b, c};
    for (int i = 0; i < 3; ++i) {
        Vertex *v = &out[(*n)++];
        v->pos[0] = pts[i].x;
        v->pos[1] = pts[i].y;
        v->pos[2] = pts[i].z;
        v->normal[0] = nrm.x;
        v->normal[1] = nrm.y;
        v->normal[2] = nrm.z;
        v->color[0] = color.x;
        v->color[1] = color.y;
        v->color[2] = color.z;
    }
}

static void push_quad(Vertex *out, int *n, b3Vec3 a, b3Vec3 b, b3Vec3 c, b3Vec3 d, b3Vec3 color, FaceRule rule) {
    push_tri(out, n, a, b, c, color, rule);
    push_tri(out, n, a, c, d, color, rule);
}

Vertex *meshgen_cube(int *count) {
    static const float UV[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    Vertex *v = malloc(36 * sizeof *v);
    int n = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (int si = 0; si < 2; ++si) {
            b3Vec3 c[4];
            for (int k = 0; k < 4; ++k) {
                float p[3];
                p[axis] = si ? 1.0f : -1.0f;
                p[(axis + 1) % 3] = UV[k][0];
                p[(axis + 2) % 3] = UV[k][1];
                c[k] = (b3Vec3){p[0], p[1], p[2]};
            }
            push_quad(v, &n, c[0], c[1], c[2], c[3], WHITE, FACE_OUTWARD);
        }
    }
    *count = n;
    return v;
}

Vertex *meshgen_cylinder(int sides, int *count) {
    Vertex *v = malloc((size_t)(12 * sides) * sizeof *v);
    int n = 0;
    b3Vec3 top = {0.0f, 1.0f, 0.0f};
    b3Vec3 bottom = {0.0f, -1.0f, 0.0f};
    for (int k = 0; k < sides; ++k) {
        float a0 = 2.0f * B3_PI * (float)k / (float)sides;
        float a1 = 2.0f * B3_PI * (float)(k + 1) / (float)sides;
        b3Vec3 b0 = {cosf(a0), -1.0f, sinf(a0)};
        b3Vec3 b1 = {cosf(a1), -1.0f, sinf(a1)};
        b3Vec3 t0 = {cosf(a0), 1.0f, sinf(a0)};
        b3Vec3 t1 = {cosf(a1), 1.0f, sinf(a1)};
        push_quad(v, &n, b0, b1, t1, t0, WHITE, FACE_OUTWARD);
        push_tri(v, &n, top, t0, t1, WHITE, FACE_OUTWARD);
        push_tri(v, &n, bottom, b1, b0, WHITE, FACE_OUTWARD);
    }
    *count = n;
    return v;
}

static b3Vec3 sphere_point(float theta, float phi) {
    return (b3Vec3){sinf(theta) * cosf(phi), cosf(theta), sinf(theta) * sinf(phi)};
}

Vertex *meshgen_sphere(int slices, int stacks, int *count) {
    Vertex *v = malloc((size_t)(6 * slices * stacks) * sizeof *v);
    int n = 0;
    for (int i = 0; i < stacks; ++i) {
        float th0 = B3_PI * (float)i / (float)stacks;
        float th1 = B3_PI * (float)(i + 1) / (float)stacks;
        for (int j = 0; j < slices; ++j) {
            float ph0 = 2.0f * B3_PI * (float)j / (float)slices;
            float ph1 = 2.0f * B3_PI * (float)(j + 1) / (float)slices;
            b3Vec3 a = sphere_point(th0, ph0);
            b3Vec3 b = sphere_point(th0, ph1);
            b3Vec3 c = sphere_point(th1, ph1);
            b3Vec3 d = sphere_point(th1, ph0);
            if (i == 0) {
                push_tri(v, &n, a, c, d, WHITE, FACE_OUTWARD);
            } else if (i == stacks - 1) {
                push_tri(v, &n, a, b, c, WHITE, FACE_OUTWARD);
            } else {
                push_quad(v, &n, a, b, c, d, WHITE, FACE_OUTWARD);
            }
        }
    }
    *count = n;
    return v;
}

static b3Vec3 band_color(float h) {
    if (h < 0.0f) {
        return (b3Vec3){0.70f, 0.65f, 0.45f}; /* seabed */
    }
    if (h < 1.5f) {
        return (b3Vec3){0.86f, 0.80f, 0.55f}; /* sand */
    }
    if (h < 16.0f) {
        return (b3Vec3){0.35f, 0.60f, 0.25f}; /* grass */
    }
    if (h < 30.0f) {
        return (b3Vec3){0.50f, 0.47f, 0.43f}; /* rock */
    }
    return (b3Vec3){0.95f, 0.95f, 0.97f}; /* snow */
}

Vertex *meshgen_terrain(const Island *is, int *count) {
    int g = is->params.grid_n;
    Vertex *v = malloc((size_t)(g - 1) * (size_t)(g - 1) * 6u * sizeof *v);
    int n = 0;
    for (int z = 0; z < g - 1; ++z) {
        for (int x = 0; x < g - 1; ++x) {
            b3Vec3 p00 = island_grid_pos(is, x, z);
            b3Vec3 p10 = island_grid_pos(is, x + 1, z);
            b3Vec3 p01 = island_grid_pos(is, x, z + 1);
            b3Vec3 p11 = island_grid_pos(is, x + 1, z + 1);
            push_tri(v, &n, p00, p10, p11, band_color((p00.y + p10.y + p11.y) / 3.0f), FACE_UP);
            push_tri(v, &n, p00, p11, p01, band_color((p00.y + p11.y + p01.y) / 3.0f), FACE_UP);
        }
    }
    *count = n;
    return v;
}

Vertex *meshgen_water(float half_size, float y, int *count) {
    Vertex *v = malloc(6 * sizeof *v);
    int n = 0;
    b3Vec3 a = {-half_size, y, -half_size};
    b3Vec3 b = {half_size, y, -half_size};
    b3Vec3 c = {half_size, y, half_size};
    b3Vec3 d = {-half_size, y, half_size};
    push_quad(v, &n, a, b, c, d, WHITE, FACE_UP);
    *count = n;
    return v;
}
```

- [ ] **Step 6: Write `src/render/camera.h` and `src/render/camera.c`**

`src/render/camera.h`:

```c
#ifndef TREB_RENDER_CAMERA_H
#define TREB_RENDER_CAMERA_H

#include <box3d/math_functions.h>
#include <stdbool.h>

typedef struct ChaseCamera {
    b3Vec3 eye;
    b3Vec3 target;
    float yaw_offset; /* user orbit around the focus, radians */
    float pitch;      /* radians above horizontal */
    float distance;   /* meters */
    bool snapped;     /* false: jump to the desired pose on next update */
} ChaseCamera;

void camera_init(ChaseCamera *c);
void camera_orbit(ChaseCamera *c, float dx_px, float dy_px);
void camera_zoom(ChaseCamera *c, float wheel);
void camera_update(ChaseCamera *c, b3Vec3 focus, float focus_yaw, float dt);
void camera_view_proj(const ChaseCamera *c, float aspect, float out[16]);

#endif
```

`src/render/camera.c`:

```c
#include "render/camera.h"

#include "render/mat4.h"

#include <math.h>

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static b3Vec3 v3_lerp(b3Vec3 a, b3Vec3 b, float t) {
    return (b3Vec3){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

void camera_init(ChaseCamera *c) {
    *c = (ChaseCamera){.yaw_offset = 0.0f, .pitch = 0.35f, .distance = 22.0f, .snapped = false};
}

void camera_orbit(ChaseCamera *c, float dx_px, float dy_px) {
    c->yaw_offset -= dx_px * 0.005f;
    c->pitch = clampf(c->pitch + dy_px * 0.005f, 0.05f, 1.4f);
}

void camera_zoom(ChaseCamera *c, float wheel) {
    c->distance = clampf(c->distance * powf(0.9f, wheel), 6.0f, 120.0f);
}

void camera_update(ChaseCamera *c, b3Vec3 focus, float focus_yaw, float dt) {
    float a = focus_yaw + c->yaw_offset;
    float cp = cosf(c->pitch);
    b3Vec3 offset = {-sinf(a) * cp * c->distance, sinf(c->pitch) * c->distance, -cosf(a) * cp * c->distance};
    b3Vec3 desired_eye = b3Add(focus, offset);
    b3Vec3 desired_target = b3Add(focus, (b3Vec3){0.0f, 2.0f, 0.0f});
    if (!c->snapped) {
        c->eye = desired_eye;
        c->target = desired_target;
        c->snapped = true;
        return;
    }
    c->eye = v3_lerp(c->eye, desired_eye, 1.0f - expf(-6.0f * dt));
    c->target = v3_lerp(c->target, desired_target, 1.0f - expf(-10.0f * dt));
}

void camera_view_proj(const ChaseCamera *c, float aspect, float out[16]) {
    float view[16];
    float proj[16];
    mat4_look_at(view, c->eye, c->target, (b3Vec3){0.0f, 1.0f, 0.0f});
    mat4_perspective(proj, 0.9f, aspect, 0.5f, 3000.0f);
    mat4_mul(out, proj, view);
}
```

- [ ] **Step 7: Write `src/app.h`, `src/main.c`, and the render-only `src/app.c`**

`src/app.h`:

```c
#ifndef TREB_APP_H
#define TREB_APP_H

#include <stdbool.h>
#include <stdint.h>

typedef struct App App;

App *app_create(uint32_t seed); /* NULL on failure (reason printed to stderr) */
bool app_frame(App *app);       /* false when the user quits */
void app_destroy(App *app);

#endif
```

`src/main.c`:

```c
#include "app.h"

#include <stdlib.h>
#include <time.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

static void web_frame(void *arg) {
    app_frame((App *)arg);
}
#endif

int main(int argc, char **argv) {
    uint32_t seed = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : (uint32_t)time(NULL);
    App *app = app_create(seed);
    if (!app) {
        return 1;
    }
#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(web_frame, app, 0, false);
    return 0;
#else
    while (app_frame(app)) {
    }
    app_destroy(app);
    return 0;
#endif
}
```

`src/app.c` (Task 10 replaces this file entirely):

```c
#include "app.h"

#include "physics/physics.h"
#include "render/camera.h"
#include "render/gl.h"
#include "render/mat4.h"
#include "render/meshgen.h"
#include "render/renderer.h"
#include "world/castle.h"
#include "world/island.h"
#include "world/placement.h"
#include "world/trebuchet.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_STEPS_PER_FRAME 5
#define MAX_SEED_ATTEMPTS 16

static const float COLOR_WHITE[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float COLOR_STONE[4] = {0.62f, 0.60f, 0.58f, 1.0f};
static const float COLOR_WOOD[4] = {0.55f, 0.36f, 0.20f, 1.0f};
static const float COLOR_WHEEL[4] = {0.30f, 0.20f, 0.12f, 1.0f};
static const float COLOR_ROCK[4] = {0.40f, 0.40f, 0.42f, 1.0f};
static const float COLOR_WATER[4] = {0.20f, 0.45f, 0.75f, 0.65f};

struct App {
    SDL_Window *window;
    SDL_GLContext gl;
    bool renderer_ready;
    Renderer renderer;
    Mesh cube;
    Mesh cylinder;
    Mesh sphere;
    Mesh water;
    Mesh terrain;
    ChaseCamera camera;
    Island island;
    Physics physics;
    Placement placement;
    Castle castle;
    Trebuchet treb;
    TrebuchetSpec spec;
    uint32_t seed;
    bool world_live;
    float accumulator;
    uint64_t last_ns;
};

static Mesh upload_and_free(Vertex *v, int count) {
    Mesh m = renderer_upload(v, count);
    free(v);
    return m;
}

static void app_free_world(App *a) {
    if (!a->world_live) {
        return;
    }
    physics_shutdown(&a->physics);
    island_free(&a->island);
    renderer_free_mesh(&a->terrain);
    a->world_live = false;
}

static bool app_new_world(App *a, uint32_t seed) {
    app_free_world(a);
    for (int attempt = 0; attempt < MAX_SEED_ATTEMPTS; ++attempt, ++seed) {
        IslandParams ip = island_default_params(seed);
        if (!island_generate(&a->island, &ip)) {
            continue;
        }
        if (!placement_choose(&a->island, seed, &a->placement)) {
            island_free(&a->island);
            continue;
        }
        physics_init(&a->physics);
        TerrainDesc td = island_terrain_desc(&a->island);
        if (!physics_create_terrain(&a->physics, &td)) {
            physics_shutdown(&a->physics);
            island_free(&a->island);
            continue;
        }
        castle_build(&a->castle, &a->physics, seed, a->placement.castle_base);
        trebuchet_build(&a->treb, &a->physics, &a->spec, a->placement.treb_pos, a->placement.treb_yaw,
                        a->island.sea_level - 1.0f);
        int n = 0;
        Vertex *v = meshgen_terrain(&a->island, &n);
        a->terrain = upload_and_free(v, n);
        a->seed = seed;
        a->camera.snapped = false;
        a->accumulator = 0.0f;
        a->world_live = true;
        printf("island seed %u\n", seed);
        return true;
    }
    fprintf(stderr, "failed to generate a playable island after %d seeds\n", MAX_SEED_ATTEMPTS);
    return false;
}

static void draw_part(App *a, const Mesh *m, b3Transform body, b3Transform local, b3Vec3 scale,
                      const float tint[4]) {
    b3Transform xf = b3MulTransforms(body, local);
    float model[16];
    mat4_from_transform(model, xf.p, xf.q, scale);
    renderer_draw(&a->renderer, m, model, tint);
}

static void draw_world(App *a) {
    float model[16];
    mat4_identity(model);
    renderer_draw(&a->renderer, &a->terrain, model, COLOR_WHITE);

    for (int i = 0; i < a->castle.block_count; ++i) {
        const CastleBlock *b = &a->castle.blocks[i];
        draw_part(a, &a->cube, b3Body_GetTransform(b->body), b3Transform_identity, b->half, COLOR_STONE);
    }
    for (int i = 0; i < a->treb.part_count; ++i) {
        const TrebPart *p = &a->treb.parts[i];
        bool wheel = p->kind == TREB_PART_WHEEL;
        draw_part(a, wheel ? &a->cylinder : &a->cube, b3Body_GetTransform(p->body), p->local, p->half,
                  wheel ? COLOR_WHEEL : COLOR_WOOD);
    }
    if (B3_IS_NON_NULL(a->treb.stone)) {
        float r = a->treb.spec.stone_radius;
        draw_part(a, &a->sphere, b3Body_GetTransform(a->treb.stone), b3Transform_identity, (b3Vec3){r, r, r},
                  COLOR_ROCK);
    }
}

static void draw_water(App *a) {
    float model[16];
    mat4_identity(model);
    renderer_draw(&a->renderer, &a->water, model, COLOR_WATER);
}

App *app_create(uint32_t seed) {
    App *a = calloc(1, sizeof *a);
    if (!a) {
        return NULL;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        free(a);
        return NULL;
    }
#ifdef __EMSCRIPTEN__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    a->window = SDL_CreateWindow("Trebuchet", 1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!a->window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        app_destroy(a);
        return NULL;
    }
    a->gl = SDL_GL_CreateContext(a->window);
    if (!a->gl) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        app_destroy(a);
        return NULL;
    }
    SDL_GL_MakeCurrent(a->window, a->gl);
    SDL_GL_SetSwapInterval(1);
    if (!gl_load() || !renderer_init(&a->renderer)) {
        app_destroy(a);
        return NULL;
    }
    a->renderer_ready = true;

    int n = 0;
    Vertex *v = meshgen_cube(&n);
    a->cube = upload_and_free(v, n);
    v = meshgen_cylinder(16, &n);
    a->cylinder = upload_and_free(v, n);
    v = meshgen_sphere(12, 8, &n);
    a->sphere = upload_and_free(v, n);
    v = meshgen_water(4000.0f, 0.0f, &n);
    a->water = upload_and_free(v, n);

    camera_init(&a->camera);
    a->spec = trebuchet_default_spec();
    if (!app_new_world(a, seed)) {
        app_destroy(a);
        return NULL;
    }
    a->last_ns = SDL_GetTicksNS();
    return a;
}

void app_destroy(App *a) {
    if (!a) {
        return;
    }
    if (a->renderer_ready) {
        app_free_world(a);
        renderer_free_mesh(&a->cube);
        renderer_free_mesh(&a->cylinder);
        renderer_free_mesh(&a->sphere);
        renderer_free_mesh(&a->water);
        renderer_shutdown(&a->renderer);
    } else if (a->world_live) {
        physics_shutdown(&a->physics);
        island_free(&a->island);
    }
    if (a->gl) {
        SDL_GL_DestroyContext(a->gl);
    }
    if (a->window) {
        SDL_DestroyWindow(a->window);
    }
    SDL_Quit();
    free(a);
}

bool app_frame(App *a) {
    SDL_Event e;
    bool quit = false;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) {
            quit = true;
        }
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) {
            quit = true;
        }
    }
    if (quit) {
        return false;
    }

    uint64_t now = SDL_GetTicksNS();
    float dt = (float)((double)(now - a->last_ns) * 1e-9);
    a->last_ns = now;
    if (dt > 0.1f) {
        dt = 0.1f;
    }

    a->accumulator += dt;
    int steps = 0;
    TrebuchetInput idle = {.brace = true};
    while (a->accumulator >= PHYSICS_DT && steps < MAX_STEPS_PER_FRAME) {
        trebuchet_apply_input(&a->treb, &idle, PHYSICS_DT);
        physics_step(&a->physics, PHYSICS_DT);
        trebuchet_update(&a->treb, PHYSICS_DT);
        a->accumulator -= PHYSICS_DT;
        ++steps;
    }
    if (steps == MAX_STEPS_PER_FRAME) {
        a->accumulator = 0.0f;
    }

    int w = 0;
    int h = 0;
    SDL_GetWindowSizeInPixels(a->window, &w, &h);
    if (h < 1) {
        h = 1;
    }
    camera_update(&a->camera, b3Body_GetPosition(a->treb.chassis), trebuchet_yaw(&a->treb), dt);
    float vp[16];
    camera_view_proj(&a->camera, (float)w / (float)h, vp);
    renderer_begin(&a->renderer, w, h, vp);
    draw_world(a);
    draw_water(a);
    SDL_GL_SwapWindow(a->window);
    return true;
}
```

- [ ] **Step 8: Build and run**

Run: `cmake -B build && cmake --build build -j 2>&1 | grep -E "warning|error" ; ./build/trebuchet 7`
Expected: no warnings from `src/`. A window opens showing:
- the island colored sand, grass, rock and snow, inside translucent water;
- a gray castle block on a flat pad on the high ground;
- a brown trebuchet with four dark wheels resting on the terrain, seen from behind, with the arm cocked back.

Escape closes it. Run `ctest --test-dir build` and confirm the unit tests still pass.

If you can't look at a display, take a screenshot with `grim` or `import -window root` while the game runs, then view the image. If the terrain renders inside out or black, check the face normals in `meshgen.c`. If the trebuchet floats or sinks, the wheel cylinder `local` transform and the renderer cylinder axis disagree.

- [ ] **Step 9: Commit**

```bash
git add CMakeLists.txt src/render src/app.h src/app.c src/main.c
git commit -m "feat: SDL3/GL renderer showing island, castle and trebuchet with chase camera"
```

---

### Task 10: Gameplay integration — input, HUD, match loop, aiming arc

**Files:**
- Create: `src/platform/input.h`, `src/platform/input.c`, `src/ui/hud.h`, `src/ui/hud.cpp`
- Replace: `src/app.c`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Consumes: everything above.
- Produces:
  - `InputState` with `input_begin_frame(InputState*)` and `input_handle_event(InputState*, const SDL_Event*, bool ui_mouse, bool ui_keyboard)`
  - HUD C API: `hud_init(SDL_Window*, SDL_GLContext, const char *glsl_version)`, `hud_shutdown()`, `hud_process_event(const SDL_Event*)`, `hud_wants_mouse()`, `hud_wants_keyboard()`, `hud_frame(const HudModel*, HudDebug*)`

- [ ] **Step 1: Add the ImGui library and the new sources to `CMakeLists.txt`**

Inside `if(TREB_BUILD_GAME)`, after the `treb_sdl` block and before `add_executable(trebuchet`:

```cmake
    set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/cimgui/imgui)
    add_library(treb_imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
        ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    )
    target_include_directories(treb_imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
    target_compile_definitions(treb_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS=1)
    if(EMSCRIPTEN)
        target_compile_definitions(treb_imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
    endif()
    target_link_libraries(treb_imgui PUBLIC treb_sdl)
```

Add `src/platform/input.c` and `src/ui/hud.cpp` to `add_executable(trebuchet ...)`, and link `treb_imgui`:

```cmake
    target_link_libraries(trebuchet PRIVATE treb_core treb_imgui treb_sdl)
```

- [ ] **Step 2: Write `src/platform/input.h` and `src/platform/input.c`**

`src/platform/input.h`:

```c
#ifndef TREB_PLATFORM_INPUT_H
#define TREB_PLATFORM_INPUT_H

#include <SDL3/SDL.h>
#include <stdbool.h>

typedef struct InputState {
    bool key_w, key_a, key_s, key_d; /* held */
    bool space_pressed;              /* edges, cleared each frame */
    bool r_pressed;
    bool f1_pressed;
    bool lmb_down; /* held */
    bool rmb_down;
    float mouse_dx, mouse_dy; /* per frame */
    float wheel;              /* per frame */
    bool quit;
} InputState;

void input_begin_frame(InputState *in);
/* ui_mouse / ui_keyboard: ImGui wants that device; presses are ignored, releases still apply. */
void input_handle_event(InputState *in, const SDL_Event *e, bool ui_mouse, bool ui_keyboard);

#endif
```

`src/platform/input.c`:

```c
#include "platform/input.h"

void input_begin_frame(InputState *in) {
    in->space_pressed = false;
    in->r_pressed = false;
    in->f1_pressed = false;
    in->mouse_dx = 0.0f;
    in->mouse_dy = 0.0f;
    in->wheel = 0.0f;
}

static void handle_key(InputState *in, SDL_Scancode sc, bool down, bool repeat) {
    switch (sc) {
    case SDL_SCANCODE_W:
        in->key_w = down;
        break;
    case SDL_SCANCODE_A:
        in->key_a = down;
        break;
    case SDL_SCANCODE_S:
        in->key_s = down;
        break;
    case SDL_SCANCODE_D:
        in->key_d = down;
        break;
    case SDL_SCANCODE_SPACE:
        in->space_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_R:
        in->r_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_F1:
        in->f1_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_ESCAPE:
        in->quit |= down;
        break;
    default:
        break;
    }
}

void input_handle_event(InputState *in, const SDL_Event *e, bool ui_mouse, bool ui_keyboard) {
    switch (e->type) {
    case SDL_EVENT_QUIT:
        in->quit = true;
        break;
    case SDL_EVENT_KEY_DOWN:
        if (!ui_keyboard) {
            handle_key(in, e->key.scancode, true, e->key.repeat);
        }
        break;
    case SDL_EVENT_KEY_UP:
        handle_key(in, e->key.scancode, false, false);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (!ui_mouse) {
            in->lmb_down |= e->button.button == SDL_BUTTON_LEFT;
            in->rmb_down |= e->button.button == SDL_BUTTON_RIGHT;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.button == SDL_BUTTON_LEFT) {
            in->lmb_down = false;
        }
        if (e->button.button == SDL_BUTTON_RIGHT) {
            in->rmb_down = false;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        in->mouse_dx += e->motion.xrel;
        in->mouse_dy += e->motion.yrel;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!ui_mouse) {
            in->wheel += e->wheel.y;
        }
        break;
    default:
        break;
    }
}
```

- [ ] **Step 3: Write `src/ui/hud.h` and `src/ui/hud.cpp`**

`src/ui/hud.h`:

```c
#ifndef TREB_UI_HUD_H
#define TREB_UI_HUD_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

/* The core headers have no extern "C" guards; wrap them so hud.cpp links against the C symbols. */
#ifdef __cplusplus
extern "C" {
#endif

#include "world/match.h"
#include "world/trebuchet.h"

typedef struct HudModel {
    MatchState state;
    LoseReason lose_reason;
    int ammo; /* unloaded + loaded */
    uint32_t seed;
    float distance_m;
    float power;
    bool charging;
    float release_angle_deg;
} HudModel;

typedef struct HudDebug {
    bool show;
    float time_scale;
    int seed_input;
    bool regenerate;    /* set by the panel; the app clears it after acting */
    TrebuchetSpec spec; /* applied on the next island */
} HudDebug;

bool hud_init(SDL_Window *window, SDL_GLContext gl, const char *glsl_version);
void hud_shutdown(void);
void hud_process_event(const SDL_Event *e);
bool hud_wants_mouse(void);
bool hud_wants_keyboard(void);
void hud_frame(const HudModel *m, HudDebug *debug);

#ifdef __cplusplus
}
#endif

#endif
```

`src/ui/hud.cpp`:

```cpp
#include "ui/hud.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

extern "C" {

bool hud_init(SDL_Window *window, SDL_GLContext gl, const char *glsl_version) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    return ImGui_ImplSDL3_InitForOpenGL(window, gl) && ImGui_ImplOpenGL3_Init(glsl_version);
}

void hud_shutdown(void) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void hud_process_event(const SDL_Event *e) {
    ImGui_ImplSDL3_ProcessEvent(e);
}

bool hud_wants_mouse(void) {
    return ImGui::GetIO().WantCaptureMouse;
}

bool hud_wants_keyboard(void) {
    return ImGui::GetIO().WantCaptureKeyboard;
}

static void status_window(const HudModel *m) {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoNav;
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("status", nullptr, flags)) {
        ImGui::Text("%s", match_state_name(m->state));
        ImGui::Text("Stones: %d", m->ammo);
        ImGui::Text("Castle: %.0f m", static_cast<double>(m->distance_m));
        ImGui::Text("Island seed: %u", m->seed);
        if (m->state == MATCH_AIMING || m->state == MATCH_FIRING) {
            ImGui::Separator();
            ImGui::Text("Release angle: %.0f deg (W/S)", static_cast<double>(m->release_angle_deg));
            ImGui::ProgressBar(m->power, ImVec2(180.0f, 0.0f), m->charging ? "Power" : "Hold LMB");
        } else if (m->state == MATCH_DRIVING) {
            ImGui::TextDisabled("WASD drive, Space brace");
        }
    }
    ImGui::End();
}

static void result_overlay(const HudModel *m) {
    if (m->state != MATCH_WON && m->state != MATCH_LOST) {
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.35f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.75f);
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("result", nullptr, flags)) {
        if (m->state == MATCH_WON) {
            ImGui::Text("Castle destroyed!");
            ImGui::Text("Press R to sail to the next island");
        } else {
            ImGui::Text(m->lose_reason == LOSE_SUNK ? "Your trebuchet sank." : "Out of stones.");
            ImGui::Text("Press R to retry this island");
        }
    }
    ImGui::End();
}

static void debug_window(HudDebug *d) {
    if (!d->show) {
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(12.0f, 220.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Debug (F1)", &d->show)) {
        ImGui::SliderFloat("Time scale", &d->time_scale, 0.1f, 2.0f);
        ImGui::InputInt("Seed", &d->seed_input);
        if (ImGui::Button("Regenerate island")) {
            d->regenerate = true;
        }
        ImGui::SeparatorText("Trebuchet spec (next island)");
        ImGui::SliderFloat("Arm length", &d->spec.arm_length, 4.0f, 14.0f);
        ImGui::SliderFloat("Motor torque", &d->spec.motor_torque, 40000.0f, 400000.0f, "%.0f");
        ImGui::SliderFloat("Max arm speed", &d->spec.max_arm_speed, 2.0f, 12.0f);
        ImGui::SliderFloat("Stone radius", &d->spec.stone_radius, 0.1f, 0.6f);
        ImGui::SliderFloat("Stone density", &d->spec.stone_density, 500.0f, 8000.0f, "%.0f");
        ImGui::SliderInt("Ammo", &d->spec.ammo, 1, 30);
    }
    ImGui::End();
}

void hud_frame(const HudModel *m, HudDebug *debug) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    status_window(m);
    result_overlay(m);
    debug_window(debug);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // extern "C"
```

If the pinned imgui predates `ImGui::SeparatorText`, replace it with `ImGui::Separator(); ImGui::Text("Trebuchet spec (next island)");`.

- [ ] **Step 4: Replace `src/app.c` with the gameplay version**

```c
#include "app.h"

#include "physics/physics.h"
#include "platform/input.h"
#include "render/camera.h"
#include "render/gl.h"
#include "render/mat4.h"
#include "render/meshgen.h"
#include "render/renderer.h"
#include "ui/hud.h"
#include "world/castle.h"
#include "world/island.h"
#include "world/match.h"
#include "world/placement.h"
#include "world/trebuchet.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_STEPS_PER_FRAME 5
#define MAX_SEED_ATTEMPTS 16
#define ARC_MAX_POINTS 160

static const float AIM_ANGLE_RATE = 0.6f; /* rad/s while W/S held */
static const float POWER_CHARGE_SECONDS = 1.5f;
static const float ARC_STEP = 0.05f; /* s */

static const float COLOR_WHITE[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float COLOR_STONE[4] = {0.62f, 0.60f, 0.58f, 1.0f};
static const float COLOR_WOOD[4] = {0.55f, 0.36f, 0.20f, 1.0f};
static const float COLOR_WHEEL[4] = {0.30f, 0.20f, 0.12f, 1.0f};
static const float COLOR_ROCK[4] = {0.40f, 0.40f, 0.42f, 1.0f};
static const float COLOR_WATER[4] = {0.20f, 0.45f, 0.75f, 0.65f};
static const float COLOR_ARC[4] = {1.0f, 0.85f, 0.2f, 1.0f};

struct App {
    SDL_Window *window;
    SDL_GLContext gl;
    bool renderer_ready;
    bool hud_ready;
    Renderer renderer;
    Mesh cube;
    Mesh cylinder;
    Mesh sphere;
    Mesh water;
    Mesh terrain;
    ChaseCamera camera;
    InputState input;
    HudDebug debug;
    Island island;
    Physics physics;
    Placement placement;
    Castle castle;
    Trebuchet treb;
    Match match;
    bool world_live;
    float accumulator;
    float power;
    bool charging;
    uint64_t last_ns;
};

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float key_axis(bool pos, bool neg) {
    return (pos ? 1.0f : 0.0f) - (neg ? 1.0f : 0.0f);
}

static Mesh upload_and_free(Vertex *v, int count) {
    Mesh m = renderer_upload(v, count);
    free(v);
    return m;
}

static void app_free_world(App *a) {
    if (!a->world_live) {
        return;
    }
    physics_shutdown(&a->physics);
    island_free(&a->island);
    renderer_free_mesh(&a->terrain);
    a->world_live = false;
}

static bool app_new_match(App *a, uint32_t seed) {
    app_free_world(a);
    for (int attempt = 0; attempt < MAX_SEED_ATTEMPTS; ++attempt, ++seed) {
        IslandParams ip = island_default_params(seed);
        if (!island_generate(&a->island, &ip)) {
            continue;
        }
        if (!placement_choose(&a->island, seed, &a->placement)) {
            island_free(&a->island);
            continue;
        }
        physics_init(&a->physics);
        TerrainDesc td = island_terrain_desc(&a->island);
        if (!physics_create_terrain(&a->physics, &td)) {
            physics_shutdown(&a->physics);
            island_free(&a->island);
            continue;
        }
        castle_build(&a->castle, &a->physics, seed, a->placement.castle_base);
        trebuchet_build(&a->treb, &a->physics, &a->debug.spec, a->placement.treb_pos, a->placement.treb_yaw,
                        a->island.sea_level - 1.0f);
        match_start(&a->match, seed);
        int n = 0;
        Vertex *v = meshgen_terrain(&a->island, &n);
        a->terrain = upload_and_free(v, n);
        a->debug.seed_input = (int)seed;
        a->camera.snapped = false;
        a->accumulator = 0.0f;
        a->power = 0.0f;
        a->charging = false;
        a->world_live = true;
        return true;
    }
    fprintf(stderr, "failed to generate a playable island after %d seeds\n", MAX_SEED_ATTEMPTS);
    return false;
}

static void update_world(App *a, float dt) {
    const InputState *in = &a->input;
    MatchState s = a->match.state;
    if ((s == MATCH_WON || s == MATCH_LOST) && in->r_pressed) {
        app_new_match(a, match_next_seed(&a->match));
        return;
    }

    MatchInput mi = {0};
    bool steerable = s == MATCH_DRIVING || s == MATCH_AIMING;
    mi.brace_toggled = steerable && in->space_pressed;
    bool next_driving = steerable && ((s == MATCH_DRIVING) != mi.brace_toggled);
    bool next_aiming = s == MATCH_AIMING ? !mi.brace_toggled : (s == MATCH_DRIVING && mi.brace_toggled);

    float fwd = key_axis(in->key_w, in->key_s);
    float side = key_axis(in->key_a, in->key_d);
    TrebuchetInput ti = {.brace = !next_driving};
    if (next_driving) {
        ti.throttle = fwd;
        ti.steer = side;
        a->charging = false;
        a->power = 0.0f;
    } else if (next_aiming) {
        a->treb.release_angle =
            clampf(a->treb.release_angle + fwd * AIM_ANGLE_RATE * dt, TREB_RELEASE_MIN, TREB_RELEASE_MAX);
        ti.aim_yaw_nudge = side;
        if (in->lmb_down) {
            a->charging = true;
            a->power = fminf(a->power + dt / POWER_CHARGE_SECONDS, 1.0f);
        } else if (a->charging) {
            mi.fire_pressed = trebuchet_fire(&a->treb, a->power);
            a->charging = false;
            a->power = 0.0f;
        }
    }

    a->accumulator += dt;
    int steps = 0;
    while (a->accumulator >= PHYSICS_DT && steps < MAX_STEPS_PER_FRAME) {
        trebuchet_apply_input(&a->treb, &ti, PHYSICS_DT);
        physics_step(&a->physics, PHYSICS_DT);
        trebuchet_update(&a->treb, PHYSICS_DT);
        mi.stone_released |= a->treb.just_released;
        mi.castle_toppled |= castle_is_toppled(&a->castle);
        a->accumulator -= PHYSICS_DT;
        ++steps;
    }
    if (steps == MAX_STEPS_PER_FRAME) {
        a->accumulator = 0.0f;
    }

    mi.stone_active = a->treb.stone_in_flight;
    mi.ammo_left = a->treb.ammo + (a->treb.stone_loaded ? 1 : 0);
    mi.trebuchet_sunk = trebuchet_is_sunk(&a->treb);
    match_update(&a->match, &mi, dt);

    if (a->match.state == MATCH_DRIVING || a->match.state == MATCH_AIMING) {
        trebuchet_load_stone(&a->treb); /* no-op unless cocked, empty and ammo left */
    }
}

static void draw_part(App *a, const Mesh *m, b3Transform body, b3Transform local, b3Vec3 scale,
                      const float tint[4]) {
    b3Transform xf = b3MulTransforms(body, local);
    float model[16];
    mat4_from_transform(model, xf.p, xf.q, scale);
    renderer_draw(&a->renderer, m, model, tint);
}

static void draw_world(App *a) {
    float model[16];
    mat4_identity(model);
    renderer_draw(&a->renderer, &a->terrain, model, COLOR_WHITE);

    for (int i = 0; i < a->castle.block_count; ++i) {
        const CastleBlock *b = &a->castle.blocks[i];
        draw_part(a, &a->cube, b3Body_GetTransform(b->body), b3Transform_identity, b->half, COLOR_STONE);
    }
    for (int i = 0; i < a->treb.part_count; ++i) {
        const TrebPart *p = &a->treb.parts[i];
        bool wheel = p->kind == TREB_PART_WHEEL;
        draw_part(a, wheel ? &a->cylinder : &a->cube, b3Body_GetTransform(p->body), p->local, p->half,
                  wheel ? COLOR_WHEEL : COLOR_WOOD);
    }
    if (B3_IS_NON_NULL(a->treb.stone)) {
        float r = a->treb.spec.stone_radius;
        draw_part(a, &a->sphere, b3Body_GetTransform(a->treb.stone), b3Transform_identity, (b3Vec3){r, r, r},
                  COLOR_ROCK);
    }
}

static void draw_arc(App *a) {
    if (a->match.state != MATCH_AIMING) {
        return;
    }
    float power = a->charging ? fmaxf(a->power, 0.2f) : 1.0f;
    b3Vec3 p0 = trebuchet_predict_release_point(&a->treb);
    b3Vec3 v0 = trebuchet_predict_release_velocity(&a->treb, power);
    float pts[ARC_MAX_POINTS * 3];
    int n = 0;
    for (int i = 0; i < ARC_MAX_POINTS; ++i) {
        float t = (float)i * ARC_STEP;
        b3Vec3 p = {p0.x + v0.x * t, p0.y + v0.y * t - 4.905f * t * t, p0.z + v0.z * t};
        pts[n * 3 + 0] = p.x;
        pts[n * 3 + 1] = p.y;
        pts[n * 3 + 2] = p.z;
        ++n;
        if (i > 0 && (p.y < island_height_at(&a->island, p.x, p.z) || p.y < a->island.sea_level)) {
            break;
        }
    }
    renderer_draw_line_strip(&a->renderer, pts, n, COLOR_ARC);
}

static void draw_water(App *a) {
    float model[16];
    mat4_identity(model);
    renderer_draw(&a->renderer, &a->water, model, COLOR_WATER);
}

static HudModel hud_model(const App *a) {
    b3Vec3 c = b3Body_GetPosition(a->treb.chassis);
    float dx = a->placement.castle_base.x - c.x;
    float dz = a->placement.castle_base.z - c.z;
    return (HudModel){
        .state = a->match.state,
        .lose_reason = a->match.lose_reason,
        .ammo = a->treb.ammo + (a->treb.stone_loaded ? 1 : 0),
        .seed = a->match.seed,
        .distance_m = sqrtf(dx * dx + dz * dz),
        .power = a->power,
        .charging = a->charging,
        .release_angle_deg = a->treb.release_angle * (180.0f / B3_PI),
    };
}

static void render_frame(App *a, float dt) {
    int w = 0;
    int h = 0;
    SDL_GetWindowSizeInPixels(a->window, &w, &h);
    if (h < 1) {
        h = 1;
    }
    if (a->input.rmb_down) {
        camera_orbit(&a->camera, a->input.mouse_dx, a->input.mouse_dy);
    }
    if (a->input.wheel != 0.0f) {
        camera_zoom(&a->camera, a->input.wheel);
    }
    b3Vec3 focus = a->treb.stone_in_flight ? b3Body_GetPosition(a->treb.stone) : b3Body_GetPosition(a->treb.chassis);
    camera_update(&a->camera, focus, trebuchet_yaw(&a->treb), dt);

    float vp[16];
    camera_view_proj(&a->camera, (float)w / (float)h, vp);
    renderer_begin(&a->renderer, w, h, vp);
    draw_world(a);
    draw_arc(a);
    draw_water(a);

    HudModel hm = hud_model(a);
    hud_frame(&hm, &a->debug);
    SDL_GL_SwapWindow(a->window);
}

App *app_create(uint32_t seed) {
    App *a = calloc(1, sizeof *a);
    if (!a) {
        return NULL;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        free(a);
        return NULL;
    }
#ifdef __EMSCRIPTEN__
    const char *glsl_version = "#version 300 es";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    const char *glsl_version = "#version 330 core";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    a->window = SDL_CreateWindow("Trebuchet", 1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!a->window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        app_destroy(a);
        return NULL;
    }
    a->gl = SDL_GL_CreateContext(a->window);
    if (!a->gl) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        app_destroy(a);
        return NULL;
    }
    SDL_GL_MakeCurrent(a->window, a->gl);
    SDL_GL_SetSwapInterval(1);
    if (!gl_load() || !renderer_init(&a->renderer)) {
        app_destroy(a);
        return NULL;
    }
    a->renderer_ready = true;
    if (!hud_init(a->window, a->gl, glsl_version)) {
        fprintf(stderr, "ImGui init failed\n");
        app_destroy(a);
        return NULL;
    }
    a->hud_ready = true;

    int n = 0;
    Vertex *v = meshgen_cube(&n);
    a->cube = upload_and_free(v, n);
    v = meshgen_cylinder(16, &n);
    a->cylinder = upload_and_free(v, n);
    v = meshgen_sphere(12, 8, &n);
    a->sphere = upload_and_free(v, n);
    v = meshgen_water(4000.0f, 0.0f, &n);
    a->water = upload_and_free(v, n);

    camera_init(&a->camera);
    a->debug = (HudDebug){.show = false, .time_scale = 1.0f, .seed_input = (int)seed,
                          .regenerate = false, .spec = trebuchet_default_spec()};
    if (!app_new_match(a, seed)) {
        app_destroy(a);
        return NULL;
    }
    a->last_ns = SDL_GetTicksNS();
    return a;
}

void app_destroy(App *a) {
    if (!a) {
        return;
    }
    if (a->hud_ready) {
        hud_shutdown();
    }
    if (a->renderer_ready) {
        app_free_world(a);
        renderer_free_mesh(&a->cube);
        renderer_free_mesh(&a->cylinder);
        renderer_free_mesh(&a->sphere);
        renderer_free_mesh(&a->water);
        renderer_shutdown(&a->renderer);
    }
    if (a->gl) {
        SDL_GL_DestroyContext(a->gl);
    }
    if (a->window) {
        SDL_DestroyWindow(a->window);
    }
    SDL_Quit();
    free(a);
}

bool app_frame(App *a) {
    input_begin_frame(&a->input);
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        hud_process_event(&e);
        input_handle_event(&a->input, &e, hud_wants_mouse(), hud_wants_keyboard());
    }
    if (a->input.quit) {
        return false;
    }

    uint64_t now = SDL_GetTicksNS();
    float dt = (float)((double)(now - a->last_ns) * 1e-9);
    a->last_ns = now;
    dt = clampf(dt, 0.0f, 0.1f);

    if (a->input.f1_pressed) {
        a->debug.show = !a->debug.show;
    }
    if (a->debug.regenerate) {
        a->debug.regenerate = false;
        app_new_match(a, (uint32_t)a->debug.seed_input);
    }
    if (a->world_live) {
        update_world(a, dt * a->debug.time_scale);
        render_frame(a, dt);
    }
    return true;
}
```

- [ ] **Step 5: Build with no warnings, then run the unit tests**

Run: `cmake -B build && cmake --build build -j 2>&1 | grep -E "src/.*(warning|error)"; ctest --test-dir build`
Expected: no lines from the grep, and all unit tests pass.

- [ ] **Step 6: Playtest the full loop on seed 7**

Run: `./build/trebuchet 7`

Check each behavior. Screenshots help confirm visual items.
1. The HUD shows "Driving", "Stones: 10", the castle distance and the seed.
2. W/S drive forward and back, A/D steer, and the camera follows smoothly. Right-drag orbits and the wheel zooms.
3. Space shows "Aiming" and the yellow predicted arc. W/S raise and lower the arc. A/D rotate the rig.
4. Holding the left mouse button fills the power bar. Releasing it swings the arm and throws the stone, and the camera follows the stone. When it lands, the state returns to "Aiming" with "Stones: 9" and a new stone appears on the arm.
5. Drive within range, brace, and hit the castle. It topples, "Castle destroyed!" appears, and R loads a new island with the seed + 1.
6. F1 opens the debug panel. Time scale 0.3 gives slow motion, and "Regenerate island" with a typed seed works.
7. Drive into the sea. The state shows "Defeat" (sank), and R retries the same seed.

Note any behavior that doesn't match and fix it before committing. Likely culprits:
- The arc points the wrong way: sign conventions in `trebuchet_predict_*`.
- Steering is inverted on screen: swap `key_a`/`key_d` in `key_axis(...)` only if the tests in Task 3 still pass.

- [ ] **Step 7: Commit**

```bash
git add CMakeLists.txt src/platform src/ui src/app.c
git commit -m "feat: playable loop with input, ImGui HUD, aiming arc and match flow"
```

---

### Task 11: Web build (Emscripten / WebGL2)

**Files:**
- Create: `web/shell.html`
- Modify: `README.md` (create it), and fix anything the web build exposes

**Interfaces:**
- Consumes: the `CMakeLists.txt` Emscripten branches from Tasks 9 and 10.

- [ ] **Step 1: Write `web/shell.html`**

```html
<!doctype html>
<html lang="en-us">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>Trebuchet</title>
  <style>
    html, body { margin: 0; padding: 0; width: 100%; height: 100%; overflow: hidden; background: #18181c; }
    canvas#canvas { display: block; width: 100vw; height: 100vh; border: 0 none; outline: none; }
  </style>
</head>
<body>
  <canvas id="canvas" tabindex="-1" oncontextmenu="event.preventDefault()"></canvas>
  <script type="text/javascript">
    var Module = {
      canvas: document.getElementById('canvas'),
      print: function (text) { console.log(text); },
      printErr: function (text) { console.error(text); },
    };
  </script>
  {{{ SCRIPT }}}
</body>
</html>
```

- [ ] **Step 2: Configure and build for the web**

```bash
source /home/quincy/tools/emsdk/emsdk_env.sh
emcmake cmake -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web -j
```

Expected: `build-web/trebuchet.html`, `.js` and `.wasm` are produced.

Known fixes if the build fails:
- **Box3D `-msse2` error:** set `-DBOX3D_DISABLE_SIMD=ON` for the web configure only.
- **Undefined `pthread_*` at link:** add `target_link_options(trebuchet PRIVATE "-sUSE_PTHREADS=0")`. Box3D's timer only creates threads when workers are requested, and we never request them.
- **ImGui backend includes desktop GL:** confirm `IMGUI_IMPL_OPENGL_ES3` is defined on `treb_imgui`.

- [ ] **Step 3: Run it in a browser**

```bash
cd build-web && python -m http.server 8080
```

Open `http://localhost:8080/trebuchet.html`. Expected: the same game as native. Repeat checks 1–5 from Task 10, Step 6. Check the browser console for GL errors. A blank canvas with a shader compile error in the console usually means a GLSL 330 feature that isn't valid in 300 es; fix the shader text in `renderer.c` so it suits both.

- [ ] **Step 4: Write `README.md`**

````markdown
# Trebuchet

Drive a physics-simulated trebuchet across a procedurally generated island
(libmapgenq) and knock down the castle (Box3D). Win → next island.

## Setup

```sh
git submodule update --init external/libmapgenq external/box3d external/cimgui external/Unity
git -C external/cimgui submodule update --init imgui
```

(Do not init libmapgenq's own submodules; they are only needed for its demos.)

## Native build (Linux, needs SDL3 + OpenGL 3.3)

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/trebuchet [seed]
```

## Web build (Emscripten, WebGL2)

```sh
source ~/tools/emsdk/emsdk_env.sh
emcmake cmake -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web -j
(cd build-web && python -m http.server 8080)   # open /trebuchet.html
```

## Controls

| Input | Driving | Aiming |
|-------|---------|--------|
| W/S | throttle | release angle |
| A/D | steer | rotate rig |
| Space | brace → aim | unbrace → drive |
| LMB hold/release | — | charge / fire |
| RMB drag, wheel | orbit, zoom | orbit, zoom |
| R | next island (won) / retry (lost) | |
| F1 | debug panel | |

## Layout

- `src/core`, `src/physics`, `src/world`: `treb_core`, headless and unit-tested
- `src/render`, `src/platform`, `src/ui`, `src/app.c`: game executable
- `docs/superpowers/specs`, `docs/superpowers/plans`: design and plan
````

- [ ] **Step 5: Commit**

```bash
git add web README.md CMakeLists.txt src
git commit -m "feat: Emscripten/WebGL2 build and README"
```

---

## Self-Review Notes

- **Spec coverage:**
  - Build and submodules: Task 1.
  - Physics wrapper: Task 2.
  - Trebuchet rig, wheels, brace and steering: Task 3.
  - Arm, release, despawn, prediction and yaw nudge: Task 4.
  - Castle and win rule: Task 5.
  - Island, smoothing, sea level and pad: Task 6.
  - Placement: Task 7.
  - Match rules, including grace, sunk, and next vs. retry seed: Task 8.
  - Renderer, terrain and water: Task 9.
  - Chase camera, flight follow, controls table, HUD, overlays and debug panel: Tasks 9–10.
  - Web build: Task 11.
  - Error handling (SDL/GL failures exit non-zero, 16 seed retries, `IsValid` before destroy, world destroyed and recreated per match): Tasks 2, 3, 9 and 10.
  - Dropped items (interpolation, wireframe) and other changes are recorded in the spec's Revisions section.
- **Type consistency:** `TerrainDesc`, `TrebuchetSpec`, `TrebuchetInput`, `Trebuchet` fields (`stone_in_flight`, `stone_loaded`, `just_released`, `release_velocity`, `ammo`, `release_angle`, `parts`, `part_count`), `Castle` and `CastleBlock`, `Placement`, `MatchInput`, `HudModel` and `HudDebug` are each defined once and used with the same names in every later task.
