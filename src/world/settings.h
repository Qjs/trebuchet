#ifndef TREB_WORLD_SETTINGS_H
#define TREB_WORLD_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

/* Player options, saved as key=value lines (the key is the field name).
 * X(field, kind, default, min, max); kind FLOAT or BOOL. */
#define TREB_SETTINGS(X)                           \
    X(orbit_sensitivity, FLOAT, 1.0f, 0.25f, 3.0f) \
    X(invert_orbit_y, BOOL, 0, 0, 1)               \
    X(zoom_speed, FLOAT, 1.0f, 0.25f, 3.0f)        \
    X(fullscreen, BOOL, 0, 0, 1)                   \
    X(ui_scale, FLOAT, 1.0f, 0.75f, 1.5f)          \
    X(show_shot_graph, BOOL, 1, 0, 1)              \
    X(master_volume, FLOAT, 1.0f, 0.0f, 1.0f)      \
    X(sfx_volume, FLOAT, 1.0f, 0.0f, 1.0f)

/* Records kept across runs. X(field) */
#define TREB_BESTS(X) X(campaign_best_score) X(campaign_clears) X(endless_best_island) X(endless_best_score)

#define TREB_SETTING_TYPE_FLOAT float
#define TREB_SETTING_TYPE_BOOL bool
#define TREB_SETTING_FIELD(field, kind, def, lo, hi) TREB_SETTING_TYPE_##kind field;
typedef struct Settings {
    TREB_SETTINGS(TREB_SETTING_FIELD)
} Settings;
#undef TREB_SETTING_FIELD

#define TREB_BEST_FIELD(field) int field;
typedef struct Bests {
    TREB_BESTS(TREB_BEST_FIELD)
} Bests;
#undef TREB_BEST_FIELD

/* What a bests_* call improved. */
enum { BEST_NONE = 0, BEST_CAMPAIGN_SCORE = 1, BEST_ENDLESS_ISLAND = 2, BEST_ENDLESS_SCORE = 4 };

Settings settings_default(void);
/* Writes every setting and best as key=value lines; returns the length (truncated to cap - 1). */
size_t settings_write(const Settings *s, const Bests *b, char *buf, size_t cap);
/* Applies key=value lines over s and b: unknown keys and malformed lines are ignored, settings are
 * clamped to their range, bests to >= 0. */
void settings_parse(const char *text, Settings *s, Bests *b);
/* A campaign was cleared with score: counts the clear; returns BEST_CAMPAIGN_SCORE if it is a new best. */
int bests_campaign_clear(Bests *b, int score);
/* An endless run ended (defeat or abandon) on island with score; returns the BEST_ENDLESS_* flags it set. */
int bests_endless(Bests *b, int island, int score);

#endif
