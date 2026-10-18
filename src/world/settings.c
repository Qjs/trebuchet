#include "world/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Settings settings_default(void) {
#define TREB_SETTING_DEFAULT(field, kind, def, lo, hi) .field = def,
    return (Settings){TREB_SETTINGS(TREB_SETTING_DEFAULT)};
#undef TREB_SETTING_DEFAULT
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Appends one formatted line; n keeps counting past cap so truncation is detectable. */
#define TREB_APPEND(...) n += (size_t)snprintf(buf + (n < cap ? n : cap), n < cap ? cap - n : 0, __VA_ARGS__)
#define TREB_WRITE_FLOAT(field) TREB_APPEND(#field "=%.3f\n", (double)s->field);
#define TREB_WRITE_BOOL(field) TREB_APPEND(#field "=%d\n", s->field ? 1 : 0);
#define TREB_SETTING_WRITE(field, kind, def, lo, hi) TREB_WRITE_##kind(field)
#define TREB_BEST_WRITE(field) TREB_APPEND(#field "=%d\n", b->field);

size_t settings_write(const Settings *s, const Bests *b, char *buf, size_t cap) {
    size_t n = 0;
    if (cap > 0) {
        buf[0] = '\0';
    }
    TREB_SETTINGS(TREB_SETTING_WRITE)
    TREB_BESTS(TREB_BEST_WRITE)
    return n < cap ? n : (cap > 0 ? cap - 1 : 0);
}

#undef TREB_APPEND
#undef TREB_WRITE_FLOAT
#undef TREB_WRITE_BOOL
#undef TREB_SETTING_WRITE
#undef TREB_BEST_WRITE

/* Parses value text; false when it is not a complete number. */
static bool parse_number(const char *v, double *out) {
    char *end = NULL;
    double d = strtod(v, &end);
    if (end == v) {
        return false;
    }
    while (*end == ' ' || *end == '\t' || *end == '\r') {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }
    *out = d;
    return true;
}

#define TREB_APPLY_FLOAT(field, lo, hi) s->field = clampf((float)d, lo, hi);
#define TREB_APPLY_BOOL(field, lo, hi) s->field = d != 0.0;
#define TREB_SETTING_APPLY(field, kind, def, lo, hi) \
    if (strcmp(key, #field) == 0) {                  \
        TREB_APPLY_##kind(field, lo, hi) return;     \
    }
#define TREB_BEST_APPLY(field)                                         \
    if (strcmp(key, #field) == 0) {                                    \
        b->field = d < 0.0 ? 0 : (d > 2.0e9 ? 2000000000 : (int)d);    \
        return;                                                        \
    }

static void apply(const char *key, double d, Settings *s, Bests *b) {
    TREB_SETTINGS(TREB_SETTING_APPLY)
    TREB_BESTS(TREB_BEST_APPLY)
}

void settings_parse(const char *text, Settings *s, Bests *b) {
    char line[128];
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len < sizeof line) {
            memcpy(line, p, len);
            line[len] = '\0';
            char *eq = strchr(line, '=');
            double d = 0.0;
            if (eq) {
                *eq = '\0';
                if (parse_number(eq + 1, &d)) {
                    apply(line, d, s, b);
                }
            }
        }
        p = nl ? nl + 1 : NULL;
    }
}

int bests_campaign_clear(Bests *b, int score) {
    ++b->campaign_clears;
    if (score > b->campaign_best_score) {
        b->campaign_best_score = score;
        return BEST_CAMPAIGN_SCORE;
    }
    return BEST_NONE;
}

int bests_endless(Bests *b, int island, int score) {
    int flags = BEST_NONE;
    if (island > b->endless_best_island) {
        b->endless_best_island = island;
        flags |= BEST_ENDLESS_ISLAND;
    }
    if (score > b->endless_best_score) {
        b->endless_best_score = score;
        flags |= BEST_ENDLESS_SCORE;
    }
    return flags;
}
