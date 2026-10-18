# Castle Genome Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Castles grow harder each tier (2 islands) through a per-run genome.
The genome adds keep shape changes, walls and buttresses, and rewards scale
with the tier.

**Architecture:**

- `castle_genome` (headless) owns the genome, the difficulty measure and
  growth.
- `castle_build` turns a genome into Box3D bodies, facing the spawn.
- `castle_stands` runs a scratch simulation to check the castle stays up.
- `run` owns the tier, the reward multiplier and the run's genome.
- Placement, scatter, the app and the HUD consume these.

**Tech Stack:** C17, Box3D, Unity, ImGui (C++).

**Spec:** `docs/superpowers/specs/2026-10-18-castle-genome-design.md`

## Global Constraints

- Every castle and tier number lives in `src/world/run_tuning.h`, in X-macro or
  scalar tables.
- The base genome builds exactly today's keep. The existing castle tests pass
  using the base genome and yaw 0.
- At the default pad radius, stone and tree layouts are unchanged (the
  baseline test in `test_scatter.c`).
- The build stays warning-free, and every test goes in `treb_tests`.

---

### Task 1: Genome, build, and stand check

**Files:**

- Create `src/world/castle_genome.{h,c}`.
- Modify `src/world/castle.{h,c}`, `src/world/run_tuning.h`, `CMakeLists.txt`,
  `tests/test_castle.c` and `tests/test_main.c`.

**Steps:**

- [ ] Add the castle scalars and the `TREB_CASTLE_MUTATIONS(X)` table to
  `run_tuning.h`.
- [ ] Write `castle_genome.h/.c` with the struct, `castle_genome_base`,
  `castle_tipping_energy`, `castle_difficulty` and `castle_footprint`.
- [ ] Change `castle_build(Castle*, Physics*, const CastleGenome*, b3Vec3 base, float facing_yaw)`:
  plinth (static), keep (compound), wall arc, buttresses.
- [ ] Add `castle_stands(const CastleGenome*)`.
- [ ] Update the existing castle tests to the new signature.
- [ ] Add tests:
  - base genome values;
  - tipping energy against a hand calculation;
  - walls built on the front (−z after yaw);
  - the base genome stands;
  - a castle with walls and buttresses stands.

### Task 2: Growth

**Steps:**

- [ ] Add `castle_genome_grow(g, tier, run_seed, log)` and mutation labels
  generated from the X-macro table.
- [ ] Add tests:
  - deterministic;
  - lineage is monotonic;
  - D is in the band, or the attempt limit was hit;
  - grown genomes stand;
  - a tier-4 castle can be toppled by a strong crown hit.

### Task 3: Run tiers and reward multiplier

**Steps:**

- [ ] Add `run_tier`.
- [ ] Add `castle_seed` and `castle` to `Run`.
- [ ] Change `run_start(Run*, uint32_t castle_seed)`.
- [ ] Make `run_next_island` grow the castle on odd islands (2t − 1, t ≥ 2).
- [ ] Apply the multiplier in `run_award`.
- [ ] Update the run tests and add tests for the tier, the multiplier and
  growth on odd islands only.

### Task 4: Placement, scatter, app and HUD

**Steps:**

- [ ] Add a `pad_radius` parameter to `placement_choose` and a
  `castle_radius` field to `Placement`.
- [ ] Make scatter's castle clearances `max(old, castle_radius + 5)`.
- [ ] App changes:
  - `run_start` with a seed from the time or the initial seed;
  - `castle_build` with `run.castle` and the facing yaw;
  - pad radius from `castle_footprint`;
  - the workshop preview of the next castle's mutations.
- [ ] HUD changes:
  - Status title `ISLAND N · TIER T`;
  - victory panel `Tier N ×M`;
  - workshop "Next castle" note.
- [ ] Visually check tier 1, 3 and 5 castles and the workshop preview, then
  update the README.
