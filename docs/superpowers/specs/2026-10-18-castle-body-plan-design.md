# Castle Body Plan Design

Status: approved in conversation on 2026-10-18. This replaces the keep-shape
part of the castle genome design (wider/taller keep). Tiers, bands, the stand
check, lineage, outworks and the reward multiplier carry over unchanged.

## Goal

The keep itself grows through its genome. It gains extra stories, legs, arms,
counterweights, swinging pendulums and brittle legs. Every mutation changes
the silhouette. The **success criteria stay simple and fair**:

- **One target.** The **trunk** is the keep's main rigid body, and it carries a
  red banner. Nothing else is ever a target.
- **One win test.** The trunk is toppled when it tilts past 60°, or when its
  base drops by `castle.drop_win`. That value is half the first story's
  height, or half the leg height when the keep stands on legs. So a keep that
  loses its legs and slumps counts, even if it lands upright.
- **Always standing at start.** A generated castle that doesn't stand on its
  own is rejected (the stand check).
- **Always beatable.** Tests show grown towers at tiers 4 and 6, on several
  seeds, topple from a strong realistic shot.

## Genome

```c
#define CASTLE_MAX_STORIES 4
#define CASTLE_MAX_ARMS 6

typedef struct CastleStory { b3Vec3 half; float density; } CastleStory;

typedef struct CastleArm {
    int story;        /* which story it sticks out of */
    float yaw;        /* castle frame, 0 = back (+z), +pi/2 = +x */
    float length;     /* m beyond the story face */
    float cw_mass;    /* counterweight at the tip, game kg; 0 = none */
    bool pendulum;    /* counterweight hangs on a swinging link instead of rigidly */
} CastleArm;

typedef struct CastleGenome {
    CastleStory stories[CASTLE_MAX_STORIES]; /* bottom first */
    int story_count;
    b3Vec3 crown_half;
    float crown_density;
    int legs;           /* 0 = solid foot, else 3 or 4 */
    float leg_length;
    float leg_splay;    /* rad out from vertical */
    bool brittle_legs;  /* legs are welded on and snap under load */
    CastleArm arms[CASTLE_MAX_ARMS];
    int arm_count;
    int plinth_steps, wall_courses, wall_segments, buttresses; /* outworks, as before */
} CastleGenome;
```

The base genome is one story (half extents 2, 6, 2, density 2) with a crown
(half extents 3, 1, 3, density 4). That builds exactly today's keep.

## Mutations

All of these are in the X-macro table; caps and steps are scalar tuning
values.

| Mutation | Effect | Requires / cap |
|---|---|---|
| EXTRA_STORY | Adds a story on top: x/z of the story below × 0.85, half height 2. The crown sits on the new top. | up to 4 stories |
| WIDEN | Every story's x/z × 1.1; the crown keeps a 1 m overhang | bottom story half ≤ 3.5 |
| HEAVY_CROWN | Crown density × 1.25 | ≤ 10 |
| HEAVY_SHAFT | Every story's density × 1.25 | ≤ 6 |
| LEGS | Solid foot → 3 legs (length 3, splay 20°), then → 4 legs | 4 legs |
| LONG_LEGS | Leg length + 1 m | has legs; ≤ 6 m |
| WIDE_STANCE | Splay + 5° | has legs; ≤ 35° |
| ARM_PAIR | Two mirrored arms on a random story at yaw θ and θ + π (θ is a multiple of 45°), length 3 | arms ≤ 6 |
| LOPSIDED_ARM | One arm at a random multiple of 45° | arms ≤ 6 |
| LONGER_ARM | A random arm + 1.5 m | ≤ 7 m |
| COUNTERWEIGHT | Gives an arm without one a 250 kg weight at its tip | an arm without one |
| PENDULUM | Makes a rigid counterweight swing on a 2 m link | a rigid counterweight |
| BRITTLE_LEGS | Legs become welded bodies that snap | has legs, not already brittle |
| PLINTH, WALL_COURSE, WALL_SEGMENT | As before | as before |
| BUTTRESS | As before | solid foot only |

## Difficulty

**Tipping energy** uses the whole keep, `M·g·(√(d² + h²) − h)`:

- `M` and the centre of mass cover the stories, the crown, arm beams, rigid
  counterweights and legs. A pendulum's mass is counted at its arm tip.
- The **support polygon** is the bottom story's rectangle for a solid foot,
  or the convex hull of the leg tips.
- `d` is the distance from the centre of mass, seen from above, to the nearest
  polygon edge. If the centre of mass falls outside the polygon (`d ≤ 0`), the
  castle can't stand and is rejected.
- `h` is the height of the centre of mass above the support plane.

**Difficulty score** `D` is the tipping energy relative to the base keep's,
plus each part's weight times its count:

| Part | Weight per part |
|---|---|
| Wall block | `W_WALL` |
| Buttress | `W_BUTTRESS` |
| Plinth step | `W_PLINTH` |
| Pendulum | `W_PENDULUM` |
| Brittle legs | `W_BRITTLE`, which is negative; brittle legs are a weak spot |

The defaults:

| Weight | Value |
|---|---|
| `W_WALL` | 0.06 |
| `W_BUTTRESS` | 0.35 |
| `W_PLINTH` | 0.25 |
| `W_PENDULUM` | 0.2 |
| `W_BRITTLE` | −0.4 |

The tier bands are unchanged.

## Building

The castle frame is unchanged: it is rotated by `facing_yaw`, and the front
(−z) faces the spawn.

**Legs**

- Leg i points horizontally at φᵢ, as seen from above:
  - 3 legs: 0°, 120° and 240° (one points back).
  - 4 legs: 45°, 135°, 225° and 315°.
- It attaches 0.9 × min(half x, half z) from the bottom story's centre, at the
  trunk's bottom.
- It slopes down and out at the splay angle. Each leg is a box with half
  extents (0.35, L/2, 0.35).
- The trunk's bottom sits `L·cos(splay)` above the footing, which is the
  ground or the top of the plinth.

**Trunk**

- One dynamic compound body: the stories, the crown, arm beams (half extents
  `(length/2, 0.3, 0.3)`, rooted at the story face), rigid counterweights (a
  cube of half extent 0.6 under the tip) and non-brittle legs.
- A **banner** sits on top of the crown: a pole plus a flag, with near-zero
  density. It's drawn in red.
- `keep_index` is 0, the bottom story. `start_pos` is the body position.

**Brittle legs**

- Each leg is its own body, joined to the trunk by a weld joint.
- `castle_update(Castle *)` runs after every physics step. It destroys any
  leg weld whose constraint force exceeds `BRITTLE_FACTOR × trunk weight / legs`
  (`BRITTLE_FACTOR` defaults to 4). It applies the same check to the torque,
  scaled by the leg length.

**Pendulums**

- Each pendulum is its own body: a rod with half extents (0.08, 1, 0.08) above
  a cube with half extent 0.6.
- A spherical joint at the arm tip connects it, with a 60° cone limit.

**Other changes**

- Blocks gain a `kind` (stone or banner) for drawing.
- `CASTLE_MAX_BLOCKS` goes up to 96.
- The plinth margin also covers the legs' reach.
- `castle_footprint` includes the legs' reach and the arm tips.

## App

- `castle_update` runs after every physics step.
- The banner is drawn in red.
- The workshop preview and the debug panel are unchanged.
- The victory and workshop mutation labels are the new labels from the table.

## Tests

**Genome**

- the base genome is today's keep: same tipping energy and drop behaviour;
- tipping energy against hand calculations for:
  - 3 legs (a hull of 3 points);
  - an offset rigid counterweight (centre of mass moved toward the arm;
    energy lower on that side);
- determinism, lineage (no part ever disappears), tier bands and the stand
  check, over tiers 2–6 on several seeds.

**Castle physics**

- the banner is on the trunk body;
- each built part attaches where expected;
- a brittle-legged keep stands, but loses a leg weld and drops when a heavy
  stone hits that leg, and `castle_is_toppled` then reports it;
- a pendulum swings (angular speed > 0) after a hit on its arm;
- a strong crown hit topples grown tier-4 and tier-6 castles on 3 seeds.

**Unchanged suites:** the existing castle, run, scatter and app-level tests
still pass.

## Changes found during implementation (2026-10-18)

- **Growth per tier** happens in two phases:
  1. `CASTLE_ANATOMY_PER_TIER` (1) visible **anatomy** change: story, legs,
     arms, counterweight, pendulum or brittle legs.
  2. **Strength** draws (wider keep, heavier crown or shaft, plinth, walls,
     buttresses) until the band is reached.

  Each tier makes at most `CASTLE_MUTATIONS_PER_TIER` (5) changes, and the
  table gains a `kind` column.

  Why: anatomy usually *lowers* the tipping energy (a raised centre of mass, a
  narrower stance, lopsided weight). With one shared draw, growth either
  stacked 10+ changes into tier 2 or, with a "never easier" rule, never grew
  legs or arms at all.
- **Bands no longer overlap.** Tier t's band is `[1 + BAND_LO(t−1)`,
  `+ BAND_WIDTH]` with a width of 0.4, so each tier must keep growing. The old
  `BAND_HI` slope let tier 5's band start below tier 4's top.
- **Brittle welds.**
  - The snap limit is 10 × the trunk's weight per leg. At rest the splayed
    legs carry up to about 8 kN against foot friction.
  - Welds only arm after 30 physics steps. The first solver steps spike past
    20 kN while the welds start from rest.
- **Leg and arm sizes.**
  - Leg and arm-beam density is 20, so a welded leg isn't 1/170 of the
    trunk's mass, which made the weld unstable.
  - Legs start 0.02 m plus their corner drop above the footing, so they don't
    spawn inside it.
  - Parts are chunkier so they read at a distance: legs 1.1 m thick, starting
    4 m long at 25° splay; arm beams 0.8 m; counterweights 1.7 m cubes.
