#ifndef TREB_AUDIO_SYNTH_H
#define TREB_AUDIO_SYNTH_H

#include "core/rng.h"

#include <stdint.h>

/* Procedural sound effects: wheels rolling and the arm creaking. Mono float samples, headless
 * (the platform layer feeds an audio device from synth_render). Numbers are in sfx_tuning.h. */

typedef struct SynthParams {
    float roll_speed; /* m/s ground speed of the wheels on the ground; 0 = silent */
    float creak_load; /* 0..1 strain on the arm: loudness and pitch of the creak; 0 = silent */
    float creak_rate; /* 0..1 how fast the timber slips (arm speed) */
    float volume;     /* 0..1 master * effects volume */
} SynthParams;

typedef struct Resonator {
    float a1, a2, gain;
    float y1, y2;
} Resonator;

#define SYNTH_MODES 3

typedef struct Synth {
    float rate;    /* samples per second */
    float smooth;  /* per-sample parameter glide coefficient */
    Rng rng;
    SynthParams target, cur;
    /* rolling */
    float roll_lp, rumble_lp, thump_phase, crunch_env, crunch_prev;
    /* bump */
    float bump_env, bump_decay, bump_phase, bump_freq, bump_t;
    /* creak */
    Resonator creak[SYNTH_MODES];
    float creak_timer, creak_swell, creak_swell_target, creak_episode_timer;
    /* groan */
    Resonator groan[SYNTH_MODES];
    float groan_env, groan_power, groan_t, groan_timer;
} Synth;

void synth_init(Synth *s, float sample_rate, uint64_t seed);
/* New targets; the synth glides to them over SFX_SMOOTH_SECONDS. */
void synth_set(Synth *s, const SynthParams *p);
/* One thud, strength 0..1 (louder of overlapping thuds wins). */
void synth_bump(Synth *s, float strength);
/* The throw's groan, power 0..1. */
void synth_groan(Synth *s, float power);
/* Writes frames samples, each within [-1, 1]. */
void synth_render(Synth *s, float *out, int frames);

#endif
