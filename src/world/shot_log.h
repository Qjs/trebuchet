#ifndef TREB_WORLD_SHOT_LOG_H
#define TREB_WORLD_SHOT_LOG_H

#include <box3d/box3d.h>
#include <stdbool.h>

#define SHOT_LOG_CAPACITY 600 /* 10 s at the 60 Hz physics step; stones despawn after 8 s */

/* One physics-step sample of a stone in flight. Energies are in joules; potential is relative to y = 0 (sea level). */
typedef struct ShotSample {
    float t; /* seconds since release */
    b3Vec3 pos;
    float speed;
    float kinetic;
    float potential;
    float total;
} ShotSample;

/* Flight record of the latest shot. It persists after the stone lands, until the next shot_log_begin. */
typedef struct ShotLog {
    ShotSample samples[SHOT_LOG_CAPACITY];
    int count;
    bool recording;
    float mass;
    float gravity; /* magnitude, m/s^2 */
    float dt;      /* seconds between samples */
} ShotLog;

/* Empties the log (new island): nothing recorded, not recording. */
void shot_log_clear(ShotLog *log);
void shot_log_begin(ShotLog *log, float mass, float gravity, float dt);
/* Appends a sample while recording; ignored once stopped or full. */
void shot_log_record(ShotLog *log, b3Vec3 pos, b3Vec3 vel);
void shot_log_end(ShotLog *log);

#endif
