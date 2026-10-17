#ifndef TREB_CORE_RNG_H
#define TREB_CORE_RNG_H

#include <stdint.h>

typedef struct Rng {
    uint64_t state;
} Rng;

void rng_seed(Rng *rng, uint64_t seed);
uint32_t rng_next_u32(Rng *rng);
float rng_next_f32(Rng *rng);

#endif
