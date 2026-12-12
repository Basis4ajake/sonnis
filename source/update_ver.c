#include "update_ver.h"

#include <string.h>

// Parses "[v]N.N.N" (each N is 1-4 digits). If allow_suffix, a trailing
// "-something" is accepted and ignored. Returns false on anything else.
static bool parse_version(const char *s, bool allow_suffix, int v[3])
{
	if (!s) return false;
	if (*s == 'v') s++;
	for (int part = 0; part < 3; part++) {
		int digits = 0, n = 0;
		while (*s >= '0' && *s <= '9') {
			if (++digits > 4) return false;
			n = n * 10 + (*s - '0');
			s++;
		}
		if (!digits) return false;
		v[part] = n;
		if (part < 2) {
			if (*s != '.') return false;
			s++;
		}
	}
	if (*s == 0) return true;
	return allow_suffix && *s == '-';
}

bool update_is_newer(const char *current, const char *tag)
{
	int cur[3], nxt[3];
	if (!parse_version(current, true, cur) || !parse_version(tag, false, nxt)) return false;
	for (int i = 0; i < 3; i++) {
		if (nxt[i] != cur[i]) return nxt[i] > cur[i];
	}
	return false;
}

bool update_extract_tag(const char *json, size_t len, char *out, size_t cap)
{
	static const char KEY[] = "\"tag_name\"";
	const size_t klen = sizeof KEY - 1;
	if (!json || !out || cap < 2) return false;
	out[0] = 0;

	for (size_t i = 0; i + klen <= len; i++) {
		if (memcmp(json + i, KEY, klen) != 0) continue;
		size_t p = i + klen;
		while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\n' || json[p] == '\r')) p++;
		if (p >= len || json[p] != ':') return false;
		p++;
		while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\n' || json[p] == '\r')) p++;
		if (p >= len || json[p] != '"') return false;
		p++;

		char tmp[UPDATE_TAG_MAX];
		size_t n = 0;
		while (p < len && json[p] != '"') {
			if (n + 1 >= sizeof tmp) return false; // too long to be a version tag
			tmp[n++] = json[p++];
		}
		if (p >= len) return false; // truncated inside the value
		tmp[n] = 0;

		int v[3];
		if (!parse_version(tmp, false, v) || tmp[0] != 'v') return false;
		if (n + 1 > cap) return false;
		memcpy(out, tmp, n + 1);
		return true;
	}
	return false;
}
