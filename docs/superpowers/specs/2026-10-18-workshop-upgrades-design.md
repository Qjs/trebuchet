# Workshop and Upgrades Design

Status: approved in conversation on 2026-10-18. It builds on the scatter and
cargo design, the HUD bar and the ghost arc.

## Goal

Islands become a **run**. Clearing an island pays **Scrap**, which is spent in a
**workshop** between islands on upgrades. Each upgrade changes the rig's real
Box3D geometry, mass or drive. **Score** is tracked separately from Scrap. Losing an
island ends the run.

## Tuning lives in one header

`src/world/run_tuning.h` holds every price, number and bonus as X-macro tables,
so a rebuild is all it takes to retune. No other file hard-codes these values.

```c
/* X(id, name, cost, mass, benefit, drawback) */
#define TREB_UPGRADES(X)                                                                               \
    X(UPG_COUNTERWEIGHT, "Heavy Counterweight", 55, 5, "Motor torque +30%", "Heavier, top-heavy rig")   \
    X(UPG_ARM, "Extended Arm", 40, 2, "Arm 8 -> 10 m: faster tip", "More arm inertia, taller rig")     \
    X(UPG_GEARING, "High-Speed Gearing", 35, 0, "Top speed +30%", "Drive torque -25%")                 \
    X(UPG_WHEELS, "Wide Wheels", 30, 2, "Wider track, more grip", "Steering 30 -> 24 deg")             \
    X(UPG_LENS, "Surveyor's Lens", 30, 0, "Caches on minimap, pickup +50%", "No firing benefit")       \
    X(UPG_RACK, "Ammo Rack", 20, 3, "+3 stone capacity", "300 kg added to the chassis")

/* X(id, label, scrap, score); STONE, CACHE and FAST pay per unit (stone, cache, second under par). */
#define TREB_REWARDS(X)                                  \
    X(REWARD_CLEARED, "Island cleared", 50, 1000)        \
    X(REWARD_FIRST_SHOT, "First-shot topple", 25, 500)   \
    X(REWARD_LONG_SHOT, "Long shot", 15, 300)            \
    X(REWARD_FAST, "Fast completion", 20, 10)            \
    X(REWARD_STONE, "Unused stones", 5, 100)             \
    X(REWARD_CACHE, "Caches found", 10, 100)

/* X(name, type, value) */
#define TREB_RUN_TUNING(X)                          \
    X(RUN_CHASSIS_CAPACITY, int, 8)                 \
    X(RUN_PAR_SECONDS, float, 180.0f)               \
    X(RUN_LONG_SHOT_METERS, float, 150.0f)          \
    X(RUN_CACHE_COUNT, int, 3)                      \
    X(RUN_CACHE_ROUTE_CLEARANCE, float, 30.0f)      \
    X(RUN_LENS_REVEAL_RADIUS, float, 80.0f)         \
    X(RUN_LENS_PICKUP_SCALE, float, 1.5f)           \
    X(RUN_CW_TORQUE_SCALE, float, 1.30f)            \
    X(RUN_CW_HALF, float, 0.7f)                     \
    X(RUN_ARM_LENGTH, float, 10.0f)                 \
    X(RUN_GEAR_SPEED_SCALE, float, 1.30f)           \
    X(RUN_GEAR_TORQUE_SCALE, float, 0.75f)          \
    X(RUN_WIDE_WHEEL_X, float, 2.3f)                \
    X(RUN_WIDE_WHEEL_FRICTION, float, 1.5f)         \
    X(RUN_WIDE_MAX_STEER_DEG, float, 24.0f)         \
    X(RUN_RACK_CAPACITY, int, 3)                    \
    X(RUN_RACK_MASS, float, 300.0f)
```

The tables expand to the following:

- **Upgrades:** an `UpgradeId` enum, followed by `UPG_COUNT`, and a `const UpgradeInfo` table.
- **Rewards:** a `RewardId` enum, followed by `REWARD_COUNT`, and a `const RewardInfo` table.
- **Run tuning:** one `static const` per row.

Benefit and drawback text sits in the same row as the price, so retuning means
editing a single line.

## Run (`src/world/run.{h,c}`, headless)

```c
typedef struct Run {
    int island;          /* 1-based */
    int scrap;
    int score;
    uint32_t owned;      /* bit per UpgradeId, permanent for the run */
    uint32_t this_visit; /* bought during the current workshop visit; refundable */
} Run;
```

- `run_start(Run *)`: island 1, 0 Scrap, 0 score, no upgrades.
- `run_mass_used(const Run *)`: the total mass of owned upgrades.
- `run_can_buy(const Run *, UpgradeId)`: the upgrade isn't owned, Scrap is at
  least its cost, and the mass used plus its mass is at most
  `RUN_CHASSIS_CAPACITY`.
- `run_buy(Run *, UpgradeId)` returns a bool and marks the upgrade in both
  `owned` and `this_visit`.
- `run_refund(Run *, UpgradeId)` returns a bool and only works for upgrades in
  `this_visit`. It refunds the full cost.
- `run_begin_visit(Run *)` clears `this_visit`.
- `run_next_island(Run *)` increments `island`.
- `run_spec(const TrebuchetSpec *base, uint32_t owned)` returns a
  `TrebuchetSpec`: the base spec with each owned upgrade applied (see the
  table below).
- `run_award(Run *, const IslandStats *, RewardLine out[REWARD_COUNT])` returns
  the number of lines filled. It adds their Scrap and score to the run. Each
  `RewardLine` holds an id, a count, the Scrap and the score.

```c
typedef struct IslandStats {
    int shots_fired;         /* stones released on this island */
    bool toppled_by_first;   /* the toppling stone was the first released */
    float topple_shot_range; /* horizontal m from the toppling stone's release point to the castle */
    float seconds;           /* simulated time from island start to the win */
    int stones_in_cargo;     /* at the win, including any loaded stone */
    int caches_found;
} IslandStats;
```

Reward rules. A row is included only when it applies:

| Reward | Applies when | Scrap | Score |
|---|---|---|---|
| CLEARED | always | 50 | 1000 |
| FIRST_SHOT | `toppled_by_first` | 25 | 500 |
| LONG_SHOT | `topple_shot_range >= RUN_LONG_SHOT_METERS` | 15 | 300 |
| FAST | `seconds <= RUN_PAR_SECONDS` | 20 | `10 × floor(par − seconds)` |
| STONE | `stones_in_cargo > 0` | `5 × n` | `100 × n` |
| CACHE | `caches_found > 0` | `10 × n` | `100 × n` |

## Upgrade effects (via `run_spec`)

`TrebuchetSpec` gains the fields below. `trebuchet_default_spec()` reproduces
today's constants exactly, so existing tests still apply.

| New field | Default | Replaces |
|---|---|---|
| `counterweight_half` | 0.5 | `CW_HALF` |
| `drive_torque` | 30000 | `DRIVE_TORQUE` |
| `max_wheel_speed` | 8.0 | `MAX_WHEEL_SPEED` |
| `wheel_x` | 1.8 | `WHEEL_X` |
| `wheel_friction` | 1.2 | `WHEEL_FRICTION` |
| `max_steer` | 30° | `MAX_STEER` |
| `extra_chassis_mass` | 0 | (new) a box added inside the chassis with this mass |

Each upgrade sets these fields:

| Upgrade | Fields set |
|---|---|
| Counterweight | `motor_torque *= RUN_CW_TORQUE_SCALE`, `counterweight_half = RUN_CW_HALF` (the counterweight cube stays at the arm density, so its mass goes up with its volume: 0.7³/0.5³ ≈ 2.7×) |
| Arm | `arm_length = RUN_ARM_LENGTH` |
| Gearing | `max_wheel_speed *= RUN_GEAR_SPEED_SCALE`, `drive_torque *= RUN_GEAR_TORQUE_SCALE` |
| Wheels | `wheel_x = RUN_WIDE_WHEEL_X`, `wheel_friction = RUN_WIDE_WHEEL_FRICTION`, `max_steer = RUN_WIDE_MAX_STEER_DEG` |
| Lens | `pickup_radius *= RUN_LENS_PICKUP_SCALE` (the app shows caches on the minimap while this upgrade is owned) |
| Rack | `cargo_capacity += RUN_RACK_CAPACITY`, `extra_chassis_mass += RUN_RACK_MASS` |

The release-speed model must stay within the existing 10% preview tolerance
for the upgraded counterweight and arm. The preview test also runs with
`run_spec` on all upgrades together.

## Hidden caches (scatter)

- `ScatterCache { b3Vec3 pos; }` with `caches[RUN_CACHE_COUNT]` and `cache_count`.
- **Placement:**
  - Generated after the stones and trees, from their own RNG stream, so the
    stone and tree layouts don't change.
  - Placed on reachable points (same mask as the stones) with slope at most 0.25.
  - At least `RUN_CACHE_ROUTE_CLEARANCE` from the line segment between the
    trebuchet spawn and the castle.
  - At least 15 m from the spawn and the castle, at least 6 m from stones,
    trees and other caches.
  - If fewer caches fit, the island is still playable.
- `scatter_nearest_cache` and `scatter_remove_cache` mirror the stone
  functions.
- **Rendering:** a small wooden crate (box, 0.6 m) drawn per cache.
- **Pickup:** E collects whichever of the nearest stone and nearest cache is
  closer. A cache always opens, even when the cargo is full. The prompt reads
  "E: open cache".
- **Minimap:** caches show only with the Lens, and only within
  `RUN_LENS_REVEAL_RADIUS` of the rig, as small gold squares.

## Flow and states

The app gains a screen mode above the match: `SCREEN_ISLAND` or
`SCREEN_WORKSHOP`.

- **Win:**
  - When the match first becomes `MATCH_WON`, the app fills `IslandStats` and
    calls `run_award` once.
  - The victory panel lists the reward lines and the run totals, with the hint
    "R: to the workshop".
  - **R** calls `run_begin_visit` and switches to `SCREEN_WORKSHOP`.
- **Workshop screen:**
  - The world isn't simulated, and the world view stays visible behind the
    panel, dimmed.
  - The panel shows the run's Scrap, score and island, and the equipment mass
    meter (used / `RUN_CHASSIS_CAPACITY`).
  - It shows six upgrade cards: name, benefit (green), drawback (red), mass,
    cost, and a button.
  - **Buy** is disabled when `run_can_buy` is false, and the card says why: "Not
    enough Scrap", "Too heavy" or "Owned".
  - Items bought this visit show **Remove**.
  - **Sail** (or Enter) calls `run_next_island` and builds the next seed with
    `run_spec(debug base spec, owned)`. The cargo starts empty.
  - The workshop is mouse-driven, using normal ImGui windows.
- **Loss:**
  - The defeat panel shows "Run over", islands cleared (`island − 1`) and the
    final score.
  - **R** calls `run_start` and builds the next seed.
- **Mid-island R (rescue):** in DRIVING or AIMING, `trebuchet_reset_pose`
  moves the rig back to the island's spawn, upright, with zero velocity.
  - A loaded stone is unloaded first. It stays in the cargo.
  - The cargo, the island's stones and caches, the shot count and the timer
    are untouched.
  - The match goes back to DRIVING.
  - `match_can_restart` keeps its rule (not in FIRING or FLIGHT), but the app
    now rescues instead of rebuilding the island.
  - The README controls are updated to match.
- **Island stats tracking:**
  - The app counts released stones, tracks simulated time while on the island,
    and counts caches found.
  - At release it stores the release point, `trebuchet_predict_release_point`
    at the moment of firing, in `ShotLaunch` as `pos`. This gives the toppling
    shot's range.
  - "Toppled by first" means the topple happened while `shots_fired == 1`.

`trebuchet_reset_pose(Trebuchet *, b3Vec3 pos, float yaw)`:

- It sets every rig body (chassis, wheels, arm) to its build-time pose relative
  to the given spawn, with zero linear and angular velocity.
- The arm goes back to `ARM_COCKED` at rest.
- Each body's pose relative to the chassis is stored at build time.

## HUD

- **Status card:** "Island N" plus the run's Scrap.
- **Victory and defeat panels:** they grow to fit the reward lines and the run
  totals.
- **Workshop:** a centered panel in the card style (slate cards, brass titles,
  Roboto, Karla and Cousine fonts). It's built with ImGui windows and
  `ImGui::Button`, so mouse input works.

## Testing

- **Run:**
  - `run_start` resets everything;
  - buy succeeds, then fails once owned; fails when short of Scrap; fails over
    the mass limit;
  - refund only works for this visit's purchases, and gives the cost back;
  - `run_begin_visit` locks earlier purchases;
  - `run_award` on a minimal win, a first-shot topple, a long shot, a fast
    win (including the per-second score), and stones plus caches;
  - `run_spec` applies each upgrade, and is the identity with nothing owned.
- **Scatter:** caches are deterministic, reachable, and respect the route
  clearance and spacing. Stone and tree layouts don't change.
- **Trebuchet:**
  - the default spec gives today's behavior (existing tests);
  - wide wheels widen the wheel track;
  - the counterweight upgrade increases arm mass;
  - Ammo Rack's extra mass increases chassis mass;
  - the gearing upgrade's top speed is higher on flat ground;
  - the preview stays within 10% with all upgrades;
  - `trebuchet_reset_pose` brings a displaced, tilted rig back upright at the
    spawn, cocked.
- **Visual check:** TREB_CAPTURE frames of the workshop, the victory breakdown
  and the run-over panel.

## Out of scope

- Saving scores or runs to disk.
- Selling upgrades bought on earlier visits.
- Upgrade tiers or stacking.
- Difficulty scaling across islands.
- A road network for routing caches.

## Amendment (2026-10-18): levelled upgrade tracks

Approved after the first version. The single purchases became tracks that you
buy **one level at a time**, with rising prices. The `TREB_UPGRADES` row is now:

`X(id, name, max_level, base_cost, cost_growth, mass_per_level, total_fmt, total_per_level, per_level, drawback)`

Level k costs `base_cost × cost_growth^(k−1)`, rounded to the nearest 5. The
`*_PER_LEVEL` values in `TREB_RUN_TUNING` are multiplied by the level.

| Track | Max | Level costs | Mass/lvl | Each level | Drawback each level |
|---|---|---|---|---|---|
| Counterweight | 6 | 90, 135, 205, 305, 455, 685 | 1 | Motor torque +10% | Counterweight +0.05 m half |
| Long Arm | 5 | 100, 160, 255, 410, 655 | 1 | Arm +0.5 m | More inertia, taller rig |
| Gearing | 5 | 70, 105, 160, 235, 355 | 0 | Top speed +10% | Drive torque −8% |
| Wide Wheels | 4 | 60, 90, 135, 205 | 1 | Track +0.15 m, grip +0.1 | Steering −2° |
| Ammo Slot | 6 | 50, 70, 100, 135, 190, 270 | 1 | +1 stone slot | Chassis +100 kg |
| Surveyor's Lens | 3 | 60, 95, 155 | 0 | Pickup +20%, cache reveal +40 m | None |
| Reinforced Chassis | 4 | 120, 190, 305, 490 | 0 | Mass budget +3 | Chassis +150 kg |

`Run` stores `level[UPG_COUNT]` and `this_visit[UPG_COUNT]`:

- `run_buy` buys the next level.
- `run_refund` undoes the latest level bought in this visit. It's refused if
  the build would then exceed the mass budget, for example when removing a
  chassis level while fully loaded.
- `run_spec(base, run)` scales each effect by its level.
- `run_mass_capacity`, `run_next_cost`, `run_level_cost` and
  `run_lens_reveal` support the workshop.

Each workshop card shows:

- level pips, with levels bought this visit in bright gold;
- the level and total effect;
- the per-level benefit and drawback;
- the next level's cost;
- **Buy +1**, plus **Remove −1** for levels bought this visit.

Disabled buttons give the reason: "Max level", "Need N" or "Too heavy". The
shot-preview test runs with every track at its maximum level.
