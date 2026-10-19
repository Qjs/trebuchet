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
#include "world/range.h"
#include "world/run.h"
#include "world/scatter.h"
#include "world/settings.h"
#include "world/shot_log.h"
#include "world/trebuchet.h"

typedef enum HudScreen { HUD_SCREEN_MENU, HUD_SCREEN_PLAY } HudScreen;

typedef struct HudModel {
    HudScreen screen;
    bool paused;           /* play: the pause menu is up */
    bool campaign_complete; /* play: the campaign was just won (replaces the victory panel) */
    const Settings *settings;
    const Bests *bests;
    int best_flags;        /* BEST_* set by the run that just ended */
    bool web;              /* no Quit buttons in the browser */
    bool range;            /* play is the Range proving ground */
    float range_mass;
    float range_last;      /* m; < 0 none yet */
    float range_best;
    const b3Vec3 *range_markers; /* RANGE_MARKER_COUNT ground points */
    const Run *range_build;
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
    int nearest_stone;      /* stone that E would pick up, -1 none */
    float selected_mass;    /* stone on the arm (aiming), 0 none */
    float predicted_speed;  /* m/s at full power for the selected stone, 0 none */

    /* Shot graph: the latest shot's flight record (skipped when NULL or nearly empty) */
    const ShotLog *shot;
    bool show_shot_graph; /* G toggles */

    /* Run */
    const Run *run;             /* NULL on the error frame */
    bool workshop;              /* workshop screen: the workshop window replaces the island HUD */
    const RewardLine *rewards;  /* the island just won (victory panel) */
    int reward_count;
    bool rammed;                /* the island was won by ramming: nothing paid */
    int nearest_cache;          /* cache that E would open, -1 none */
    const CastleMutationLog *next_castle; /* workshop: mutations the next island's castle adds (count 0 = same castle) */
    bool show_caches;           /* Surveyor's Lens: caches near the rig on the minimap */
    float cache_reveal_radius;
} HudModel;

/* Clicks in the workshop and the menus, filled by hud_frame and acted on by the app. */
typedef struct HudActions {
    int buy;    /* UpgradeId, -1 none */
    int refund; /* UpgradeId, -1 none */
    bool sail;
    bool new_campaign;
    bool new_endless;
    bool new_range;
    bool range_rebuild; /* a sandbox level changed */
    bool range_reset;
    Run *range_build;   /* edited in place by the Range panel */
    float *range_mass;
    bool quit;
    bool resume;
    bool abandon;    /* pause menu: end the run, back to the main menu */
    bool keep_going; /* campaign complete: carry on as endless */
    bool to_menu;
    bool settings_changed; /* Options closed after edits: apply and save */
    Settings *settings;    /* edited in place by the Options window */
} HudActions;

typedef struct HudDebug {
    bool show;
    float time_scale;
    int seed_input;
    bool regenerate;    /* set by the panel; the app clears it after acting */
    TrebuchetSpec spec; /* applied on the next island */
    /* Run cheats; the request flags are cleared by the app after acting. */
    int tier_input;
    int castle_seed_input;
    bool jump_tier;  /* new island at the first island of tier_input, castle regrown from castle_seed_input */
    bool add_scrap;
    bool force_win;
} HudDebug;

bool hud_init(SDL_Window *window, SDL_GLContext gl, const char *glsl_version);
void hud_shutdown(void);
void hud_process_event(const SDL_Event *e);
bool hud_wants_mouse(void);
bool hud_wants_keyboard(void);
/* The Options window is up: it consumes Esc (closing itself) instead of the pause toggle. */
bool hud_options_open(void);
void hud_frame(const HudModel *m, HudDebug *debug, HudActions *act);

#ifdef __cplusplus
}
#endif

#endif
