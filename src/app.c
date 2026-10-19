#include "app.h"

#include "audio/rig_sound.h"
#include "physics/physics.h"
#include "platform/audio.h"
#include "platform/input.h"
#include "platform/storage.h"
#include "render/camera.h"
#include "render/capture.h"
#include "render/gl.h"
#include "render/mat4.h"
#include "render/meshgen.h"
#include "render/minimap.h"
#include "render/renderer.h"
#include "ui/hud.h"
#include "world/cargo.h"
#include "world/castle.h"
#include "world/island.h"
#include "world/match.h"
#include "world/placement.h"
#include "world/range.h"
#include "world/run.h"
#include "world/scatter.h"
#include "world/settings.h"
#include "world/shot_log.h"
#include "world/trebuchet.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_STEPS_PER_FRAME 5
#define MAX_SEED_ATTEMPTS 16
#define CAPTURE_FRAME 90

static const float AIM_ANGLE_RATE = 0.6f; /* rad/s while W/S held */
static const float POWER_CHARGE_SECONDS = 1.5f;
static const float GHOST_DASH = 2.0f; /* m of drawn path per dash */
static const float GHOST_GAP = 1.2f;  /* m between dashes */
static const float IMPACT_RING_RADIUS = 1.5f;

static const float COLOR_WHITE[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float COLOR_STONE[4] = {0.62f, 0.60f, 0.58f, 1.0f};
static const float COLOR_WOOD[4] = {0.55f, 0.36f, 0.20f, 1.0f};
static const float COLOR_WHEEL[4] = {0.30f, 0.20f, 0.12f, 1.0f};
static const float COLOR_ROCK[4] = {0.40f, 0.40f, 0.42f, 1.0f};
static const float COLOR_WATER[4] = {0.20f, 0.45f, 0.75f, 0.65f};
static const float COLOR_STONE_IN_RANGE[4] = {0.95f, 0.80f, 0.45f, 1.0f};
static const float COLOR_STONE_NEAREST[4] = {1.0f, 0.92f, 0.55f, 1.0f};
static const float COLOR_RING[4] = {1.0f, 0.9f, 0.5f, 0.8f};
static const float COLOR_TRACE[4] = {1.0f, 0.85f, 0.2f, 1.0f};
static const float COLOR_GHOST[4] = {0.92f, 0.95f, 1.0f, 0.6f};
static const float COLOR_IMPACT[4] = {1.0f, 0.45f, 0.3f, 0.9f};
static const float COLOR_CRATE[4] = {0.72f, 0.52f, 0.26f, 1.0f};
static const float COLOR_BANNER[4] = {0.85f, 0.15f, 0.12f, 1.0f};
static const float COLOR_MARKER_A[4] = {0.82f, 0.22f, 0.18f, 1.0f};
static const float COLOR_MARKER_B[4] = {0.92f, 0.90f, 0.86f, 1.0f};
static const float RANGE_BLOCK_DENSITY = 10.0f;
static const float RANGE_RELOAD_AFTER_IMPACT = 1.5f; /* s a landed stone lingers before the next loads */

static const float CRATE_HALF = 0.3f;

struct App {
    SDL_Window *window;
    SDL_GLContext gl;
    bool renderer_ready;
    bool hud_ready;
    bool audio_ready;
    RigSound rig_sound;
    Renderer renderer;
    Mesh cube;
    Mesh cylinder;
    Mesh sphere;
    Mesh water;
    Mesh terrain;
    Mesh scatter_mesh;
    unsigned int minimap_tex;
    ChaseCamera camera;
    InputState input;
    HudDebug debug;
    Island island;
    Physics physics;
    Placement placement;
    Castle castle;
    Trebuchet treb;
    Cargo cargo;
    Scatter scatter;
    int nearest_stone; /* stone E would pick up (in range, closer than any cache), or -1 */
    int nearest_cache; /* cache E would open (in range, closer than any stone), or -1 */
    Match match;
    ShotLog shot;
    Run run;
    IslandStats stats;  /* this island so far */
    float since_rig_touch; /* s since the rig last touched the castle (large when it never has) */
    bool island_paid;   /* run_award done for this island's win */
    RewardLine rewards[REWARD_COUNT];
    int reward_count;
    bool workshop;      /* between islands: no simulation, the workshop window is up */
    bool show_shot_graph;
    HudScreen screen;       /* main menu (world as a paused backdrop) or play */
    bool paused;            /* play: pause menu up, no simulation */
    bool campaign_complete; /* the campaign's last island was just won */
    bool run_recorded;      /* this island's end already went into the bests */
    int best_flags;         /* BEST_* from the run that just ended, for the panels */
    bool quit_requested;
    Settings settings;
    Bests bests;
    /* Range mode: a flat proving ground instead of an island (no castle, cargo or rewards). */
    bool range;
    RangeLayout range_layout;
    b3BodyId range_blocks[RANGE_MARKER_COUNT];
    Run range_build;      /* sandbox upgrade levels (only level[] is used) */
    float range_mass;     /* kg, the stone every shot loads */
    float range_last;     /* m, the last shot's distance; < 0 none yet */
    float range_best;
    bool range_measured;  /* the latest shot's distance is in */
    float range_impact_age;
    CastleMutationLog next_castle; /* workshop preview of the next island's castle growth */
    bool world_live;
    uint32_t last_seed; /* last seed app_new_match tried; R retries last_seed + 1 after a failure */
    float accumulator;
    float power;
    bool charging;
    ShotLaunch pending_launch; /* settings of the shot being fired, copied into the log at release */
    uint64_t last_ns;
    const char *capture_path; /* TREB_CAPTURE: dev frame capture */
    int frame_count;
};

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float key_axis(bool pos, bool neg) {
    return (pos ? 1.0f : 0.0f) - (neg ? 1.0f : 0.0f);
}

static Mesh upload_and_free(Vertex *v, int count) {
    if (!v) {
        return (Mesh){0}; /* meshgen allocation failed; draws of an empty mesh are skipped */
    }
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
    renderer_free_mesh(&a->scatter_mesh);
    minimap_free(&a->minimap_tex);
    rig_sound_reset(&a->rig_sound);
    a->world_live = false;
}

static bool app_new_match(App *a, uint32_t seed) {
    app_free_world(a);
    a->range = false;
    for (int attempt = 0; attempt < MAX_SEED_ATTEMPTS; ++attempt, ++seed) {
        IslandParams ip = island_default_params(seed);
        if (!island_generate(&a->island, &ip)) {
            continue;
        }
        float pad = fmaxf(PLACEMENT_DEFAULT_PAD, castle_footprint(&a->run.castle) + 2.0f);
        if (!placement_choose(&a->island, seed, pad, &a->placement)) {
            island_free(&a->island);
            continue;
        }
        if (!scatter_generate(&a->island, &a->placement, seed, &a->scatter)) {
            fprintf(stderr, "too few stones on island (seed %u)\n", seed);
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
        scatter_create_tree_bodies(&a->scatter, &a->physics);
        int n = 0;
        Vertex *v = meshgen_terrain(&a->island, &n);
        if (!v) {
            fprintf(stderr, "terrain mesh allocation failed (seed %u)\n", seed);
            physics_shutdown(&a->physics);
            island_free(&a->island);
            continue;
        }
        castle_build(&a->castle, &a->physics, &a->run.castle, a->placement.castle_base, a->placement.treb_yaw);
        TrebuchetSpec spec = run_spec(&a->debug.spec, &a->run);
        trebuchet_build(&a->treb, &a->physics, &spec, a->placement.treb_pos, a->placement.treb_yaw,
                        a->island.sea_level - 1.0f);
        cargo_init(&a->cargo, spec.cargo_capacity);
        a->nearest_stone = -1;
        a->nearest_cache = -1;
        a->stats = (IslandStats){0};
        a->since_rig_touch = 1e9f;
        a->island_paid = false;
        a->reward_count = 0;
        a->run_recorded = false;
        a->best_flags = 0;
        a->campaign_complete = false;
        match_start(&a->match, seed);
        a->terrain = upload_and_free(v, n);
        int sn = 0;
        Vertex *sv = meshgen_scatter(&a->scatter, &sn);
        a->scatter_mesh = upload_and_free(sv, sn);
        a->minimap_tex = minimap_upload(&a->island); /* 0 on failure: the minimap is just skipped */
        shot_log_clear(&a->shot);
        a->debug.seed_input = (int)seed;
        a->camera.snapped = false;
        a->accumulator = 0.0f;
        a->power = 0.0f;
        a->charging = false;
        a->world_live = true;
        a->last_seed = seed;
        return true;
    }
    a->last_seed = seed - 1u;
    fprintf(stderr, "failed to generate a playable island after %d seeds\n", MAX_SEED_ATTEMPTS);
    return false;
}

/* Called after each physics step: a release starts a new flight record, which samples until the stone despawns. */
static void record_shot(App *a) {
    const Trebuchet *t = &a->treb;
    if (t->just_released) {
        float g = -b3World_GetGravity(a->physics.world).y;
        shot_log_begin(&a->shot, b3Body_GetMass(t->stone), g, PHYSICS_DT);
        a->shot.launch = a->pending_launch;
    }
    if (t->stone_in_flight) {
        shot_log_record(&a->shot, b3Body_GetPosition(t->stone), b3Body_GetLinearVelocity(t->stone));
    } else {
        shot_log_end(&a->shot);
    }
}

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

/* W/S: launch elevation (90 deg - release_angle, so W raises the arc by lowering the release angle).
 * A/D: rotate the braced rig. */
static void aim_controls(App *a, float dt, float fwd, float side, TrebuchetInput *ti) {
    a->treb.release_angle =
        clampf(a->treb.release_angle - fwd * AIM_ANGLE_RATE * dt, TREB_RELEASE_MIN, TREB_RELEASE_MAX);
    ti->aim_yaw_nudge = side;
}

/* Space/LMB charges while held (once a stone is loaded and the legs are planted) and fires on release.
 * True when the trebuchet accepted the shot. */
static bool charge_and_fire(App *a, float dt) {
    const InputState *in = &a->input;
    bool fire_held = in->space_down || in->lmb_down;
    if (fire_held && (a->charging || (a->treb.stone_loaded && trebuchet_legs_planted(&a->treb)))) {
        a->charging = true;
        a->power = fminf(a->power + dt / POWER_CHARGE_SECONDS, 1.0f);
        return false;
    }
    if (!a->charging) {
        return false;
    }
    bool fired = trebuchet_fire(&a->treb, a->power);
    if (fired) {
        a->pending_launch = (ShotLaunch){
            .elevation_deg = 90.0f - a->treb.release_angle * (180.0f / B3_PI),
            .power = fmaxf(a->power, 0.2f), /* trebuchet_fire's floor */
            .mass = a->treb.stone_mass,
            .yaw = trebuchet_yaw(&a->treb),
            .pos = trebuchet_predict_release_point(&a->treb),
        };
    }
    a->charging = false;
    a->power = 0.0f;
    return fired;
}

/* ---- Range mode ---- */

static b3Vec3 range_block_center(const App *a, int k) {
    b3Vec3 m = a->range_layout.markers[k];
    return (b3Vec3){m.x, m.y + RANGE_BLOCK_HALF_Y + 0.01f, m.z};
}

/* R on the range: slabs back up, rig back to its mark, the stone in hand reloaded. */
static void range_reset(App *a) {
    for (int k = 0; k < RANGE_MARKER_COUNT; ++k) {
        b3Body_SetTransform(a->range_blocks[k], range_block_center(a, k), b3Quat_identity);
        b3Body_SetLinearVelocity(a->range_blocks[k], b3Vec3_zero);
        b3Body_SetAngularVelocity(a->range_blocks[k], b3Vec3_zero);
    }
    if (a->treb.stone_loaded) {
        trebuchet_unload_stone(&a->treb);
    }
    trebuchet_despawn_stone(&a->treb);
    trebuchet_reset_pose(&a->treb, a->range_layout.treb_pos, a->range_layout.treb_yaw);
    a->charging = false;
    a->power = 0.0f;
}

/* Builds the proving ground with the sandbox build. */
static bool app_new_range(App *a) {
    app_free_world(a);
    if (!range_make_field(&a->island)) {
        return false;
    }
    a->range_layout = range_layout(&a->island);
    const RangeLayout *l = &a->range_layout;
    a->placement = (Placement){.castle_base = l->markers[RANGE_MARKER_COUNT - 1], .treb_pos = l->treb_pos,
                               .treb_yaw = l->treb_yaw};
    a->scatter = (Scatter){0};
    a->castle = (Castle){0};
    physics_init(&a->physics);
    TerrainDesc td = island_terrain_desc(&a->island);
    int n = 0;
    Vertex *v = physics_create_terrain(&a->physics, &td) ? meshgen_terrain(&a->island, &n) : NULL;
    if (!v) {
        physics_shutdown(&a->physics);
        island_free(&a->island);
        return false;
    }
    TrebuchetSpec spec = run_spec(&a->debug.spec, &a->range_build);
    trebuchet_build(&a->treb, &a->physics, &spec, l->treb_pos, l->treb_yaw, a->island.sea_level - 1.0f);
    b3Vec3 half = {RANGE_BLOCK_HALF_X, RANGE_BLOCK_HALF_Y, RANGE_BLOCK_HALF_Z};
    for (int k = 0; k < RANGE_MARKER_COUNT; ++k) {
        a->range_blocks[k] =
            physics_create_box(&a->physics, range_block_center(a, k), b3Quat_identity, half, RANGE_BLOCK_DENSITY, 0.8f, true);
    }
    cargo_init(&a->cargo, spec.cargo_capacity);
    a->nearest_stone = -1;
    a->nearest_cache = -1;
    match_start(&a->match, a->match.seed);
    a->match.state = MATCH_AIMING; /* braced for good: no driving, no win or loss */
    a->terrain = upload_and_free(v, n);
    a->minimap_tex = minimap_upload(&a->island);
    shot_log_clear(&a->shot);
    a->camera.snapped = false;
    a->accumulator = 0.0f;
    a->power = 0.0f;
    a->charging = false;
    a->range = true;
    a->range_last = -1.0f;
    a->range_best = -1.0f;
    a->range_measured = true;
    a->world_live = true;
    return true;
}

/* Range: stationary aiming, unlimited stones of range_mass, distances from the first impact. */
static void update_range(App *a, float dt) {
    const InputState *in = &a->input;
    if (in->r_pressed) {
        range_reset(a);
    }
    if (!a->charging && (in->q_pressed || in->e_pressed)) {
        float step = in->e_pressed ? RANGE_MASS_STEP : -RANGE_MASS_STEP;
        a->range_mass = clampf(a->range_mass + step, RANGE_MASS_MIN, RANGE_MASS_MAX);
    }
    if (!a->charging && a->treb.stone_loaded && a->treb.stone_mass != a->range_mass) {
        trebuchet_unload_stone(&a->treb); /* Q/E or the slider changed it: reload at the new mass */
    }
    TrebuchetInput ti = {.brace = true};
    aim_controls(a, dt, key_axis(in->key_w, in->key_s), key_axis(in->key_a, in->key_d), &ti);
    charge_and_fire(a, dt);

    a->accumulator += dt;
    int steps = 0;
    while (a->accumulator >= PHYSICS_DT && steps < MAX_STEPS_PER_FRAME) {
        trebuchet_apply_input(&a->treb, &ti, PHYSICS_DT);
        physics_step(&a->physics, PHYSICS_DT);
        trebuchet_update(&a->treb, PHYSICS_DT);
        record_shot(a);
        if (a->treb.just_released) {
            a->range_measured = false;
            a->range_impact_age = 0.0f;
        }
        a->accumulator -= PHYSICS_DT;
        ++steps;
    }
    if (steps == MAX_STEPS_PER_FRAME) {
        a->accumulator = 0.0f;
    }
    if (a->treb.stone_in_flight && a->shot.impact >= 0 && (a->range_impact_age += dt) > RANGE_RELOAD_AFTER_IMPACT) {
        trebuchet_despawn_stone(&a->treb);
        shot_log_end(&a->shot);
    }
    if (!a->range_measured && !a->shot.recording && a->shot.count > 0) {
        a->range_last = range_shot_distance(&a->shot, a->range_layout.treb_pos);
        a->range_best = fmaxf(a->range_best, a->range_last);
        a->range_measured = true;
    }
    if (!a->treb.stone_loaded && !a->treb.stone_in_flight) {
        trebuchet_load_stone(&a->treb, a->range_mass); /* no-op until the arm is cocked */
    }
}

/* Mid-island R: the rig goes back upright to the island's spawn; cargo, island and timer are kept. */
static void rescue_rig(App *a) {
    if (a->treb.stone_loaded) {
        trebuchet_unload_stone(&a->treb); /* the stone stays in the cargo */
    }
    trebuchet_reset_pose(&a->treb, a->placement.treb_pos, a->placement.treb_yaw);
    rig_sound_reset(&a->rig_sound); /* the teleport is not a bump */
    match_rescue(&a->match);
    a->charging = false;
    a->power = 0.0f;
    a->camera.snapped = false;
}

/* E targets whichever of the nearest stone and nearest cache in range is closer. */
static void find_pickup_targets(App *a, b3Vec3 chassis) {
    float r = a->treb.spec.pickup_radius;
    a->nearest_stone = scatter_nearest_stone(&a->scatter, chassis, r);
    a->nearest_cache = scatter_nearest_cache(&a->scatter, chassis, r);
    if (a->nearest_stone >= 0 && a->nearest_cache >= 0) {
        b3Vec3 sp = a->scatter.stones[a->nearest_stone].pos;
        b3Vec3 cp = a->scatter.caches[a->nearest_cache].pos;
        float ds = hypotf(sp.x - chassis.x, sp.z - chassis.z);
        float dc = hypotf(cp.x - chassis.x, cp.z - chassis.z);
        if (dc < ds) {
            a->nearest_stone = -1;
        } else {
            a->nearest_cache = -1;
        }
    }
}

static void save_settings(const App *a) {
    char buf[1024];
    settings_write(&a->settings, &a->bests, buf, sizeof buf);
    if (!storage_save(buf)) {
        fprintf(stderr, "could not save settings\n");
    }
}

/* An endless run ended (defeat or abandon): record it once. */
static void record_endless(App *a) {
    if (a->run.mode == RUN_ENDLESS && !a->run_recorded) {
        a->best_flags = bests_endless(&a->bests, a->run.island, a->run.score);
        a->run_recorded = true;
        save_settings(a);
    }
}

/* First frame of a win: pay the island into the run. */
static void pay_island(App *a) {
    IslandStats *st = &a->stats;
    st->toppled_by_first = st->shots_fired == 1;
    b3Vec3 from = a->shot.launch.pos;
    b3Vec3 to = a->placement.castle_base;
    st->topple_shot_range = st->shots_fired > 0 ? hypotf(to.x - from.x, to.z - from.z) : 0.0f;
    st->stones_in_cargo = a->cargo.count;
    st->rammed = a->since_rig_touch <= RUN_RAM_GRACE_SECONDS;
    a->reward_count = run_award(&a->run, st, a->rewards);
    a->island_paid = true;
    if (run_campaign_won(&a->run)) {
        a->campaign_complete = true;
        a->best_flags = bests_campaign_clear(&a->bests, a->run.score);
        save_settings(a);
    }
}

/* Leaves the campaign-complete screen into endless: the workshop, then island 13 onward. */
static void keep_going(App *a) {
    run_keep_going(&a->run);
    a->campaign_complete = false;
    run_begin_visit(&a->run);
    run_preview_next_castle(&a->run, &a->next_castle);
    a->workshop = true;
}

static bool rig_touches_castle(const App *a) {
    const Trebuchet *t = &a->treb;
    bool touch = castle_touches(&a->castle, t->chassis) || castle_touches(&a->castle, t->arm);
    for (int i = 0; i < 4 && !touch; ++i) {
        touch = castle_touches(&a->castle, t->wheels[i]);
    }
    return touch;
}

static void update_world(App *a, float dt) {
    const InputState *in = &a->input;
    MatchState s = a->match.state;
    if (in->r_pressed && match_can_restart(&a->match)) {
        if (s == MATCH_WON && a->campaign_complete) {
            keep_going(a);
        } else if (s == MATCH_WON) {
            run_begin_visit(&a->run);
            run_preview_next_castle(&a->run, &a->next_castle);
            a->workshop = true;
        } else if (s == MATCH_LOST) {
            run_start(&a->run, a->match.seed + 1u, a->run.mode); /* defeat ends the run */
            app_new_match(a, a->match.seed + 1u);
        } else {
            rescue_rig(a);
        }
        return;
    }

    MatchInput mi = {0};
    bool steerable = s == MATCH_DRIVING || s == MATCH_AIMING;
    b3Vec3 chassis = b3Body_GetPosition(a->treb.chassis);
    if (steerable) {
        find_pickup_targets(a, chassis);
    } else {
        a->nearest_stone = -1;
        a->nearest_cache = -1;
    }
    if (in->e_pressed && a->nearest_cache >= 0) {
        scatter_remove_cache(&a->scatter, a->nearest_cache);
        ++a->stats.caches_found;
        find_pickup_targets(a, chassis);
    } else if (in->e_pressed && a->nearest_stone >= 0 &&
               cargo_add(&a->cargo, a->scatter.stones[a->nearest_stone].mass)) {
        scatter_remove_stone(&a->scatter, a->nearest_stone);
        find_pickup_targets(a, chassis);
    }
    if (s != MATCH_WON && s != MATCH_LOST) {
        a->stats.seconds += dt;
    }

    mi.brace_toggled = steerable && in->x_pressed;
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
        aim_controls(a, dt, fwd, side, &ti);
        if (in->q_pressed && a->cargo.count > 1 && a->treb.stone_loaded && !a->charging) {
            if (trebuchet_unload_stone(&a->treb)) {
                cargo_cycle(&a->cargo);
            }
        }
        mi.fire_pressed = charge_and_fire(a, dt);
    }

    a->accumulator += dt;
    int steps = 0;
    while (a->accumulator >= PHYSICS_DT && steps < MAX_STEPS_PER_FRAME) {
        trebuchet_apply_input(&a->treb, &ti, PHYSICS_DT);
        physics_step(&a->physics, PHYSICS_DT);
        trebuchet_update(&a->treb, PHYSICS_DT);
        record_shot(a);
        if (a->treb.just_released) {
            cargo_take_selected(&a->cargo);
            ++a->stats.shots_fired;
        }
        mi.stone_released |= a->treb.just_released;
        castle_update(&a->castle);
        a->since_rig_touch = rig_touches_castle(a) ? 0.0f : a->since_rig_touch + PHYSICS_DT;
        mi.castle_toppled |= castle_is_toppled(&a->castle);
        a->accumulator -= PHYSICS_DT;
        ++steps;
    }
    if (steps == MAX_STEPS_PER_FRAME) {
        a->accumulator = 0.0f;
    }

    mi.stone_active = a->treb.stone_in_flight;
    mi.ammo_left = a->cargo.count;
    mi.stones_remaining = a->scatter.stone_count;
    mi.trebuchet_sunk = trebuchet_is_sunk(&a->treb);
    match_update(&a->match, &mi, dt);
    if (a->match.state == MATCH_WON && !a->island_paid) {
        pay_island(a);
    }
    if (a->match.state == MATCH_LOST) {
        record_endless(a);
    }

    sync_loaded_stone(a);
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
    renderer_draw(&a->renderer, &a->scatter_mesh, model, COLOR_WHITE);

    bool show_range = a->match.state == MATCH_DRIVING || a->match.state == MATCH_AIMING;
    b3Vec3 chassis = b3Body_GetPosition(a->treb.chassis);
    float pr = a->treb.spec.pickup_radius;
    for (int i = 0; i < a->scatter.stone_count; ++i) {
        const ScatterStone *st = &a->scatter.stones[i];
        float r = trebuchet_stone_radius(&a->treb.spec, st->mass);
        const float *tint = COLOR_ROCK;
        if (show_range) {
            float dx = st->pos.x - chassis.x;
            float dz = st->pos.z - chassis.z;
            if (i == a->nearest_stone) {
                tint = COLOR_STONE_NEAREST;
            } else if (dx * dx + dz * dz <= pr * pr) {
                tint = COLOR_STONE_IN_RANGE;
            }
        }
        float sm[16];
        mat4_from_transform(sm, (b3Vec3){st->pos.x, st->pos.y + 0.7f * r, st->pos.z}, b3Quat_identity,
                            (b3Vec3){r, r, r});
        renderer_draw(&a->renderer, &a->sphere, sm, tint);
    }

    for (int i = 0; i < a->scatter.cache_count; ++i) {
        const ScatterCache *c = &a->scatter.caches[i];
        float cm[16];
        mat4_from_transform(cm, (b3Vec3){c->pos.x, c->pos.y + CRATE_HALF, c->pos.z}, b3Quat_identity,
                            (b3Vec3){CRATE_HALF, CRATE_HALF, CRATE_HALF});
        renderer_draw(&a->renderer, &a->cube, cm, show_range && i == a->nearest_cache ? COLOR_STONE_NEAREST : COLOR_CRATE);
    }
    for (int k = 0; a->range && k < RANGE_MARKER_COUNT; ++k) {
        b3Vec3 half = {RANGE_BLOCK_HALF_X, RANGE_BLOCK_HALF_Y, RANGE_BLOCK_HALF_Z};
        draw_part(a, &a->cube, b3Body_GetTransform(a->range_blocks[k]), b3Transform_identity, half,
                  (k & 1) ? COLOR_MARKER_B : COLOR_MARKER_A);
    }
    for (int i = 0; i < a->castle.block_count; ++i) {
        const CastleBlock *b = &a->castle.blocks[i];
        draw_part(a, &a->cube, b3Body_GetTransform(b->body), b->local, b->half,
                  b->kind == CASTLE_BANNER ? COLOR_BANNER : (b->kind == CASTLE_WOOD ? COLOR_WOOD : COLOR_STONE));
    }
    for (int i = 0; i < a->treb.part_count; ++i) {
        const TrebPart *p = &a->treb.parts[i];
        bool wheel = p->kind == TREB_PART_WHEEL;
        draw_part(a, wheel ? &a->cylinder : &a->cube, b3Body_GetTransform(p->body), p->local, p->half,
                  wheel ? COLOR_WHEEL : COLOR_WOOD);
    }
    if (B3_IS_NON_NULL(a->treb.stone)) {
        float r = a->treb.stone_radius;
        draw_part(a, &a->sphere, b3Body_GetTransform(a->treb.stone), b3Transform_identity, (b3Vec3){r, r, r},
                  COLOR_ROCK);
    }
}

/* The latest shot's recorded path. In flight it traces solid; afterwards it stays as a dashed ghost up
 * to its first impact (ringed). There is no predicted arc: the ghost is the only aiming reference. */
static void draw_shot_path(App *a) {
    static float pts[SHOT_LOG_CAPACITY * 2 * 3];
    const ShotLog *s = &a->shot;
    if (s->count < 2) {
        return;
    }
    int n = 0;
    if (s->recording) {
        for (int i = 0; i < s->count; ++i, ++n) {
            pts[n * 3 + 0] = s->samples[i].pos.x;
            pts[n * 3 + 1] = s->samples[i].pos.y;
            pts[n * 3 + 2] = s->samples[i].pos.z;
        }
        renderer_draw_line_strip(&a->renderer, pts, n, COLOR_TRACE);
    } else {
        int end = s->impact >= 0 ? s->impact : s->count - 1;
        float along = 0.0f;
        for (int i = 1; i <= end; ++i) {
            b3Vec3 p0 = s->samples[i - 1].pos;
            b3Vec3 p1 = s->samples[i].pos;
            if (fmodf(along, GHOST_DASH + GHOST_GAP) < GHOST_DASH) {
                pts[n * 3 + 0] = p0.x;
                pts[n * 3 + 1] = p0.y;
                pts[n * 3 + 2] = p0.z;
                pts[n * 3 + 3] = p1.x;
                pts[n * 3 + 4] = p1.y;
                pts[n * 3 + 5] = p1.z;
                n += 2;
            }
            along += b3Distance(p0, p1);
        }
        renderer_draw_lines(&a->renderer, pts, n, COLOR_GHOST);
    }

    int hit = s->impact >= 0 ? s->impact : (s->recording ? -1 : s->count - 1);
    if (hit < 0) {
        return;
    }
    enum { SEGMENTS = 32 };
    b3Vec3 c = s->samples[hit].pos;
    for (int i = 0; i <= SEGMENTS; ++i) {
        float ang = 2.0f * B3_PI * (float)i / (float)SEGMENTS;
        pts[i * 3 + 0] = c.x + IMPACT_RING_RADIUS * cosf(ang);
        pts[i * 3 + 1] = c.y + 0.1f;
        pts[i * 3 + 2] = c.z + IMPACT_RING_RADIUS * sinf(ang);
    }
    renderer_draw_line_strip(&a->renderer, pts, SEGMENTS + 1, COLOR_IMPACT);
}

static void draw_pickup_ring(App *a) {
    if (a->match.state != MATCH_DRIVING) {
        return;
    }
    enum { SEGMENTS = 48 };
    b3Vec3 c = b3Body_GetPosition(a->treb.chassis);
    float R = a->treb.spec.pickup_radius;
    float pts[(SEGMENTS + 1) * 3];
    for (int i = 0; i <= SEGMENTS; ++i) {
        float ang = 2.0f * B3_PI * (float)i / (float)SEGMENTS;
        float x = c.x + R * cosf(ang);
        float z = c.z + R * sinf(ang);
        pts[i * 3 + 0] = x;
        pts[i * 3 + 1] = island_height_at(&a->island, x, z) + 0.15f;
        pts[i * 3 + 2] = z;
    }
    renderer_draw_line_strip(&a->renderer, pts, SEGMENTS + 1, COLOR_RING);
}

static void draw_water(App *a) {
    float model[16];
    mat4_identity(model);
    renderer_draw(&a->renderer, &a->water, model, COLOR_WATER);
}

static HudModel hud_model(const App *a, const float *view_proj) {
    b3Vec3 c = b3Body_GetPosition(a->treb.chassis);
    float dx = a->placement.castle_base.x - c.x;
    float dz = a->placement.castle_base.z - c.z;
    return (HudModel){
        .state = a->match.state,
        .lose_reason = a->match.lose_reason,
        .seed = a->match.seed,
        .distance_m = sqrtf(dx * dx + dz * dz),
        .power = a->power,
        .charging = a->charging,
        .legs_planted = trebuchet_legs_planted(&a->treb),
        .elevation_deg = 90.0f - a->treb.release_angle * (180.0f / B3_PI),
        .island = &a->island,
        .minimap_tex = a->minimap_tex,
        .treb_pos = c,
        .treb_yaw = trebuchet_yaw(&a->treb),
        .castle_pos = a->placement.castle_base,
        .stone_in_flight = a->treb.stone_in_flight,
        .stone_pos = a->treb.stone_in_flight ? b3Body_GetPosition(a->treb.stone) : c,
        .shot = &a->shot,
        .show_shot_graph = a->show_shot_graph,
        .cargo = &a->cargo,
        .scatter = &a->scatter,
        .view_proj = view_proj,
        .pickup_radius = a->treb.spec.pickup_radius,
        .nearest_stone = a->nearest_stone,
        .selected_mass = a->treb.stone_loaded ? a->treb.stone_mass : 0.0f,
        .predicted_speed =
            a->treb.stone_loaded ? b3Length(trebuchet_predict_release_velocity(&a->treb, 1.0f)) : 0.0f,
        .run = &a->run,
        .workshop = a->workshop,
        .screen = a->screen,
        .paused = a->paused,
        .campaign_complete = a->campaign_complete,
        .settings = &a->settings,
        .bests = &a->bests,
        .best_flags = a->best_flags,
        .range = a->range,
        .range_mass = a->range_mass,
        .range_last = a->range_last,
        .range_best = a->range_best,
        .range_markers = a->range_layout.markers,
        .range_build = &a->range_build,
#ifdef __EMSCRIPTEN__
        .web = true,
#endif
        .rewards = a->rewards,
        .next_castle = &a->next_castle,
        .reward_count = a->reward_count,
        .rammed = a->stats.rammed,
        .nearest_cache = a->nearest_cache,
        .show_caches = a->run.level[UPG_LENS] > 0,
        .cache_reveal_radius = run_lens_reveal(&a->run),
    };
}

/* Draws the HUD, then captures (TREB_CAPTURE) or swaps. Returns false when the app should quit. */
static bool finish_frame(App *a, const HudModel *hm, int w, int h, HudActions *act) {
    hud_frame(hm, &a->debug, act);
    ++a->frame_count;
    if (a->capture_path && a->frame_count == CAPTURE_FRAME) {
        if (capture_write_ppm(a->capture_path, w, h)) {
            printf("captured %s\n", a->capture_path);
        } else {
            fprintf(stderr, "capture to %s failed\n", a->capture_path);
        }
        return false;
    }
    SDL_GL_SwapWindow(a->window);
    return true;
}

static void window_size(App *a, int *w, int *h) {
    SDL_GetWindowSizeInPixels(a->window, w, h);
    if (*h < 1) {
        *h = 1;
    }
}

/* No live world: clear the screen and show the error overlay (and the debug panel if open). */
static bool render_error_frame(App *a) {
    int w = 0;
    int h = 0;
    window_size(a, &w, &h);
    float vp[16];
    mat4_identity(vp);
    renderer_begin(&a->renderer, w, h, vp);
    HudModel hm = {.world_error = true};
    HudActions act = {.buy = -1, .refund = -1};
    return finish_frame(a, &hm, w, h, &act);
}

/* Workshop clicks (and Enter to sail). Sailing builds the next island with the new build. */
static void apply_workshop(App *a, const HudActions *act) {
    if (act->buy >= 0) {
        run_buy(&a->run, (UpgradeId)act->buy);
    }
    if (act->refund >= 0) {
        run_refund(&a->run, (UpgradeId)act->refund);
    }
    if (act->sail || a->input.enter_pressed) {
        run_next_island(&a->run, NULL);
        a->workshop = false;
        app_new_match(a, a->match.seed + 1u);
    }
}

static void apply_display_settings(App *a) {
    SDL_SetWindowFullscreen(a->window, a->settings.fullscreen); /* the browser may refuse without a click */
}

/* Starts a fresh run of mode on a new island and enters play. */
static void start_run(App *a, RunMode mode) {
    uint32_t seed = a->match.seed + 1u;
    run_start(&a->run, seed, mode);
    a->workshop = false;
    a->paused = false;
    a->screen = HUD_SCREEN_PLAY;
    camera_init(&a->camera);
    app_new_match(a, seed);
}

static void start_range(App *a) {
    a->workshop = false;
    a->paused = false;
    a->campaign_complete = false;
    a->screen = HUD_SCREEN_PLAY;
    camera_init(&a->camera);
    if (!app_new_range(a)) {
        fprintf(stderr, "could not build the range\n");
    }
}

static void to_menu(App *a) {
    a->screen = HUD_SCREEN_MENU;
    a->paused = false;
    a->workshop = false;
    a->campaign_complete = false;
    a->camera.snapped = false;
}

/* Main menu, pause menu, Options and campaign-complete clicks. */
static void apply_menus(App *a, const HudActions *act) {
    if (act->settings_changed) {
        apply_display_settings(a);
        save_settings(a);
    }
    if (act->new_campaign || act->new_endless) {
        start_run(a, act->new_campaign ? RUN_CAMPAIGN : RUN_ENDLESS);
    } else if (act->new_range || (a->range && act->range_rebuild)) {
        start_range(a); /* a build change rebuilds the rig and resets the field */
    } else if (a->range && act->range_reset) {
        range_reset(a);
    } else if (act->resume) {
        a->paused = false;
    } else if (act->abandon) {
        if (!a->range) {
            record_endless(a);
        }
        to_menu(a);
    } else if (act->keep_going || (a->campaign_complete && a->input.enter_pressed && !a->paused)) {
        keep_going(a);
    } else if (act->to_menu) {
        to_menu(a);
    }
    if (act->quit) {
        a->quit_requested = true;
    }
}

/* Returns false when the app should quit (after a TREB_CAPTURE capture). */
static bool render_frame(App *a, float dt) {
    int w = 0;
    int h = 0;
    window_size(a, &w, &h);
    bool playing = a->screen == HUD_SCREEN_PLAY && !a->paused;
    if (playing && a->input.rmb_down) {
        float sens = a->settings.orbit_sensitivity;
        float invert = a->settings.invert_orbit_y ? -1.0f : 1.0f;
        camera_orbit(&a->camera, a->input.mouse_dx * sens, a->input.mouse_dy * sens * invert);
    }
    if (playing && a->input.wheel != 0.0f) {
        camera_zoom(&a->camera, a->input.wheel * a->settings.zoom_speed);
    }
    if (a->screen == HUD_SCREEN_MENU) {
        /* Attract view: a slow orbit around the castle. */
        a->camera.yaw_offset += 0.08f * dt;
        a->camera.distance = 110.0f;
        a->camera.pitch = 0.42f;
        b3Vec3 focus = a->placement.castle_base;
        focus.y += 12.0f;
        camera_update(&a->camera, focus, 0.0f, dt);
    } else {
        b3Vec3 focus =
            a->treb.stone_in_flight ? b3Body_GetPosition(a->treb.stone) : b3Body_GetPosition(a->treb.chassis);
        camera_update(&a->camera, focus, trebuchet_yaw(&a->treb), dt);
    }

    float vp[16];
    camera_view_proj(&a->camera, (float)w / (float)h, vp);
    renderer_begin(&a->renderer, w, h, vp);
    draw_world(a);
    draw_shot_path(a);
    draw_pickup_ring(a);
    draw_water(a);

    HudModel hm = hud_model(a, vp);
    HudActions act = {.buy = -1, .refund = -1, .settings = &a->settings, .range_build = &a->range_build,
                      .range_mass = &a->range_mass};
    bool keep_running = finish_frame(a, &hm, w, h, &act);
    apply_menus(a, &act);
    if (a->workshop && a->screen == HUD_SCREEN_PLAY && !a->paused) {
        apply_workshop(a, &act);
    }
    return keep_running;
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
    a->audio_ready = audio_init(); /* without a device the game runs silent */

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
    run_start(&a->run, seed, RUN_CAMPAIGN);
    run_start(&a->range_build, 0u, RUN_ENDLESS);
    a->range_mass = RANGE_MASS_DEFAULT;
    a->settings = settings_default();
    char saved[1024];
    if (storage_load(saved, sizeof saved)) {
        settings_parse(saved, &a->settings, &a->bests);
    }
    a->show_shot_graph = a->settings.show_shot_graph;
    a->screen = HUD_SCREEN_MENU;
    a->debug = (HudDebug){.show = false, .time_scale = 1.0f, .seed_input = (int)seed,
                          .regenerate = false, .spec = trebuchet_default_spec(),
                          .tier_input = 1, .castle_seed_input = (int)seed};
    if (!app_new_match(a, seed)) {
        /* Stay alive with world_live = false: the error overlay offers R (next seed) and F1 (regenerate). */
        fprintf(stderr, "starting without a world; press R for the next seed\n");
    }
    apply_display_settings(a);
    a->capture_path = getenv("TREB_CAPTURE");
    a->last_ns = SDL_GetTicksNS();
    return a;
}

void app_destroy(App *a) {
    if (!a) {
        return;
    }
    if (a->audio_ready) {
        audio_shutdown();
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

/* Wheels and arm sound only while the rig is simulating; menus, pause and the workshop glide to silence. */
static void update_audio(App *a, float dt) {
    if (!a->audio_ready) {
        return;
    }
    RigSoundFrame f = {0};
    bool simulating = a->world_live && a->screen == HUD_SCREEN_PLAY && !a->paused && !a->workshop;
    if (simulating) {
        rig_sound_update(&a->rig_sound, &a->treb, dt, &f);
    } else {
        rig_sound_reset(&a->rig_sound);
    }
    f.params.volume = a->settings.master_volume * a->settings.sfx_volume;
    audio_update(&f.params, f.bump, f.groan);
}

bool app_frame(App *a) {
    input_begin_frame(&a->input);
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        hud_process_event(&e);
        input_handle_event(&a->input, &e, hud_wants_mouse(), hud_wants_keyboard());
    }
    if (a->input.quit || a->quit_requested) {
        return false;
    }

    uint64_t now = SDL_GetTicksNS();
    float dt = (float)((double)(now - a->last_ns) * 1e-9);
    a->last_ns = now;
    dt = clampf(dt, 0.0f, 0.1f);

    if (a->input.f1_pressed) {
        a->debug.show = !a->debug.show;
    }
    if (a->input.g_pressed) {
        a->show_shot_graph = !a->show_shot_graph;
    }
    if (a->input.escape_pressed && a->screen == HUD_SCREEN_PLAY && a->world_live && !hud_options_open()) {
        a->paused = !a->paused;
    }
    if (a->debug.regenerate) {
        a->debug.regenerate = false;
        app_new_match(a, (uint32_t)a->debug.seed_input);
    }
    if (a->debug.jump_tier) {
        a->debug.jump_tier = false;
        a->run.castle_seed = (uint32_t)a->debug.castle_seed_input;
        run_jump_to_tier(&a->run, a->debug.tier_input);
        a->workshop = false;
        app_new_match(a, a->match.seed + 1u);
    }
    if (a->debug.add_scrap) {
        a->debug.add_scrap = false;
        a->run.scrap += 500;
    }
    if (a->debug.force_win) {
        a->debug.force_win = false;
        if (a->world_live && !a->workshop && a->match.state != MATCH_WON) {
            a->match.state = MATCH_WON;
            pay_island(a);
        }
    }
    if (!a->world_live && a->input.r_pressed) {
        app_new_match(a, a->last_seed + 1u);
    } else if (a->world_live && a->range && a->screen == HUD_SCREEN_PLAY && !a->paused) {
        update_range(a, dt * a->debug.time_scale);
    } else if (a->world_live && !a->workshop && a->screen == HUD_SCREEN_PLAY && !a->paused) {
        update_world(a, dt * a->debug.time_scale); /* an R restart inside may fail and free the world */
    }
    update_audio(a, dt * a->debug.time_scale);
    return a->world_live ? render_frame(a, dt) : render_error_frame(a);
}
