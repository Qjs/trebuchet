#ifndef TREB_WORLD_MATCH_H
#define TREB_WORLD_MATCH_H

#include <stdbool.h>
#include <stdint.h>

#define MATCH_GRACE_SECONDS 3.0f

typedef enum MatchState { MATCH_DRIVING, MATCH_AIMING, MATCH_FIRING, MATCH_FLIGHT, MATCH_WON, MATCH_LOST } MatchState;

typedef enum LoseReason { LOSE_NONE, LOSE_OUT_OF_AMMO, LOSE_SUNK } LoseReason;

/* Everything the rules need for one frame; filled by the app from input + simulation. */
typedef struct MatchInput {
    bool brace_toggled;  /* X pressed this frame */
    bool fire_pressed;   /* the trebuchet accepted a fire command this frame */
    bool stone_released; /* the stone left the arm this frame */
    bool stone_active;   /* a released stone is still alive */
    int ammo_left;       /* stones in the cargo, including any loaded one */
    int stones_remaining; /* collectible stones left on the island */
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
/* R restarts the island in every state except FIRING and FLIGHT. */
bool match_can_restart(const Match *m);
/* After a rig rescue: DRIVING or AIMING go back to DRIVING; other states are unchanged. */
void match_rescue(Match *m);
const char *match_state_name(MatchState s);

#endif
