#ifndef TREB_RENDER_MINIMAP_H
#define TREB_RENDER_MINIMAP_H

#include "world/island.h"

/* Builds a north-up (-z at the top) RGBA texture of the island, one texel per grid point,
 * matching island_map_uv. Returns the GL texture name, or 0 on failure. Needs a current GL context. */
unsigned int minimap_upload(const Island *is);
void minimap_free(unsigned int *tex);

#endif
