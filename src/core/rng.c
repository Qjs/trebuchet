#include "core/rng.h"

static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void rng_seed(Rng *rng, uint64_t seed) {
    rng->state = seed;
}

uint32_t rng_next_u32(Rng *rng) {
    return (uint32_t)(splitmix64(&rng->state) >> 32);
}

float rng_next_f32(Rng *rng) {
    return (float)(rng_next_u32(rng) >> 8) * (1.0f / 16777216.0f);
}
