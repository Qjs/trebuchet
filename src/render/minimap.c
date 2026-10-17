#include "render/minimap.h"

#include "render/gl.h"
#include "render/meshgen.h"

#include <stdint.h>
#include <stdlib.h>

static const b3Vec3 WATER_SHALLOW = {0.30f, 0.55f, 0.80f};
static const b3Vec3 WATER_DEEP = {0.12f, 0.28f, 0.55f};
static const float WATER_DEEP_M = 2.0f;    /* depth that reaches WATER_DEEP (the seabed sits 2 m down) */
static const float SHADE_PER_M = 0.05f;    /* hillshade gain per meter of NW-SE height difference */

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint8_t to_byte(float c) {
    return (uint8_t)(clampf(c, 0.0f, 1.0f) * 255.0f + 0.5f);
}

static b3Vec3 texel_color(const Island *is, int ix, int iz) {
    int n = is->params.grid_n;
    float h = island_grid_height(is, ix, iz);
    if (h < is->sea_level) {
        float t = clampf((is->sea_level - h) / WATER_DEEP_M, 0.0f, 1.0f);
        return b3Lerp(WATER_SHALLOW, WATER_DEEP, t);
    }
    /* Light from the north-west: slopes rising toward the south-east face it. */
    float nw = island_grid_height(is, clampi(ix - 1, 0, n - 1), clampi(iz - 1, 0, n - 1));
    float se = island_grid_height(is, clampi(ix + 1, 0, n - 1), clampi(iz + 1, 0, n - 1));
    float shade = clampf(1.0f + (se - nw) * SHADE_PER_M, 0.7f, 1.2f);
    return b3MulSV(shade, meshgen_band_color(h));
}

unsigned int minimap_upload(const Island *is) {
    int n = is->params.grid_n;
    uint8_t *rgba = malloc((size_t)n * (size_t)n * 4u);
    if (!rgba) {
        return 0;
    }
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            b3Vec3 c = texel_color(is, ix, iz);
            uint8_t *px = &rgba[((size_t)iz * (size_t)n + (size_t)ix) * 4u];
            px[0] = to_byte(c.x);
            px[1] = to_byte(c.y);
            px[2] = to_byte(c.z);
            px[3] = 255;
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glBindTexture(GL_TEXTURE_2D, 0);
    free(rgba);
    return tex;
}

void minimap_free(unsigned int *tex) {
    if (*tex != 0) {
        glDeleteTextures(1, tex);
        *tex = 0;
    }
}
