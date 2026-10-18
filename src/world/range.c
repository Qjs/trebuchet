#include "world/range.h"

#include "world/placement.h"

#include <math.h>

bool range_make_field(Island *out) {
    return island_make_flat(out, RANGE_FIELD_GRID, RANGE_FIELD_SIZE, RANGE_FIELD_HEIGHT, RANGE_FIELD_RIM);
}

RangeLayout range_layout(const Island *field) {
    RangeLayout l;
    float ground = island_height_at(field, 0.0f, RANGE_TREB_Z);
    l.treb_pos = (b3Vec3){0.0f, ground + PLACEMENT_SPAWN_CLEARANCE, RANGE_TREB_Z};
    l.treb_yaw = 0.0f; /* forward is +z */
    for (int k = 0; k < RANGE_MARKER_COUNT; ++k) {
        float z = RANGE_TREB_Z + RANGE_MARKER_STEP * (float)(k + 1);
        l.markers[k] = (b3Vec3){0.0f, island_height_at(field, 0.0f, z), z};
    }
    return l;
}

float range_shot_distance(const ShotLog *log, b3Vec3 from) {
    if (log->count == 0) {
        return -1.0f;
    }
    int i = log->impact >= 0 ? log->impact : log->count - 1;
    b3Vec3 p = log->samples[i].pos;
    return hypotf(p.x - from.x, p.z - from.z);
}
