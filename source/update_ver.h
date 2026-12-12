// update_ver: pure version-string logic for the update check. No I/O and no
// 3DS headers, so it can be compiled and tested on a PC.
//
// Everything here treats its input as untrusted: the release JSON comes from
// the internet. Parsing is strict, bounded and never allocates.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define UPDATE_TAG_MAX 24 // buffer size for a release tag such as "v1.2.3"

// Finds the first "tag_name" string in a (possibly truncated) GitHub release
// JSON document and copies its value into out. Succeeds only when the value is
// a plain "v<major>.<minor>.<patch>" tag. Returns false otherwise.
bool update_extract_tag(const char *json, size_t len, char *out, size_t cap);

// True when `tag` ("v1.2.3" or "1.2.3") is a strictly newer version than
// `current` (APP_VERSION, e.g. "1.0.1" or "1.0.1-dev"; a "-suffix" is
// ignored). Anything that does not parse as a version is "not newer".
bool update_is_newer(const char *current, const char *tag);
