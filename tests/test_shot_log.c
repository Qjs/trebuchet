#include "world/shot_log.h"
#include "unity.h"

static ShotLog shot; /* large; keep it off the stack */

void test_shot_log_begin_clears_previous_shot(void) {
    shot_log_begin(&shot, 10.0f, 9.81f, 0.5f);
    shot_log_record(&shot, (b3Vec3){0.0f, 1.0f, 0.0f}, (b3Vec3){1.0f, 0.0f, 0.0f});
    shot_log_end(&shot);
    shot_log_begin(&shot, 10.0f, 9.81f, 0.5f);
    TEST_ASSERT_EQUAL_INT(0, shot.count);
    TEST_ASSERT_TRUE(shot.recording);
}

void test_shot_log_sample_kinematics_and_energy(void) {
    shot_log_begin(&shot, 2.0f, 10.0f, 0.5f);
    shot_log_record(&shot, (b3Vec3){0.0f, 5.0f, 0.0f}, (b3Vec3){3.0f, 0.0f, 4.0f});
    shot_log_record(&shot, (b3Vec3){1.0f, 3.0f, 0.0f}, (b3Vec3){0.0f, -6.0f, 0.0f});
    TEST_ASSERT_EQUAL_INT(2, shot.count);
    const ShotSample *a = &shot.samples[0];
    TEST_ASSERT_EQUAL_FLOAT(0.0f, a->t);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, a->speed);
    TEST_ASSERT_EQUAL_FLOAT(25.0f, a->kinetic);   /* 0.5 * 2 * 25 */
    TEST_ASSERT_EQUAL_FLOAT(100.0f, a->potential); /* 2 * 10 * 5 */
    TEST_ASSERT_EQUAL_FLOAT(125.0f, a->total);
    const ShotSample *b = &shot.samples[1];
    TEST_ASSERT_EQUAL_FLOAT(0.5f, b->t);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, b->pos.y);
    TEST_ASSERT_EQUAL_FLOAT(36.0f, b->kinetic);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, b->potential);
}

void test_shot_log_ignores_samples_after_end(void) {
    shot_log_begin(&shot, 1.0f, 9.81f, 0.1f);
    shot_log_record(&shot, (b3Vec3){0.0f, 0.0f, 0.0f}, (b3Vec3){0.0f, 0.0f, 0.0f});
    shot_log_end(&shot);
    shot_log_record(&shot, (b3Vec3){0.0f, 0.0f, 0.0f}, (b3Vec3){0.0f, 0.0f, 0.0f});
    TEST_ASSERT_EQUAL_INT(1, shot.count);
    TEST_ASSERT_FALSE(shot.recording);
}

void test_shot_log_stops_at_capacity(void) {
    shot_log_begin(&shot, 1.0f, 9.81f, 0.1f);
    for (int i = 0; i < SHOT_LOG_CAPACITY + 10; ++i) {
        shot_log_record(&shot, (b3Vec3){0.0f, (float)i, 0.0f}, (b3Vec3){0.0f, 0.0f, 0.0f});
    }
    TEST_ASSERT_EQUAL_INT(SHOT_LOG_CAPACITY, shot.count);
    TEST_ASSERT_EQUAL_FLOAT((float)(SHOT_LOG_CAPACITY - 1), shot.samples[SHOT_LOG_CAPACITY - 1].pos.y);
}

void test_shot_log_clear_empties_and_stops(void) {
    shot_log_begin(&shot, 1.0f, 9.81f, 0.1f);
    shot_log_record(&shot, (b3Vec3){0.0f, 0.0f, 0.0f}, (b3Vec3){0.0f, 0.0f, 0.0f});
    shot_log_clear(&shot);
    TEST_ASSERT_EQUAL_INT(0, shot.count);
    TEST_ASSERT_FALSE(shot.recording);
    shot_log_record(&shot, (b3Vec3){0.0f, 0.0f, 0.0f}, (b3Vec3){0.0f, 0.0f, 0.0f});
    TEST_ASSERT_EQUAL_INT(0, shot.count);
}

void test_shot_log_marks_first_impact(void) {
    shot_log_begin(&shot, 1.0f, 10.0f, 0.1f);
    b3Vec3 v = {5.0f, 10.0f, 0.0f};
    for (int i = 0; i < 5; ++i) { /* free flight: only gravity changes v */
        shot_log_record(&shot, (b3Vec3){0.5f * (float)i, 1.0f, 0.0f}, v);
        v.y -= 10.0f * 0.1f;
    }
    TEST_ASSERT_EQUAL_INT(-1, shot.impact);
    shot_log_record(&shot, (b3Vec3){2.5f, 1.0f, 0.0f}, (b3Vec3){1.0f, 3.0f, 0.0f}); /* bounce */
    TEST_ASSERT_EQUAL_INT(5, shot.impact);
    shot_log_record(&shot, (b3Vec3){2.6f, 1.0f, 0.0f}, (b3Vec3){-4.0f, 0.0f, 0.0f}); /* later hits keep the first */
    TEST_ASSERT_EQUAL_INT(5, shot.impact);
    shot_log_begin(&shot, 1.0f, 10.0f, 0.1f);
    TEST_ASSERT_EQUAL_INT(-1, shot.impact);
    shot_log_record(&shot, (b3Vec3){0.0f, 1.0f, 0.0f}, (b3Vec3){5.0f, 10.0f, 0.0f});
    shot_log_clear(&shot);
    TEST_ASSERT_EQUAL_INT(-1, shot.impact);
}
