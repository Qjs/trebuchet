#include "render/camera.h"

#include "render/mat4.h"

#include <math.h>

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static b3Vec3 v3_lerp(b3Vec3 a, b3Vec3 b, float t) {
    return (b3Vec3){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

void camera_init(ChaseCamera *c) {
    *c = (ChaseCamera){.yaw_offset = 0.0f, .pitch = 0.35f, .distance = 22.0f, .snapped = false};
}

void camera_orbit(ChaseCamera *c, float dx_px, float dy_px) {
    c->yaw_offset -= dx_px * 0.005f;
    c->pitch = clampf(c->pitch + dy_px * 0.005f, 0.05f, 1.4f);
}

void camera_zoom(ChaseCamera *c, float wheel) {
    c->distance = clampf(c->distance * powf(0.9f, wheel), 6.0f, 120.0f);
}

void camera_update(ChaseCamera *c, b3Vec3 focus, float focus_yaw, float dt) {
    float a = focus_yaw + c->yaw_offset;
    float cp = cosf(c->pitch);
    b3Vec3 offset = {-sinf(a) * cp * c->distance, sinf(c->pitch) * c->distance, -cosf(a) * cp * c->distance};
    b3Vec3 desired_eye = b3Add(focus, offset);
    b3Vec3 desired_target = b3Add(focus, (b3Vec3){0.0f, 2.0f, 0.0f});
    if (!c->snapped) {
        c->eye = desired_eye;
        c->target = desired_target;
        c->snapped = true;
        return;
    }
    c->eye = v3_lerp(c->eye, desired_eye, 1.0f - expf(-6.0f * dt));
    c->target = v3_lerp(c->target, desired_target, 1.0f - expf(-10.0f * dt));
}

void camera_view_proj(const ChaseCamera *c, float aspect, float out[16]) {
    float view[16];
    float proj[16];
    mat4_look_at(view, c->eye, c->target, (b3Vec3){0.0f, 1.0f, 0.0f});
    mat4_perspective(proj, 0.9f, aspect, 0.5f, 3000.0f);
    mat4_mul(out, proj, view);
}
