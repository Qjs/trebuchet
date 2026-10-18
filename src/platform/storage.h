#ifndef TREB_PLATFORM_STORAGE_H
#define TREB_PLATFORM_STORAGE_H

#include <stdbool.h>
#include <stddef.h>

/* The saved settings/bests text: a file in the user's pref dir natively, localStorage on the web. */

/* Copies the saved text into buf (NUL-terminated, truncated to cap - 1); false when nothing is saved. */
bool storage_load(char *buf, size_t cap);
bool storage_save(const char *text);

#endif
