#include "world/cargo.h"
#include "unity.h"

void test_cargo_respects_capacity(void) {
    Cargo c;
    cargo_init(&c, 2);
    TEST_ASSERT_TRUE(cargo_add(&c, 100.0f));
    TEST_ASSERT_TRUE(cargo_add(&c, 200.0f));
    TEST_ASSERT_TRUE(cargo_is_full(&c));
    TEST_ASSERT_FALSE(cargo_add(&c, 300.0f));
    TEST_ASSERT_EQUAL_INT(2, c.count);
}

void test_cargo_capacity_is_clamped(void) {
    Cargo c;
    cargo_init(&c, 0);
    TEST_ASSERT_EQUAL_INT(1, c.capacity);
    cargo_init(&c, CARGO_MAX + 5);
    TEST_ASSERT_EQUAL_INT(CARGO_MAX, c.capacity);
}

void test_cargo_cycle_wraps(void) {
    Cargo c;
    cargo_init(&c, 3);
    cargo_cycle(&c); /* empty: no-op */
    TEST_ASSERT_EQUAL_INT(0, c.selected);
    cargo_add(&c, 100.0f);
    cargo_add(&c, 200.0f);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, cargo_selected_mass(&c));
    cargo_cycle(&c);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, cargo_selected_mass(&c));
    cargo_cycle(&c);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, cargo_selected_mass(&c));
}

void test_cargo_take_selected_removes_and_clamps(void) {
    Cargo c;
    cargo_init(&c, 3);
    cargo_add(&c, 100.0f);
    cargo_add(&c, 200.0f);
    cargo_add(&c, 300.0f);
    cargo_cycle(&c);
    cargo_cycle(&c); /* selected = 2 (300) */
    TEST_ASSERT_EQUAL_FLOAT(300.0f, cargo_take_selected(&c));
    TEST_ASSERT_EQUAL_INT(2, c.count);
    TEST_ASSERT_EQUAL_INT(1, c.selected);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, cargo_selected_mass(&c));
    c.selected = 0;
    TEST_ASSERT_EQUAL_FLOAT(100.0f, cargo_take_selected(&c));
    TEST_ASSERT_EQUAL_FLOAT(200.0f, cargo_selected_mass(&c)); /* shifted down */
    cargo_take_selected(&c);
    TEST_ASSERT_EQUAL_INT(0, c.count);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, cargo_selected_mass(&c));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, cargo_take_selected(&c));
}
