# Castle Genome Design

Status: approved in conversation on 2026-10-18. Builds on the workshop and
upgrades design.

## Goal

Castles grow harder over a run, through a per-run **genome** that mutates once
per **tier**. A tier is two islands. Mutations reshape the keep and add loose,
tumbling **walls** and **buttresses**. Winning is unchanged: topple the keep.
Rewards scale with the tier.

## Tiers

- `run_tier(r) = (island + 1) / 2`, so islands 1–2 are tier 1, islands 3–4
  tier 2, and so on.
- The castle genome changes only when a new tier starts, on islands 3, 5,
  7 and so on. The even island reuses its tier's genome on a new layout.
- **Reward multiplier.** `run_award` multiplies every line's Scrap and score
  by `1 + RUN_TIER_REWARD_STEP × (tier − 1)`, rounded. `RUN_TIER_REWARD_STEP`
  is 0.5. The victory panel shows `Tier N ×M` beside its title.

## Genome (`src/world/castle_genome.{h,c}`, headless)

```c
typedef struct CastleGenome {
    b3Vec3 keep_half;     /* shaft half extents; base 2, 6, 2 */
    b3Vec3 crown_half;    /* base 3, 1, 3 */
    float shaft_density;  /* base 2 */
    float crown_density;  /* base 4 */
    int plinth_steps;     /* static stepped base under the keep, 0..CASTLE_MAX_PLINTH */
    int wall_courses;     /* rows in the wall arc toward the spawn, 0..CASTLE_MAX_COURSES */
    int wall_segments;    /* blocks per row (0 while there is no wall) */
    int buttresses;       /* angled braces on back, left, right faces, 0..3 */
} CastleGenome;
```

- `castle_genome_base()` returns today's keep, with no plinth, walls or
  buttresses.
- `castle_tipping_energy(const CastleGenome *)` is the energy needed to tip the
  keep: `M·g·(√(e² + h²) − h)`.
  - `M` is the mass of the shaft plus the crown.
  - `h` is the height of the centre of mass above the keep's base.
  - `e = min(keep_half.x, keep_half.z)`.
- `castle_difficulty(const CastleGenome *)` combines the tipping energy with
  the extra parts:

  ```
  D = E / E_base + W_WALL × (courses × segments) + W_BUTTRESS × buttresses + W_PLINTH × plinth_steps
  ```

- `castle_genome_grow(CastleGenome *g, int tier, uint32_t run_seed, CastleMutationLog *log)`
  mutates `g` from tier − 1 up to `tier`.
  - Its RNG is seeded with `run_seed ^ CASTLE_GROW_SALT ^ tier`. The result
    depends only on the run seed and the tier, so a preview matches what you
    later get.
  - It draws weighted mutations until D reaches the tier band:
    `[1 + BAND_LO × (t − 1), 1 + BAND_HI × (t − 1)]`.
  - A draw is rejected if the mutation is at its cap, if D would pass the band
    maximum, or if `castle_stands(candidate)` fails.
  - It makes at most `CASTLE_GROW_ATTEMPTS` draws, then keeps the best result.
  - Accepted mutation ids are appended to `log` (at most 16), for display.

### Mutation table (X-macro in `run_tuning.h`)

`X(id, label, weight)`. Caps are scalar tuning values.

| Mutation | Effect | Cap |
|---|---|---|
| WIDEN | `keep_half.x/z × 1.1`; the crown widens to keep its 1 m overhang | half ≤ 3.5 |
| TALLER | `keep_half.y + 0.5` | half height ≤ 9 |
| HEAVY_CROWN | `crown_density × 1.25` | density ≤ 10 |
| HEAVY_SHAFT | `shaft_density × 1.25` (lowers the centre of mass) | density ≤ 6 |
| PLINTH | `plinth_steps + 1` | 2 |
| WALL_COURSE | `wall_courses + 1` (the first one sets `wall_segments = 5`) | 4 |
| WALL_SEGMENT | `wall_segments + 1` (only once there's a wall) | 9 |
| BUTTRESS | `buttresses + 1` | 3 |

## Building (`castle_build`)

`castle_build(Castle *c, Physics *p, const CastleGenome *g, b3Vec3 base, float facing_yaw)`

- **Frame.** The castle frame is rotated by `facing_yaw`. Its local −z axis
  points at the spawn (this is the "front").
- **Plinth.** Step k (from the bottom) is a **static** box, half extents
  `(kx + 1.5·(n−k+1), 0.5, kz + 1.5·(n−k+1))`. The keep sits on top,
  `n` × 1 m above the base.
- **Keep.** The same compound body as today, using the genome's dimensions and
  densities. It stays at `keep_index = 0`.
- **Walls.** An arc centred on the front, at radius `R = kx + plinth reach + 6`.
  - Blocks are dynamic, with half extents (1.0, 0.75, 0.5), placed tangent to
    the arc.
  - Rows are laid in a running bond: alternate rows shift half a block along
    the arc.
  - Each row has `wall_segments` blocks. Blocks sit 0.05 m apart along the arc
    and 0.02 m apart vertically, so they settle without overlapping.
- **Buttresses.** Placed at the back, then left, then right, in that order.
  - Each is a dynamic box with half extents (0.6, 0.65·ky, 0.8). Its base sits
    on the ground about 2.2 m out from the face.
  - It leans 18° toward the keep and touches the face at about 60% of the
    keep's height.
- **Footprint.** `castle_footprint(g)` gives the radius the castle covers.
  Placement flattens a pad of `max(10, footprint + 2)`.
- **Stand check.** `castle_stands(const CastleGenome *g)` builds the castle on
  flat ground in a scratch physics world and steps it for 2 s. It passes if
  the keep hasn't toppled and no dynamic block has moved more than 0.3 m.

`castle_is_toppled` keeps its rule: it checks only the keep.

## Run and app

- **Run state.** `Run` gains `uint32_t castle_seed` and `CastleGenome castle`.
  - `run_start(Run *, uint32_t castle_seed)` resets the castle to the base
    genome.
  - `run_next_island(Run *)` grows the castle when the new island starts a
    tier.
- **Placement.**
  - `placement_choose` gains a `pad_radius` parameter.
  - `Placement` gains `castle_radius`, set to the pad radius.
  - Scatter keeps stones, caches and trees at least
    `max(their current distance, castle_radius + 5)` from the castle. At the
    default radius of 10 this is the same as today, so layouts don't change.
- **Building.** The app calls `castle_build` with `run.castle` and the yaw from
  the castle to the spawn.
- **Workshop preview.** When the next island starts a new tier, the workshop
  shows "Next castle (tier N)" with the mutation labels that will be applied.
  It gets them by growing a copy of the genome.
- **HUD.** The Status card title reads `ISLAND N · TIER T`.

## Tuning additions (`run_tuning.h`)

The mutation table, plus these scalars:

| Scalar | Value |
|---|---|
| `RUN_TIER_REWARD_STEP` | 0.5 |
| `CASTLE_BAND_LO` | 0.5 |
| `CASTLE_BAND_HI` | 0.7 |
| `CASTLE_W_WALL` | 0.06 |
| `CASTLE_W_BUTTRESS` | 0.35 |
| `CASTLE_W_PLINTH` | 0.25 |
| `CASTLE_GROW_ATTEMPTS` | 48 |
| `CASTLE_MAX_PLINTH` | 2 |
| `CASTLE_MAX_COURSES` | 4 |
| `CASTLE_MAX_SEGMENTS` | 9 |
| `CASTLE_MAX_BUTTRESSES` | 3 |
| `CASTLE_MAX_KEEP_HALF` | 3.5 |
| `CASTLE_MAX_KEEP_HEIGHT` | 9 |
| `CASTLE_MAX_CROWN_DENSITY` | 10 |
| `CASTLE_MAX_SHAFT_DENSITY` | 6 |

## Tests

- **Genome:**
  - the base genome matches today's keep;
  - the tipping energy matches a hand calculation;
  - growth is deterministic for a given run seed and tier;
  - lineage holds: tier t + 1's genome has every tier t part, and no counts
    shrink;
  - D falls inside the band for tiers 2–5 on several seeds, or growth stopped
    at the attempt limit with D at least the previous tier's value;
  - every grown genome passes `castle_stands`.
- **Castle:**
  - the existing keep tests still pass with the base genome and yaw 0;
  - walls are built toward the facing direction;
  - a tier-4 castle (fixed seed) is toppled by a strong descending hit on the
    crown (400 kg at 40 m/s).
- **Run:**
  - the tier formula;
  - the reward multiplier at tiers 1 and 3;
  - `run_next_island` grows the castle on odd islands only.
- **Placement and scatter:** layouts at the default pad radius are unchanged
  (the existing baseline test).
- **Visual check:** TREB_CAPTURE frames of tier-1, tier-3 and tier-5 castles.
