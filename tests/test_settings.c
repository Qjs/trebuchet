#include "world/settings.h"
#include "unity.h"

#include <string.h>

void test_settings_defaults(void) {
    Settings s = settings_default();
    TEST_ASSERT_EQUAL_FLOAT(1.0f, s.orbit_sensitivity);
    TEST_ASSERT_FALSE(s.invert_orbit_y);
    TEST_ASSERT_TRUE(s.show_shot_graph);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, s.ui_scale);
}

void test_settings_round_trip(void) {
    Settings s = settings_default();
    s.orbit_sensitivity = 1.75f;
    s.invert_orbit_y = true;
    s.show_shot_graph = false;
    s.sfx_volume = 0.25f;
    Bests b = {.campaign_best_score = 18240, .campaign_clears = 2, .endless_best_island = 17, .endless_best_score = 26900};
    char buf[1024];
    size_t n = settings_write(&s, &b, buf, sizeof buf);
    TEST_ASSERT_EQUAL_size_t(strlen(buf), n);
    Settings s2 = settings_default();
    Bests b2 = {0};
    settings_parse(buf, &s2, &b2);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.75f, s2.orbit_sensitivity);
    TEST_ASSERT_TRUE(s2.invert_orbit_y);
    TEST_ASSERT_FALSE(s2.show_shot_graph);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.25f, s2.sfx_volume);
    TEST_ASSERT_EQUAL_MEMORY(&b, &b2, sizeof b);
}

void test_settings_parse_ignores_garbage_and_clamps(void) {
    Settings s = settings_default();
    Bests b = {0};
    settings_parse("nonsense\n"
                   "unknown_key=4\n"
                   "zoom_speed=abc\n"
                   "orbit_sensitivity=99\n"
                   "ui_scale=0.1\r\n"
                   "endless_best_island=-5\n"
                   "campaign_clears=3\n"
                   "=7\n",
                   &s, &b);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, s.zoom_speed);         /* malformed value: untouched */
    TEST_ASSERT_EQUAL_FLOAT(3.0f, s.orbit_sensitivity);  /* clamped to max */
    TEST_ASSERT_EQUAL_FLOAT(0.75f, s.ui_scale);          /* clamped to min, CR tolerated */
    TEST_ASSERT_EQUAL_INT(0, b.endless_best_island);      /* bests never negative */
    TEST_ASSERT_EQUAL_INT(3, b.campaign_clears);
    char small[16];
    settings_write(&s, &b, small, sizeof small);          /* truncates safely */
    TEST_ASSERT_EQUAL_size_t(sizeof small - 1, strlen(small));
}

void test_bests_record_only_improvements(void) {
    Bests b = {0};
    TEST_ASSERT_EQUAL_INT(BEST_CAMPAIGN_SCORE, bests_campaign_clear(&b, 9000));
    TEST_ASSERT_EQUAL_INT(BEST_NONE, bests_campaign_clear(&b, 8000));
    TEST_ASSERT_EQUAL_INT(2, b.campaign_clears);
    TEST_ASSERT_EQUAL_INT(9000, b.campaign_best_score);
    TEST_ASSERT_EQUAL_INT(BEST_ENDLESS_ISLAND | BEST_ENDLESS_SCORE, bests_endless(&b, 14, 20000));
    TEST_ASSERT_EQUAL_INT(BEST_ENDLESS_ISLAND, bests_endless(&b, 15, 19000));
    TEST_ASSERT_EQUAL_INT(BEST_ENDLESS_SCORE, bests_endless(&b, 10, 21000));
    TEST_ASSERT_EQUAL_INT(BEST_NONE, bests_endless(&b, 15, 21000));
    TEST_ASSERT_EQUAL_INT(15, b.endless_best_island);
    TEST_ASSERT_EQUAL_INT(21000, b.endless_best_score);
}
