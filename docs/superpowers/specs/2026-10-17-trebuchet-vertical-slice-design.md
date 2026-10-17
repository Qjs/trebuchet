# Trebuchet — Milestone 1: Vertical Slice Design

Date: 2026-10-17
Status: Approved (pending written-spec review)

## Goal

A playable vertical slice: a seeded procedurally generated 3D island
(libmapgenq), a wheeled trebuchet simulated with Box3D that the player drives
and fires, and a castle that can be toppled. Winning regenerates the next
island (seed + 1). Upgrades are out of scope (Milestone 2), but the trebuchet's
tunables live in one struct so upgrades can modify it later.

### In scope
- CMake project modeled on `../partita`: pinned git submodules, headless core
  library, game executable, Unity tests via CTest.
- Native (Linux, OpenGL 3.3 core) and Web (Emscripten, WebGL2) builds from day one.
- Island terrain: render mesh + Box3D height-field collider from one height grid.
- Trebuchet: box-primitive model, 4 wheel joints, motorized arm, releasable stone.
- Castle: a single toppleable block, produced via a block-list API.
- Match rules: ammo, win/lose, next island.
- Chase camera, aiming mode, predicted arc, cimgui HUD and debug panel.

### Out of scope
- Upgrades and progression between islands (other than seed + 1).
- Multi-block castle designs (the API supports them; only one block is produced).
- Audio, save games, menus beyond the win/lose overlay.
- Textures or imported models; everything is flat-shaded primitives.

## Dependencies

All are git submodules under `external/`, added with `EXCLUDE_FROM_ALL`, pinned
to a commit. No configure-time fetching.

| Submodule | Source | Pin |
|-----------|--------|-----|
| `external/libmapgenq` | `git@github.com:Qjs/libmapgenq.git` | current `main` commit |
| `external/box3d` | `https://github.com/erincatto/box3d.git` | tag `v0.1.0` |
| `external/cimgui` | `https://github.com/cimgui/cimgui.git` | current release commit (with imgui submodule) |
| `external/Unity` | `https://github.com/ThrowTheSwitch/Unity.git` | current release tag |

SDL3: `find_package(SDL3 CONFIG REQUIRED)` natively (system SDL3 3.4);
`--use-port=sdl3` under Emscripten.

Box3D options forced off: `BOX3D_SAMPLES`, `BOX3D_UNIT_TESTS`,
`BOX3D_BENCHMARKS`, `BOX3D_DOCS`, `BOX3D_PROFILE`. Box3D is used single-threaded
(no task system callbacks), which keeps the web build free of pthreads.

libmapgenq options forced off: `MAPGENQ_BUILD_TESTS`, `MAPGENQ_BUILD_SDL3`,
`MAPGENQ_BUILD_EXAMPLES`.

## Repository layout

```
Trebuchet/
  CMakeLists.txt
  cmake/TrebWarnings.cmake      # treb_set_warnings(target), copy of PartitaWarnings
  external/  libmapgenq  box3d  cimgui  Unity
  src/
    core/      rng.c/.h, vmath.h (vec3/quat/mat4 helpers)
    physics/   physics.c/.h      b3World wrapper, fixed step, helpers
    world/     island.c/.h       Map -> height grid -> render mesh data + height field
               placement.c/.h    castle / trebuchet spawn selection
               castle.c/.h       block list + toppled detection
               trebuchet.c/.h    rig construction, control, firing
               match.c/.h        state machine, ammo, win/lose
    render/    gl.c/.h           GL function loading (via SDL_GL_GetProcAddress)
               renderer.c/.h     mesh upload, lit flat shader, line shader
               camera.c/.h       chase + orbit camera
               shaders/          *.vert / *.frag (GLSL ES 3.00 body)
    platform/  input.c/.h        SDL events -> InputState
    ui/        hud.cpp/.h        cimgui HUD, overlays, debug panel
    app.c/.h   main.c
  tests/       Unity tests against treb_core
  web/         shell.html
  docs/superpowers/specs, plans
```

## Build targets

- `treb_core` (static, C17): `core/`, `physics/`, `world/`. Links `mapgenq`,
  `box3d`, `m`. **No SDL, no GL.** Every gameplay rule must live here so it is
  testable headless.
- `treb_imgui` (static, C++17): cimgui + `imgui_impl_sdl3` + `imgui_impl_opengl3`.
- `trebuchet` (executable): `render/`, `platform/`, `ui/`, `app.c`, `main.c`.
- `tests/`: one Unity executable per test file, registered with CTest
  (`BUILD_TESTING`, default ON natively, OFF for web).

Options: `TREB_BUILD_GAME` (ON), `TREB_WARNINGS_AS_ERRORS` (OFF).
Warnings (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes`)
apply to Trebuchet targets only, never to submodules.

### Web build

```sh
emcmake cmake -B build-web
cmake --build build-web -j
```

Link flags: `--use-port=sdl3 -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=2
-sALLOW_MEMORY_GROWTH=1 --shell-file web/shell.html`. Main loop runs through
`emscripten_set_main_loop_arg`; natively it is a plain `while` loop calling the
same `app_frame()`.

### Shaders

Shader sources hold the body only. At load time the renderer prepends
`#version 300 es\nprecision highp float;\n` on web and `#version 330 core\n`
natively. Only features common to GLSL ES 3.00 and GLSL 3.30 are used. Shaders
are embedded into the binary at build time (CMake script generating a `.c`
file, as in libmapgenq's `embed_shader.cmake`).

## Units and coordinates

Meters, kilograms, seconds. Y is up. Box3D world gravity `(0, -9.81, 0)`.
The island is centered on the origin.

## Main loop

- Physics steps at a fixed 60 Hz (`dt = 1/60`, 4 sub-steps) through an
  accumulator, with at most 5 steps per frame to avoid a spiral of death.
- Rendering interpolates body transforms between the previous and current step.
- A debug `time_scale` (0.1–2.0) multiplies frame time before accumulation.

## Island (`world/island.c`)

```c
typedef struct IslandParams { uint32_t seed; int grid_n; float size_m; float height_m; } IslandParams;
// defaults: grid_n = 129, size_m = 400, height_m = 40

typedef struct Island {
    IslandParams params;
    float   *heights;      // grid_n * grid_n, meters, row-major (z rows, x columns)
    float    sea_level;    // meters (0)
} Island;

bool  island_generate(Island *out, const IslandParams *p);
void  island_free(Island *island);
float island_height_at(const Island *island, float x, float z);  // bilinear
bool  island_is_land(const Island *island, float x, float z);
void  island_flatten_pad(Island *island, float x, float z, float radius, float height);
```

- Uses `mg_map_init`, `params.seed`, `mg_map_generate`, `mg_sample_heightmap`.
  Normalized heights in [0,1] are scaled by `height_m`. Water samples are 0.
- libmapgenq exposes no biome data, so terrain is colored by height bands
  (sand < 2 m, grass < 18 m, rock < 32 m, snow above).
- The physics collider is built by `physics_create_terrain(world, island)`,
  using `b3CreateHeightField` with the island grid and scale
  `(size_m/(grid_n-1), 1, size_m/(grid_n-1))`, on a static body offset so the
  grid is centered on the origin.
- The render mesh is flat-shaded: 2 triangles per quad, non-shared vertices,
  face normals, vertex color by height band.
- Water: one large quad at `sea_level`, translucent blue, drawn after opaque geometry.

## Placement (`world/placement.c`)

```c
typedef struct Placement { float castle_x, castle_z; float treb_x, treb_z, treb_yaw; } Placement;
bool placement_choose(const Island *island, uint32_t seed, Placement *out);
```

- Castle: the highest land grid cell at least 30 m from the coast. The pad
  (radius 10 m) is flattened to that cell's height **before** the height field
  is created.
- Trebuchet: a land cell 120–180 m from the castle where the slope (max
  neighbor height delta / spacing) is below 0.25, facing the castle. Candidates
  are scanned in seeded random order; the first valid one wins.
- Returns `false` if no valid pair exists. The app then tries `seed + 1`, up to
  16 times, before showing an error.

## Physics wrapper (`physics/physics.c`)

```c
typedef struct Physics { b3WorldId world; b3BodyId terrain; } Physics;
void physics_init(Physics *p);
void physics_shutdown(Physics *p);
void physics_step(Physics *p, float dt);              // b3World_Step(world, dt, 4)
b3BodyId physics_create_terrain(Physics *p, const Island *island);
b3BodyId physics_create_box(Physics *p, b3Vec3 pos, b3Quat rot, b3Vec3 half, float density, bool dynamic);
```

All other modules use Box3D directly for joints and queries. The wrapper exists
only to centralize world setup and common helpers.

## Castle (`world/castle.c`)

```c
typedef struct CastleBlock { b3BodyId body; b3Vec3 half; b3Vec3 start_pos; } CastleBlock;
typedef struct Castle { CastleBlock blocks[CASTLE_MAX_BLOCKS]; int block_count; int keep_index; } Castle;

void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos);
bool castle_is_toppled(const Castle *c);
```

- Milestone 1 builds a single block: half extents `(3, 6, 3)` (6×12×6 m),
  density 500 kg/m³, friction 0.8, resting on the pad. `keep_index = 0`.
- Toppled when the keep block's up axis is more than 60° from world up **or**
  its center is below `start_pos.y - half.y`.
- `seed` is unused for now and reserved for future layouts.

## Trebuchet (`world/trebuchet.c`)

```c
typedef struct TrebuchetSpec {
    float arm_length;        // m, default 8
    float motor_torque;      // N·m, default tuned so full power reaches ~150 m on flat ground
    float max_arm_speed;     // rad/s at power 1.0
    float stone_radius;      // m, default 0.4
    float stone_density;     // kg/m³, default 2400
    int   ammo;              // default 10
} TrebuchetSpec;

typedef struct TrebuchetInput {
    float throttle;          // -1..1
    float steer;             // -1..1
    bool  brace;             // toggled by the app
    float aim_yaw_nudge;     // -1..1 while braced
} TrebuchetInput;

void trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw);
void trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt);
bool trebuchet_load_stone(Trebuchet *t, Physics *p);   // false if no ammo
void trebuchet_fire(Trebuchet *t, float power, float release_angle);
void trebuchet_update(Trebuchet *t, Physics *p);       // per physics step: release check, stone lifetime
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power, float release_angle);
```

Model (all boxes, flat-shaded):
- **Chassis**: a dynamic body, base box 3×0.6×5 m, with A-frame uprights as
  extra box shapes on the same body. Low center of mass via a heavy base.
- **Wheels**: 4 bodies with cylinder hulls (`b3CreateCylinder`, radius 0.8 m,
  width 0.4 m, 12 sides) on `b3WheelJoint` with spring suspension
  (`b3WheelJoint_SetSuspensionHertz`/`DampingRatio`). The rear joints use the
  spin motor (`b3WheelJoint_SetSpinMotorSpeed`) driven by `throttle`. The front
  joints use Box3D's built-in steering (`b3WheelJoint_EnableSteering`, max
  steer angle 30°) driven by `steer`.
- **Arm**: a body pivoting on a `b3RevoluteJoint` at the A-frame top, with
  limits from the rest angle to the stop angle. Cocked state: motor holds the
  rest angle. Firing: motor speed = `power × max_arm_speed`, max torque =
  `motor_torque`.
- **Stone**: a sphere body attached to the arm tip by a weld joint. When the
  arm angle passes `release_angle`, the weld joint is destroyed. The stone then
  flies freely with bullet (continuous) collision enabled. It despawns when
  asleep, below sea level, or 8 s after release. Only one stone exists at a time.
- **Brace**: wheel motors are set to speed 0 with high max torque. Throttle is
  ignored. `aim_yaw_nudge` applies a small yaw torque so the player can rotate
  in place.
- **Sunk**: chassis center below `sea_level - 1 m`.

`trebuchet_predict_release_velocity` computes tip velocity analytically
(`ω × r` at the release angle, with ω the target motor speed) in world space,
for the predicted-arc line. This is an approximation, not a physics replay.

## Match (`world/match.c`)

```c
typedef enum MatchState { MATCH_DRIVING, MATCH_AIMING, MATCH_FIRING, MATCH_FLIGHT, MATCH_WON, MATCH_LOST } MatchState;
typedef enum LoseReason { LOSE_NONE, LOSE_OUT_OF_AMMO, LOSE_SUNK } LoseReason;
```

Transitions:
- DRIVING ⇄ AIMING when the brace is toggled. Firing is only possible in AIMING
  with a stone loaded.
- AIMING → FIRING on release of the power charge. FIRING → FLIGHT when the
  stone releases. FLIGHT → AIMING when the stone despawns (the next stone loads
  automatically if ammo remains).
- Any state → WON when `castle_is_toppled`. This is checked every physics
  step, including during flight, so a stone's knock-on effects count.
- FLIGHT end with ammo == 0 and no win → LOST (OUT_OF_AMMO), after a 3 s grace
  period during which the castle may still fall.
- Any state → LOST (SUNK) when the trebuchet sinks.
- WON / LOST: pressing R starts a new match. WON uses `seed + 1`; LOST retries
  the same seed.

`match.c` holds rules only. It is driven by booleans and events from the app,
which makes it unit-testable without physics.

## Rendering (`render/`)

- `gl.c` loads the GL 3.3 / GLES 3.0 common subset through
  `SDL_GL_GetProcAddress`. Natively the context is GL 3.3 core; on web it is
  GLES 3.0 (WebGL2).
- `renderer.c`:
  - `Mesh { vao, vbo, count }` with interleaved position, normal and color.
  - A lit shader: directional sun, ambient term, vertex color, per-draw model
    matrix and tint.
  - A line shader for the predicted arc and the debug physics wireframe.
  - A unit-cube mesh is drawn with per-body transforms and scale for every
    box: chassis parts, wheels, arm, castle blocks. A low-poly UV sphere is
    used for the stone.
  - The terrain mesh is uploaded once per island.
- `camera.c`:
  - Chase camera: target is the chassis position. It sits behind and above
    along the chassis yaw, smoothed with exponential damping.
  - Right-mouse drag adds orbit offsets (yaw/pitch); scroll zooms.
  - In FLIGHT the camera follows the stone. It returns to the chassis on despawn.

## Input and controls (`platform/input.c`, `app.c`)

| Input | DRIVING | AIMING |
|-------|---------|--------|
| W/S | throttle | release angle up/down |
| A/D | steer | yaw nudge |
| Space | brace → AIMING | unbrace → DRIVING |
| LMB hold/release | — | charge power 0→1 over 1.5 s / fire |
| RMB drag, wheel | orbit / zoom | orbit / zoom |
| R | — | (WON/LOST) next / retry |
| F1 | debug panel | debug panel |

## HUD (`ui/hud.cpp`)

- Always visible: ammo, state, seed, distance to castle.
- AIMING: power bar and release angle.
- WON / LOST overlays with the reason and the R prompt.
- Debug panel (F1): physics wireframe toggle, time scale, regenerate with an
  arbitrary seed, and a live `TrebuchetSpec` editor (useful for tuning now and
  a preview of upgrades).

## Error handling

- Startup failures (SDL init, GL context, shader compile/link) print the SDL or
  GL info log to stderr and exit non-zero. On web they log to the console.
- Island generation or placement failure: retry with `seed + 1` up to 16 times,
  then show an error overlay.
- Box3D validity: every body or joint handle is checked with `b3Body_IsValid` /
  `b3Joint_IsValid` before destroy.
- All per-island resources (Box3D world, meshes, Island) are torn down and
  rebuilt on new match. The Box3D world is destroyed and recreated, not reused.

## Testing

Unity tests link only `treb_core` and run headless under CTest.

- `test_island`: same seed gives identical heights; different seeds differ;
  `island_height_at` matches grid samples at grid points; heights are in
  `[0, height_m]`.
- `test_placement`: deterministic per seed; castle on land; trebuchet
  distance 120–180 m; slope below threshold.
- `test_castle`: on a flat `b3CreateGrid` height field the block is still
  upright after 5 s of stepping; a block rotated 70° reports toppled.
- `test_trebuchet` (also the first-task physics spike):
  - On flat ground the chassis settles within 2 s with no jitter (linear speed < 0.05 m/s).
  - Throttle 1 for 3 s moves the chassis more than 5 m.
  - A full-power throw releases the stone, and it lands at least 80 m away on flat ground.
  - While braced, firing moves the chassis less than 0.5 m.
- `test_match`: every transition in the Match section, including the ammo
  grace period and retry vs. next-seed behavior.

### Risk: Box3D v0.1.0 maturity

Wheel-joint and height-field behavior under a fast-moving vehicle is unproven.
The first implementation task is the `test_trebuchet` spike. If wheel joints
are unstable, the fallback is a single chassis body with raycast suspension
(four `b3World_CastRay` probes applying spring forces). This keeps the
`trebuchet.h` API unchanged.

## Milestone 2 preview (not part of this spec)

Upgrades chosen after each win modify `TrebuchetSpec`. Castles grow into
multi-block layouts from `castle_build(seed, …)`, with the win rule continuing
to track the keep block.

## Revisions made during implementation planning (2026-10-17)

The implementation plan
(`docs/superpowers/plans/2026-10-17-trebuchet-vertical-slice.md`) is
authoritative where it differs from the sections above.

- **Tests**: a single Unity executable `treb_tests` with `tests/test_main.c`
  (partita's pattern), not one executable per file.
- **Shaders**: GLSL bodies live as string literals in `src/render/renderer.c`.
  There is no build-time embedding step.
- **Interpolation**: dropped. Rendering uses the latest physics state with
  vsync on. Add it later if high-refresh jitter is visible.
- **Debug physics wireframe**: dropped from Milestone 1. The debug panel keeps
  time scale, seed regeneration and the `TrebuchetSpec` editor.
- **Island**: libmapgenq samples nearest Voronoi cells, which produces stepped
  plateaus. Trebuchet applies 4 passes of a 3×3 box blur before scaling.
  Heights are `h01 * height_m - 2` (seabed 2 m below sea level 0).
  libmapgenq runs with `site_count = 4000` and a 64×64 raster to keep
  generation fast.
- **Physics API**: `physics_create_terrain(Physics*, const TerrainDesc*)` takes
  a plain grid description, so tests can build flat ground without an Island.
- **Trebuchet tuning**: stone radius 0.25 m (157 kg), motor torque 160 kN·m,
  max arm speed 6.5 rad/s, throwing length 0.75 × arm_length. The rig stores
  its `b3WorldId`, so `trebuchet_load_stone(t)` takes no Physics argument.
- **Aim yaw nudge**: rotates the whole braced rig kinematically
  (`b3Body_SetTransform` about the chassis center, 0.4 rad/s) instead of
  applying torque, because braked wheels make torque-based yaw unreliable.
- **Castle keep**: one compound body made of a square shaft, half extents
  (2, 6, 2) at density 2, under an overhanging crown, half extents (3, 1, 3) at
  density 4. The heavy top raises the center of mass. The old solid
  5×12×5 block fell to only 14 of 48 realistic hits (descending, low, or off
  center). This keep falls to 46 of 48, and still survives a level 15 m/s hit.
  The measured table is in the header of `src/world/castle.c`. A
  `CastleBlock` carries a `local` transform, so several boxes can share one
  body.
- **Launch elevation**: the launch elevation is 90° minus the arm release
  angle. The HUD shows Elevation while aiming, and W raises it.
- **TREB_CAPTURE**: dev hook. When the `TREB_CAPTURE` environment variable
  holds a path, the app writes one frame there as a PPM and quits.
- **Suspension**: wheel suspension runs at 5 Hz.
- **Sunk threshold**: a chassis resting on the seabed sits about 1 m above it,
  so it never falls below `kill_y` (sea level − 1). The chassis counts as sunk
  below `kill_y + TREB_SUNK_MARGIN` (0.5 m, i.e. sea level − 0.5). Stones still
  despawn at `kill_y`.
- **HUD**: written in C++ ImGui (`src/ui/hud.cpp`), using the imgui sources
  inside the cimgui submodule. `cimgui.cpp` is not compiled.
