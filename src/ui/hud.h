#ifndef TREB_UI_HUD_H
#define TREB_UI_HUD_H

#include <SDL3/SDL.h>
#include <box3d/box3d.h> /* C++-safe on its own (B3_API is extern "C"); its C++ operators must stay outside extern "C" */
#include <stdbool.h>
#include <stdint.h>

/* The core headers have no extern "C" guards; wrap them so hud.cpp links against the C symbols. */
#ifdef __cplusplus
extern "C" {
#endif

#include "world/cargo.h"
#include "world/island.h"
#include "world/match.h"
#include "world/scatter.h"
#include "world/shot_log.h"
#include "world/trebuchet.h"

typedef struct HudModel {
    MatchState state;
    LoseReason lose_reason;
    uint32_t seed;
    float distance_m;
    float power;
    bool charging;
    bool legs_planted; /* outriggers fully down: firing allowed */
    float elevation_deg; /* launch elevation = 90 deg - arm release angle */
    bool world_error;    /* no playable island: only the error overlay and debug panel are drawn */

    /* Minimap (skipped when island is NULL or minimap_tex is 0) */
    const Island *island;
    unsigned int minimap_tex;
    b3Vec3 treb_pos;
    float treb_yaw; /* trebuchet_yaw convention: atan2(forward.x, forward.z) */
    b3Vec3 castle_pos;
    bool stone_in_flight;
    b3Vec3 stone_pos;

    const Cargo *cargo;     /* NULL on the error frame */
    const Scatter *scatter; /* minimap stones + labels */
    const float *view_proj; /* column-major 4x4 for projecting labels; NULL = no labels */
    float pickup_radius;
    int nearest_stone;      /* -1 none */
    float selected_mass;    /* stone on the arm (aiming), 0 none */
    float predicted_speed;  /* m/s at full power for the selected stone, 0 none */

    /* Shot graph: the latest shot's flight record (skipped when NULL or nearly empty) */
    const ShotLog *shot;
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
