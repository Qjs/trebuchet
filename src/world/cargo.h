#ifndef TREB_WORLD_CARGO_H
#define TREB_WORLD_CARGO_H

#include <stdbool.h>

#define CARGO_MAX 16

/* Stones the trebuchet carries, in pickup order. */
typedef struct Cargo {
    float mass[CARGO_MAX]; /* kg, in pickup order */
    int count;
    int capacity; /* 1..CARGO_MAX */
    int selected; /* index of the stone to load; 0 when empty */
} Cargo;

void cargo_init(Cargo *c, int capacity);      /* empties; capacity clamped to [1, CARGO_MAX] */
bool cargo_add(Cargo *c, float mass);         /* false when full */
bool cargo_is_full(const Cargo *c);
float cargo_selected_mass(const Cargo *c);    /* 0 when empty */
void cargo_cycle(Cargo *c);                   /* selected = (selected + 1) % count; no-op when empty */
float cargo_take_selected(Cargo *c);          /* removes and returns the selected mass (0 when empty);
                                                 later stones shift down, selected clamps to count-1 (0 if empty) */

#endif
