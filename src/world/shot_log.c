#include "world/shot_log.h"

#include <math.h>

void shot_log_clear(ShotLog *log) {
    log->count = 0;
    log->recording = false;
}

void shot_log_begin(ShotLog *log, float mass, float gravity, float dt) {
    log->count = 0;
    log->recording = true;
    log->mass = mass;
    log->gravity = gravity;
    log->dt = dt;
}

void shot_log_record(ShotLog *log, b3Vec3 pos, b3Vec3 vel) {
    if (!log->recording || log->count >= SHOT_LOG_CAPACITY) {
        return;
    }
    float v2 = vel.x * vel.x + vel.y * vel.y + vel.z * vel.z;
    ShotSample *s = &log->samples[log->count];
    s->t = (float)log->count * log->dt;
    s->pos = pos;
    s->speed = sqrtf(v2);
    s->kinetic = 0.5f * log->mass * v2;
    s->potential = log->mass * log->gravity * pos.y;
    s->total = s->kinetic + s->potential;
    ++log->count;
}

void shot_log_end(ShotLog *log) {
    log->recording = false;
}
