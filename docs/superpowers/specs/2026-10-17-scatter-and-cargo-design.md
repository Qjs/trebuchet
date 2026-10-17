# Scatter and Cargo Design

Status: approved in conversation on 2026-10-17. This builds on the vertical
slice (`2026-10-17-trebuchet-vertical-slice-design.md`).

## Goal

The fixed 10-stone ammo pool goes away. Instead, each island is scattered with
collectible stones, solid trees and visual foliage. The player drives around
collecting stones into a cargo of limited capacity, then braces to fire. Each
stone has its own mass. Heavier stones fly shorter but hit harder, and the aim
preview accounts for that.

## Rules

- Every island starts with an **empty cargo**.
- **Pickup:** press **E** while DRIVING or AIMING. The nearest island stone
  whose horizontal distance from the chassis center is at most
  `spec.pickup_radius` goes into the cargo. The cargo holds at most
  `spec.cargo_capacity` stones. When it is full, E does nothing and the HUD
  says so.
- **Restart:** **R** restarts the current island (same seed) from DRIVING,
  AIMING or LOST, and starts the next island from WON. It is ignored during
  FIRING and FLIGHT. This frees a stuck or tipped rig.
- **Loading:**
  - While AIMING, the arm carries the cargo's **selected** stone. That stone
    stays in the cargo, and counts toward capacity, until it is released.
  - Returning to DRIVING unloads it back into the cargo.
  - **Q** while AIMING, with the arm cocked and more than one stone in the
    cargo, swaps the arm stone for the next cargo stone.
- **Losing for ammo:** when a flight ends, the match moves on as follows:
  - stones left in the cargo: back to AIMING;
  - cargo empty, but stones left on the island: DRIVING, so the player can go
    collect;
  - cargo empty and island empty: after the 3 s grace period, LOST
    (`LOSE_OUT_OF_AMMO`).
- **Unchanged:** sinking still loses, and toppling the keep still wins.

## Defaults (`TrebuchetSpec`)

| Field | Default | Notes |
|---|---|---|
| `cargo_capacity` | 3 | stones, including the one on the arm; capped at `CARGO_MAX` (16) |
| `pickup_radius` | 6.0 m | horizontal distance from the chassis center |
| `stone_density` | 2400 kg/m³ | unchanged; a stone's radius follows from its mass |

`stone_radius` and `ammo` are removed. The F1 panel edits capacity and radius
instead.

## Scatter (`src/world/scatter.{h,c}`, headless)

`scatter_generate(const Island*, const Placement*, uint32_t seed, Scatter*)`
runs after placement. It is deterministic per seed and uses its own RNG salt.

- **Reachable mask:** a 4-connected flood fill over grid points, starting
  from the trebuchet spawn. A point qualifies when it is land
  (`h > sea_level + 1.0`) and its slope is at most 0.35.
- **Stones:** target 14, `SCATTER_MAX_STONES` 32.
  - Placed only on reachable points with slope at most 0.25.
  - At least 15 m from the spawn and from the castle center, and at least
    12 m apart.
  - Mass is `60 + 340 * (u1 + u2) / 2` kg: a triangular distribution from 60
    to 400 kg, peaking at 230.
  - A stone sits at ground height and has no physics body.
- **Trees:** target 80, `SCATTER_MAX_TREES` 128.
  - Placed on grass (`1.5 <= h < 16`) with slope at most 0.6.
  - At least 14 m from the castle center, 10 m from the spawn and 4 m from any
    stone, and at least 5 m apart.
  - Each tree has a size scale between 0.8 and 1.3.
  - Trunks are static capsule shapes, all on one static body:
    `scatter_create_tree_bodies`. Canopies are visual only.
- **Bushes:** target 200, `SCATTER_MAX_BUSHES` 256.
  - Placed where `sea_level + 0.5 < h < 30`, with slope at most 0.8.
  - At least 12 m from the castle center, 2 m apart, and 1.5 m from every
    stone, so a bush never hides a stone.
  - Visual only.
- **Failure:** the island counts as unplayable if fewer than 6 stones are
  placed. The app then tries the next seed, like any other generation failure.

## Release-speed model (aim preview)

`trebuchet_predict_release_velocity` now uses the loaded stone's mass `m`.
Let `Δθ = release − rest` and `Δs = sin(release) − sin(rest)`. Then:

```
e = η·T·Δθ + (M_arm·c − m·r)·g·Δs
ω = min(power·ω_max, sqrt(2e / (I_arm + m·r²)))   (ω = 0 if e ≤ 0)
v = ω·r
```

The terms are:

- `η = 0.85`: the share of motor work that reaches the arm and stone, fitted
  by measurement.
- `T`: the motor torque.
- `r`: the throw length.
- `M_arm`, `c`, `I_arm`: the arm's mass, its center-of-mass offset toward the
  counterweight, and its inertia about the pivot. These are computed from the
  arm geometry in `trebuchet_build`.

Measured release speed at full power and 45°:

| Stone | Release speed |
|---|---|
| 50 kg | 39 m/s |
| 157 kg | 38 m/s |
| 250 kg | 35 m/s |
| 450 kg | 26 m/s |

The model's worst error across masses 50–450 kg, power 0.6 and 1.0, and
release angles 30°, 45° and 60° is 7.3%. The test requires it to stay within
10%.

## Presentation

- **Static scatter mesh:** trees (a brown trunk prism under a green canopy) and
  bushes (squashed green spheres) are baked into one mesh per island, like the
  terrain.
- **Stones** are drawn individually as spheres. Each stone's radius follows
  from its mass, and stones sit slightly sunk into the ground.
  - Stones in pickup range get a warm highlight tint.
  - The nearest one gets a brighter tint.
- **Pickup ring:** while DRIVING, a terrain-following line circle of radius
  `pickup_radius` is drawn around the chassis.
- **HUD:**
  - Each stone in range shows a floating mass label ("212 kg"). The HUD
    projects these labels itself, using the frame's view-projection matrix.
  - A pickup prompt reads "E: pick up" or "Cargo full 3/3", drawn above the
    stone's "212 kg" mass label.
  - The cargo panel lists each stone's mass and marks the selected one.
  - While aiming, the HUD shows the selected stone's mass, predicted release
    speed and kinetic energy, plus the hint "Q: next stone".
  - The minimap draws remaining stones as grey dots.

## Testing

- **Cargo:** capacity, add when full, cycling, taking the selected stone.
- **Trebuchet:**
  - a loaded stone's mass matches the requested mass;
  - unloading removes the stone;
  - the preview stays within 10% across the mass/angle/power grid.
- **Match:** the three ways a flight can end, described under Rules.
- **Scatter:**
  - generation is deterministic;
  - every stone is reachable and respects its clearances;
  - masses fall in 60–400 kg;
  - nearest-in-range and remove behave correctly;
  - a trunk physically stops a trebuchet driven at it.
- **Visual check:** a TREB_CAPTURE frame.
