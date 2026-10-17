#include "core/rng.h"
#include "unity.h"

void test_rng_repeats_sequence_for_same_seed(void) {
    Rng a;
    Rng b;
    rng_seed(&a, 123456u);
    rng_seed(&b, 123456u);
    for (int i = 0; i < 16; ++i) {
        TEST_ASSERT_EQUAL_UINT32(rng_next_u32(&a), rng_next_u32(&b));
    }
}

void test_rng_differs_for_different_seeds(void) {
    Rng a;
    Rng b;
    rng_seed(&a, 1u);
    rng_seed(&b, 2u);
    int same = 0;
    for (int i = 0; i < 16; ++i) {
        if (rng_next_u32(&a) == rng_next_u32(&b)) {
            ++same;
        }
    }
    TEST_ASSERT_LESS_THAN_INT(2, same);
}

void test_rng_f32_in_unit_range(void) {
    Rng r;
    rng_seed(&r, 42u);
    for (int i = 0; i < 256; ++i) {
        float v = rng_next_f32(&r);
        TEST_ASSERT_TRUE(v >= 0.0f);
        TEST_ASSERT_TRUE(v < 1.0f);
    }
}
