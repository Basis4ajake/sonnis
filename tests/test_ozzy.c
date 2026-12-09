// The optional vocabulary filter (source/ozzy.c): off by default, the
// default mode never changes a string, turning it on swaps known strings,
// turning it off again restores the default wording at once, and the filter
// is memory-safe for any input and buffer size.
//
// ozzy.c is included directly so the test can walk its private table.
#include "test.h"
#include "../source/ozzy.c"

#define N_TABLE ((int)(sizeof TABLE / sizeof *TABLE))

// A concrete string that a table key matches ("*x" = ends with x,
// "*x*" = contains x, "x*" = starts with x, else exact).
static void sample_for(const char *key, char *out, size_t cap)
{
	size_t kl = strlen(key);
	if (key[0] == '*' && kl > 1 && key[kl - 1] == '*') snprintf(out, cap, "Kitchen %.*s now", (int)(kl - 2), key + 1);
	else if (key[0] == '*') snprintf(out, cap, "Kitchen%s", key + 1);
	else if (kl && key[kl - 1] == '*') snprintf(out, cap, "%.*sKitchen", (int)(kl - 1), key);
	else snprintf(out, cap, "%s", key);
}

static void off_by_default(void)
{
	CHECK(!g_ozzy); // a zero-initialised global: nothing turns it on but the setting
}

static void default_mode_is_identity(void)
{
	const char *rooms[] = { "Kitchen", "Living Room", "Office" };
	vox_set_rooms(rooms, 3);
	g_ozzy = false;
	for (int i = 0; i < N_TABLE; i++) {
		char in[256], buf[256];
		sample_for(TABLE[i].from, in, sizeof in);
		const char *out = vox(in, buf, sizeof buf);
		CHECK(out == in); // untouched: the very same pointer
	}
	char buf[256];
	const char *s = "Living Room is busy - try again in a moment";
	CHECK(vox(s, buf, sizeof buf) == s);
	CHECK(vox("", buf, sizeof buf)[0] == 0);
	CHECK(vox(NULL, buf, sizeof buf) == NULL);
}

static void explicit_mode_and_back(void)
{
	const char *rooms[] = { "Kitchen", "Living Room" };
	vox_set_rooms(rooms, 2);
	int changed = 0;
	for (int i = 0; i < N_TABLE; i++) {
		char in[256], buf[256];
		sample_for(TABLE[i].from, in, sizeof in);
		g_ozzy = true;
		const char *on = vox(in, buf, sizeof buf);
		CHECK(on != NULL && strlen(on) < sizeof buf);
		if (strcmp(on, in)) changed++;
		// Switching back restores the default wording immediately.
		g_ozzy = false;
		CHECK(vox(in, buf, sizeof buf) == in);
	}
	CHECK(changed >= N_TABLE * 9 / 10); // nearly every row actually applies
	// Room names are decorated only in the explicit mode, the same way every time.
	char a[256], b[256];
	g_ozzy = true;
	const char *x = vox("Kitchen unreachable", a, sizeof a);
	const char *y = vox("Kitchen unreachable", b, sizeof b);
	CHECK(strstr(x, "Kitchen") != NULL);
	CHECK(strlen(x) > strlen("Kitchen unreachable"));
	CHECK_STR(x, y);
	// Whole words only: "Kitchenette" is not "Kitchen".
	const char *z = vox("Kitchenette", a, sizeof a);
	CHECK_STR(z, "Kitchenette");
	g_ozzy = false;
	CHECK_STR(vox("Kitchen unreachable", a, sizeof a), "Kitchen unreachable");
}

static void fuzz(void)
{
	const char *rooms[] = { "A", "Living Room", "Küche", "" };
	vox_set_rooms(rooms, 4);
	for (int iter = 0; iter < t_iters(20000); iter++) {
		size_t n = t_rand() % 300;
		char *s = malloc(n + 1);
		static const char CH[] = "A Living Room*-%sKüche busy \xC3";
		for (size_t i = 0; i < n; i++) s[i] = CH[t_rand() % (sizeof CH - 1)];
		s[n] = 0;
		size_t cap = 1 + t_rand() % 300;
		char *buf = malloc(cap);
		g_ozzy = t_rand() & 1;
		const char *out = vox(s, buf, cap);
		if (out == buf) CHECK(strlen(buf) < cap);
		else CHECK(out == s || out == NULL || n == 0 || strlen(out) < 1024);
		if (!g_ozzy) CHECK(out == s);
		free(buf);
		free(s);
	}
	g_ozzy = false;
}

int main(void)
{
	RUN(off_by_default); RUN(default_mode_is_identity); RUN(explicit_mode_and_back); RUN(fuzz);
	TEST_SUMMARY("vocabulary");
}
