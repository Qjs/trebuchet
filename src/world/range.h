#ifndef TREB_WORLD_RANGE_H
#define TREB_WORLD_RANGE_H

#include "world/island.h"
#include "world/shot_log.h"

#include <stdbool.h>

/* Range mode: a flat proving ground with knockable marker slabs every RANGE_MARKER_STEP down-range
 * (+z) from a braced trebuchet, unlimited stones of a chosen mass, and shot distances. */
#define RANGE_MARKER_COUNT 10
#define RANGE_MARKER_STEP 50.0f    /* m between markers, from the trebuchet */
#define RANGE_FIELD_SIZE 1200.0f   /* m, square flat field */
#define RANGE_FIELD_GRID 129
#define RANGE_FIELD_HEIGHT 6.0f    /* m above sea level */
#define RANGE_FIELD_RIM 60.0f      /* m of slope down to the sea at the edges */
#define RANGE_TREB_Z (-500.0f)     /* trebuchet start; the last marker is at z = 0 */
#define RANGE_MASS_MIN 60.0f
#define RANGE_MASS_MAX 400.0f
#define RANGE_MASS_STEP 10.0f
#define RANGE_MASS_DEFAULT 230.0f
#define RANGE_BLOCK_HALF_X 2.0f    /* slab half extents: across the range, up, along it */
#define RANGE_BLOCK_HALF_Y 1.5f
#define RANGE_BLOCK_HALF_Z 0.5f

typedef struct RangeLayout {
    b3Vec3 treb_pos; /* chassis spawn */
    float treb_yaw;  /* down-range */
    b3Vec3 markers[RANGE_MARKER_COUNT]; /* ground point under each slab's center */
} RangeLayout;

bool range_make_field(Island *out);
RangeLayout range_layout(const Island *field);
/* Horizontal distance from `from` to the shot's first impact (its last sample if it never hit anything);
 * -1 when the log is empty. */
float range_shot_distance(const ShotLog *log, b3Vec3 from);

#endif
