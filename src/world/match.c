#include "world/match.h"

static void lose(Match *m, LoseReason reason) {
    m->state = MATCH_LOST;
    m->lose_reason = reason;
}

void match_start(Match *m, uint32_t seed) {
    *m = (Match){.state = MATCH_DRIVING, .lose_reason = LOSE_NONE, .grace_timer = 0.0f, .seed = seed};
}

void match_update(Match *m, const MatchInput *in, float dt) {
    if (m->state == MATCH_WON || m->state == MATCH_LOST) {
        return;
    }
    if (in->castle_toppled) {
        m->state = MATCH_WON;
        return;
    }
    if (in->trebuchet_sunk) {
        lose(m, LOSE_SUNK);
        return;
    }

    if (m->state == MATCH_DRIVING && in->brace_toggled) {
        m->state = MATCH_AIMING;
    } else if (m->state == MATCH_AIMING && in->brace_toggled) {
        m->state = MATCH_DRIVING;
    } else if (m->state == MATCH_AIMING && in->fire_pressed) {
        m->state = MATCH_FIRING;
    }

    if (m->state == MATCH_FIRING && in->stone_released) {
        m->state = MATCH_FLIGHT;
        return;
    }

    if (m->state == MATCH_FLIGHT && !in->stone_active) {
        if (in->ammo_left > 0) {
            m->state = MATCH_AIMING;
            m->grace_timer = 0.0f;
        } else if (in->stones_remaining > 0) {
            m->state = MATCH_DRIVING;
            m->grace_timer = 0.0f;
        } else {
            m->grace_timer += dt;
            if (m->grace_timer >= MATCH_GRACE_SECONDS) {
                lose(m, LOSE_OUT_OF_AMMO);
            }
        }
    }
}

uint32_t match_next_seed(const Match *m) {
    return m->state == MATCH_WON ? m->seed + 1u : m->seed;
}

bool match_can_restart(const Match *m) {
    return m->state != MATCH_FIRING && m->state != MATCH_FLIGHT;
}

void match_rescue(Match *m) {
    if (m->state == MATCH_DRIVING || m->state == MATCH_AIMING) {
        m->state = MATCH_DRIVING;
    }
}

const char *match_state_name(MatchState s) {
    switch (s) {
    case MATCH_DRIVING:
        return "Driving";
    case MATCH_AIMING:
        return "Aiming";
    case MATCH_FIRING:
        return "Firing";
    case MATCH_FLIGHT:
        return "Stone in flight";
    case MATCH_WON:
        return "Castle destroyed!";
    case MATCH_LOST:
        return "Defeat";
    }
    return "?";
}
