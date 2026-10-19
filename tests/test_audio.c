#include "audio/rig_sound.h"
#include "audio/synth.h"
#include "unity.h"

#include <math.h>
#include <string.h>

#define RATE 48000.0f
#define HALF_SECOND 24000

static float buf[HALF_SECOND];
static float buf2[HALF_SECOND];

static float rms(const float *x, int n) {
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        sum += (double)x[i] * x[i];
    }
    return (float)sqrt(sum / n);
}

/* Renders half a second to settle the glide, then returns the RMS of the next half second. */
static float settled_rms(const SynthParams *p) {
    Synth s;
    synth_init(&s, RATE, 7u);
    synth_set(&s, p);
    synth_render(&s, buf, HALF_SECOND);
    synth_render(&s, buf, HALF_SECOND);
    return rms(buf, HALF_SECOND);
}

void test_synth_silent_when_idle(void) {
    Synth s;
    synth_init(&s, RATE, 1u);
    synth_set(&s, &(SynthParams){.volume = 1.0f});
    synth_render(&s, buf, HALF_SECOND);
    for (int i = 0; i < HALF_SECOND; ++i) {
        TEST_ASSERT_EQUAL_FLOAT(0.0f, buf[i]);
    }
}

void test_synth_is_deterministic(void) {
    SynthParams p = {.roll_speed = 6.0f, .creak_load = 0.6f, .creak_rate = 0.5f, .volume = 1.0f};
    Synth a, b;
    synth_init(&a, RATE, 42u);
    synth_init(&b, RATE, 42u);
    synth_set(&a, &p);
    synth_set(&b, &p);
    synth_bump(&a, 0.5f);
    synth_bump(&b, 0.5f);
    synth_render(&a, buf, HALF_SECOND);
    synth_render(&b, buf2, HALF_SECOND);
    TEST_ASSERT_EQUAL_MEMORY(buf, buf2, sizeof buf);
}

void test_synth_rolling_louder_with_speed(void) {
    float slow = settled_rms(&(SynthParams){.roll_speed = 2.0f, .volume = 1.0f});
    float fast = settled_rms(&(SynthParams){.roll_speed = 8.0f, .volume = 1.0f});
    TEST_ASSERT_GREATER_THAN_FLOAT(0.005f, slow);
    TEST_ASSERT_GREATER_THAN_FLOAT(slow * 1.5f, fast);
}

void test_synth_creaks_under_load(void) {
    float strained = settled_rms(&(SynthParams){.creak_load = 0.7f, .creak_rate = 0.5f, .volume = 1.0f});
    float light = settled_rms(&(SynthParams){.creak_load = 0.1f, .creak_rate = 0.5f, .volume = 1.0f});
    TEST_ASSERT_GREATER_THAN_FLOAT(0.005f, strained);
    TEST_ASSERT_GREATER_THAN_FLOAT(light, strained);
}

void test_synth_groan_decays(void) {
    Synth s;
    synth_init(&s, RATE, 3u);
    synth_set(&s, &(SynthParams){.volume = 1.0f});
    s.cur.volume = 1.0f; /* skip the glide so the first samples count */
    synth_groan(&s, 1.0f);
    synth_render(&s, buf, 4800);
    float start = rms(buf, 4800);
    synth_render(&s, buf, HALF_SECOND);
    synth_render(&s, buf, 4800);
    float later = rms(buf, 4800);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.02f, start);
    TEST_ASSERT_LESS_THAN_FLOAT(start * 0.25f, later);
    synth_render(&s, buf, HALF_SECOND);
    synth_render(&s, buf, HALF_SECOND);
    synth_render(&s, buf, HALF_SECOND);
    TEST_ASSERT_LESS_THAN_FLOAT(1e-3f, rms(buf, HALF_SECOND));
}

void test_synth_output_stays_in_range(void) {
    Synth s;
    synth_init(&s, RATE, 9u);
    synth_set(&s, &(SynthParams){.roll_speed = 50.0f, .creak_load = 5.0f, .creak_rate = 5.0f, .volume = 5.0f});
    for (int k = 0; k < 4; ++k) {
        synth_bump(&s, 1.0f);
        synth_groan(&s, 1.0f);
        synth_render(&s, buf, HALF_SECOND);
        for (int i = 0; i < HALF_SECOND; ++i) {
            TEST_ASSERT_TRUE(isfinite(buf[i]));
            TEST_ASSERT_TRUE(fabsf(buf[i]) <= 1.0f);
        }
    }
}

void test_synth_volume_scales_output(void) {
    SynthParams p = {.roll_speed = 6.0f, .creak_load = 0.5f, .creak_rate = 0.5f};
    p.volume = 0.0f;
    TEST_ASSERT_EQUAL_FLOAT(0.0f, settled_rms(&p));
    p.volume = 0.25f;
    float quiet = settled_rms(&p);
    p.volume = 1.0f;
    float loud = settled_rms(&p);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, quiet);
    TEST_ASSERT_GREATER_THAN_FLOAT(quiet * 2.0f, loud);
}

/* ---- rig sound: the trebuchet on flat ground ---- */

static void rig_setup(Physics *p, Trebuchet *t) {
    physics_init(p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(p, 200.0f));
    TrebuchetSpec spec = trebuchet_default_spec();
    trebuchet_build(t, p, &spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
}

/* Simulates seconds of input, updating the rig sound once per step; returns the last frame. */
static RigSoundFrame rig_sim(Physics *p, Trebuchet *t, RigSound *rs, const TrebuchetInput *in, float seconds) {
    RigSoundFrame f = {0};
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        trebuchet_apply_input(t, in, PHYSICS_DT);
        physics_step(p, PHYSICS_DT);
        trebuchet_update(t, PHYSICS_DT);
        rig_sound_update(rs, t, PHYSICS_DT, &f);
    }
    return f;
}

void test_rig_sound_quiet_at_rest(void) {
    Physics p;
    Trebuchet t;
    RigSound rs;
    rig_sound_reset(&rs);
    rig_setup(&p, &t);
    TrebuchetInput idle = {0};
    rig_sim(&p, &t, &rs, &idle, 2.0f);
    RigSoundFrame f = rig_sim(&p, &t, &rs, &idle, 0.5f);
    TEST_ASSERT_LESS_THAN_FLOAT(0.1f, f.params.roll_speed);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, f.params.creak_load);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, f.bump);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, f.groan);
    physics_shutdown(&p);
}

void test_rig_sound_rolls_while_driving_not_braced(void) {
    Physics p;
    Trebuchet t;
    RigSound rs;
    rig_sound_reset(&rs);
    rig_setup(&p, &t);
    TrebuchetInput idle = {0};
    rig_sim(&p, &t, &rs, &idle, 1.0f);
    RigSoundFrame f = rig_sim(&p, &t, &rs, &(TrebuchetInput){.throttle = 1.0f}, 2.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(1.0f, f.params.roll_speed);
    f = rig_sim(&p, &t, &rs, &(TrebuchetInput){.brace = true}, 1.0f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, f.params.roll_speed);
    physics_shutdown(&p);
}

void test_rig_sound_creaks_and_groans_through_a_throw(void) {
    Physics p;
    Trebuchet t;
    RigSound rs;
    rig_sound_reset(&rs);
    rig_setup(&p, &t);
    TrebuchetInput brace = {.brace = true};
    rig_sim(&p, &t, &rs, &brace, 2.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 230.0f));
    RigSoundFrame f = rig_sim(&p, &t, &rs, &brace, 0.2f);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, f.params.creak_load); /* holding the stone strains the arm */

    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    f = rig_sim(&p, &t, &rs, &brace, PHYSICS_DT);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.9f, f.groan);
    float max_rate = 0.0f;
    for (int i = 0; i < 300 && t.arm_state != ARM_COCKED; ++i) {
        f = rig_sim(&p, &t, &rs, &brace, PHYSICS_DT);
        TEST_ASSERT_EQUAL_FLOAT(0.0f, f.groan); /* one groan per throw */
        if (t.arm_state == ARM_RESETTING) {
            max_rate = fmaxf(max_rate, f.params.creak_rate);
        }
    }
    TEST_ASSERT_GREATER_THAN_FLOAT(0.3f, max_rate); /* winching back creaks */
    physics_shutdown(&p);
}
