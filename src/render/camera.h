#ifndef TREB_RENDER_CAMERA_H
#define TREB_RENDER_CAMERA_H

#include <box3d/math_functions.h>
#include <stdbool.h>

typedef struct ChaseCamera {
    b3Vec3 eye;
    b3Vec3 target;
    float yaw_offset; /* user orbit around the focus, radians */
    float pitch;      /* radians above horizontal */
    float distance;   /* meters */
    bool snapped;     /* false: jump to the desired pose on next update */
} ChaseCamera;

void camera_init(ChaseCamera *c);
void camera_orbit(ChaseCamera *c, float dx_px, float dy_px);
void camera_zoom(ChaseCamera *c, float wheel);
void camera_update(ChaseCamera *c, b3Vec3 focus, float focus_yaw, float dt);
void camera_view_proj(const ChaseCamera *c, float aspect, float out[16]);

#endif
