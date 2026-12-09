// ozzy: the "Prince of Darkness" vocabulary (Settings > Vocabulary).
// Every UI string drawn with text() goes through vox(). The mode is OFF by
// default: then vox() returns its argument untouched and nothing explicit is
// ever shown. When the user turns it on, known strings are swapped for
// rock-and-roll (explicit) versions; turning it off takes effect on the next
// frame.
#pragma once
#include <stdbool.h>
#include <stddef.h>

extern bool g_ozzy;

// Returns s unchanged, or a rewritten copy in buf (cap bytes).
// Table keys: "exact", "prefix *" (rest of s is appended) or
// "* suffix" (start of s is kept).
const char *vox(const char *s, char *buf, size_t cap);

// Room names to decorate: in the explicit mode every whole-word occurrence
// of a room name gets an expletive in front (always the same one for a given
// room). Has no effect in the default mode. Call once a frame.
void vox_set_rooms(const char *const *names, int n);
