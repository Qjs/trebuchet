#include "world/cargo.h"

void cargo_init(Cargo *c, int capacity) {
    if (capacity < 1) {
        capacity = 1;
    } else if (capacity > CARGO_MAX) {
        capacity = CARGO_MAX;
    }
    c->count = 0;
    c->capacity = capacity;
    c->selected = 0;
}

bool cargo_add(Cargo *c, float mass) {
    if (cargo_is_full(c)) {
        return false;
    }
    c->mass[c->count++] = mass;
    return true;
}

bool cargo_is_full(const Cargo *c) {
    return c->count >= c->capacity;
}

float cargo_selected_mass(const Cargo *c) {
    return c->count > 0 ? c->mass[c->selected] : 0.0f;
}

void cargo_cycle(Cargo *c) {
    if (c->count > 0) {
        c->selected = (c->selected + 1) % c->count;
    }
}

float cargo_take_selected(Cargo *c) {
    if (c->count == 0) {
        return 0.0f;
    }
    float mass = c->mass[c->selected];
    for (int i = c->selected; i < c->count - 1; ++i) {
        c->mass[i] = c->mass[i + 1];
    }
    --c->count;
    if (c->selected > c->count - 1) {
        c->selected = c->count > 0 ? c->count - 1 : 0;
    }
    return mass;
}
