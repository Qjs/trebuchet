#include "audio/synth.h"

#include "audio/sfx_tuning.h"

#include <math.h>
#include <stddef.h>

#define TWO_PI 6.28318531f

static const float CREAK_RATIOS[SYNTH_MODES] = {1.0f, 2.17f, 3.41f};
static const float CREAK_GAINS[SYNTH_MODES] = {1.0f, 0.55f, 0.3f};
static const float GROAN_RATIOS[SYNTH_MODES] = {1.0f, 1.83f, 2.9f};
static const float GROAN_GAINS[SYNTH_MODES] = {1.0f, 0.6f, 0.35f};
static const int RETUNE_SAMPLES = 64; /* filter coefficients follow the smoothed parameters this often */

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float noise(Synth *s) {
    return rng_next_f32(&s->rng) * 2.0f - 1.0f;
}

/* One-pole low-pass coefficient for a cutoff in Hz. */
static float one_pole(float cutoff, float rate) {
    return 1.0f - expf(-TWO_PI * cutoff / rate);
}

/* Two-pole resonance at freq ringing for about ring seconds; an impulse of 1 peaks near gain. */
static void resonator_tune(Resonator *r, float freq, float ring, float gain, float rate) {
    float w = TWO_PI * clampf(freq, 20.0f, 0.45f * rate) / rate;
    float pole = expf(-1.0f / (ring * rate));
    r->a1 = 2.0f * pole * cosf(w);
    r->a2 = -pole * pole;
    r->gain = gain * sinf(w);
}

static float resonator_run(Resonator *r, float x) {
    float y = r->gain * x + r->a1 * r->y1 + r->a2 * r->y2;
    r->y2 = r->y1;
    r->y1 = fabsf(y) < 1e-12f ? 0.0f : y; /* no denormals while ringing out */
    return y;
}

void synth_init(Synth *s, float sample_rate, uint64_t seed) {
    *s = (Synth){0};
    s->rate = sample_rate;
    s->smooth = 1.0f - expf(-1.0f / (SFX_SMOOTH_SECONDS * sample_rate));
    s->bump_decay = expf(-1.0f / (SFX_BUMP_DECAY * sample_rate));
    rng_seed(&s->rng, seed);
    for (int m = 0; m < SYNTH_MODES; ++m) {
        resonator_tune(&s->creak[m], SFX_CREAK_FREQ * CREAK_RATIOS[m], SFX_CREAK_RING, CREAK_GAINS[m], sample_rate);
        resonator_tune(&s->groan[m], SFX_GROAN_FREQ * GROAN_RATIOS[m], SFX_GROAN_RING, GROAN_GAINS[m], sample_rate);
    }
}

void synth_set(Synth *s, const SynthParams *p) {
    s->target = (SynthParams){
        .roll_speed = fmaxf(p->roll_speed, 0.0f),
        .creak_load = clampf(p->creak_load, 0.0f, 1.0f),
        .creak_rate = clampf(p->creak_rate, 0.0f, 1.0f),
        .volume = clampf(p->volume, 0.0f, 1.0f),
    };
}

void synth_bump(Synth *s, float strength) {
    strength = clampf(strength, 0.0f, 1.0f);
    if (strength <= s->bump_env) {
        return;
    }
    s->bump_env = strength;
    s->bump_t = 0.0f;
    s->bump_freq = SFX_BUMP_FREQ * (0.85f + 0.3f * rng_next_f32(&s->rng));
}

void synth_groan(Synth *s, float power) {
    s->groan_power = clampf(power, 0.0f, 1.0f);
    s->groan_env = s->groan_power;
    s->groan_t = 0.0f;
    s->groan_timer = 0.0f;
}

static void glide(float *cur, float target, float k) {
    *cur += (target - *cur) * k;
}

void synth_render(Synth *s, float *out, int frames) {
    const float rate = s->rate;
    const float dt = 1.0f / rate;
    const float rumble_a = one_pole(SFX_ROLL_RUMBLE_CUTOFF, rate);
    const float rumble_norm = 1.0f / sqrtf(rumble_a);
    const float crunch_k = expf(-1.0f / (SFX_ROLL_CRUNCH_DECAY * rate));
    const float groan_decay = expf(-1.0f / (SFX_GROAN_DECAY * rate));
    const float swell_k = 1.0f - expf(-1.0f / (0.05f * rate));
    float roll_a = 0.0f;
    float roll_norm = 0.0f;
    for (int i = 0; i < frames; ++i) {
        SynthParams *c = &s->cur;
        glide(&c->roll_speed, s->target.roll_speed, s->smooth);
        glide(&c->creak_load, s->target.creak_load, s->smooth);
        glide(&c->creak_rate, s->target.creak_rate, s->smooth);
        glide(&c->volume, s->target.volume, s->smooth);
        float speed = clampf(c->roll_speed / SFX_ROLL_FULL_SPEED, 0.0f, 1.0f);
        if (i % RETUNE_SAMPLES == 0) {
            roll_a = one_pole(SFX_ROLL_CUTOFF_MIN + (SFX_ROLL_CUTOFF_MAX - SFX_ROLL_CUTOFF_MIN) * speed, rate);
            roll_norm = 1.0f / sqrtf(roll_a);
            float pitch = SFX_CREAK_FREQ * (1.0f + SFX_CREAK_PITCH_LOAD * c->creak_load);
            for (int m = 0; m < SYNTH_MODES; ++m) {
                resonator_tune(&s->creak[m], pitch * CREAK_RATIOS[m], SFX_CREAK_RING, CREAK_GAINS[m], rate);
            }
        }

        /* Wheels rolling. */
        float n = noise(s);
        s->roll_lp += roll_a * (n - s->roll_lp);
        s->rumble_lp += rumble_a * (n - s->rumble_lp);
        s->thump_phase += c->roll_speed / SFX_ROLL_THUMP_METERS * dt;
        s->thump_phase -= floorf(s->thump_phase);
        float thump = 1.0f - SFX_ROLL_THUMP_DEPTH * 0.5f * (1.0f + cosf(TWO_PI * s->thump_phase));
        if (rng_next_f32(&s->rng) < SFX_ROLL_CRUNCH_RATE * speed * dt) {
            s->crunch_env = 0.3f + 0.7f * rng_next_f32(&s->rng);
        }
        float crunch = s->crunch_env * 0.5f * (n - s->crunch_prev); /* high-passed: a tick, not a thud */
        s->crunch_prev = n;
        s->crunch_env *= crunch_k;
        float mix = speed * thump *
                        (SFX_ROLL_GAIN * s->roll_lp * roll_norm + SFX_ROLL_RUMBLE_GAIN * s->rumble_lp * rumble_norm) +
                    SFX_ROLL_CRUNCH_GAIN * crunch;

        /* Bump: a thud that starts sharp and drops in pitch. */
        if (s->bump_env > 1e-4f) {
            float f = s->bump_freq * (1.0f + 0.6f * expf(-s->bump_t / 0.015f));
            s->bump_phase += f * dt;
            s->bump_phase -= floorf(s->bump_phase);
            mix += SFX_BUMP_GAIN * s->bump_env * (sinf(TWO_PI * s->bump_phase) + 0.25f * s->rumble_lp * rumble_norm);
            s->bump_env *= s->bump_decay;
            s->bump_t += dt;
        } else {
            s->bump_env = 0.0f;
        }

        /* Arm creak: stick-slip clicks, swelling and fading in episodes, rung through timber resonances. */
        float slip = 0.0f;
        if (c->creak_load > 1e-3f) {
            if ((s->creak_episode_timer -= 1.0f) <= 0.0f) {
                s->creak_swell_target = rng_next_f32(&s->rng);
                s->creak_episode_timer = SFX_CREAK_EPISODE * rate * (0.5f + rng_next_f32(&s->rng));
            }
            s->creak_swell += (s->creak_swell_target - s->creak_swell) * swell_k;
            if ((s->creak_timer -= 1.0f) <= 0.0f) {
                slip = c->creak_load * (0.5f + 0.5f * rng_next_f32(&s->rng)) * (0.25f + 0.75f * s->creak_swell);
                float pulse = SFX_CREAK_PULSE_MIN + (SFX_CREAK_PULSE_MAX - SFX_CREAK_PULSE_MIN) * c->creak_rate;
                s->creak_timer = rate / pulse * (1.0f + SFX_CREAK_JITTER * (2.0f * rng_next_f32(&s->rng) - 1.0f));
            }
        }
        float creak = 0.0f;
        for (int m = 0; m < SYNTH_MODES; ++m) {
            creak += resonator_run(&s->creak[m], slip);
        }
        mix += SFX_CREAK_GAIN * creak;

        /* Throw groan: slips speeding up as the arm whips round, under a decaying envelope. */
        float push = 0.0f;
        if (s->groan_env > 1e-4f) {
            float sweep = fminf(s->groan_t / SFX_GROAN_SWEEP, 1.0f);
            float pulse = SFX_GROAN_PULSE_START + (SFX_GROAN_PULSE_END - SFX_GROAN_PULSE_START) * sweep;
            if ((s->groan_timer -= 1.0f) <= 0.0f) {
                push = s->groan_env * (0.7f + 0.3f * rng_next_f32(&s->rng));
                s->groan_timer = rate / pulse * (1.0f + 0.1f * (2.0f * rng_next_f32(&s->rng) - 1.0f));
            }
            s->groan_env *= groan_decay;
            s->groan_t += dt;
        } else {
            s->groan_env = 0.0f;
        }
        float groan = 0.0f;
        for (int m = 0; m < SYNTH_MODES; ++m) {
            groan += resonator_run(&s->groan[m], push);
        }
        mix += SFX_GROAN_GAIN * groan;

        out[i] = tanhf(mix * c->volume); /* soft clip: never past +/-1 */
    }
}
