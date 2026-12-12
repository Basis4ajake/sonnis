// Minimal test harness: no dependencies, one header.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int t_checks, t_failed;
static const char *t_current = "";

#define CHECK(cond) do { \
	t_checks++; \
	if (!(cond)) { t_failed++; fprintf(stderr, "  FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, t_current, #cond); } \
} while (0)

#define CHECK_INT(got, want) do { \
	long long g_ = (long long)(got), w_ = (long long)(want); \
	t_checks++; \
	if (g_ != w_) { t_failed++; fprintf(stderr, "  FAIL %s:%d [%s]: %s = %lld, want %lld\n", __FILE__, __LINE__, t_current, #got, g_, w_); } \
} while (0)

#define CHECK_STR(got, want) do { \
	const char *g_ = (got), *w_ = (want); \
	t_checks++; \
	if (!g_ || strcmp(g_, w_)) { t_failed++; fprintf(stderr, "  FAIL %s:%d [%s]: %s = \"%s\", want \"%s\"\n", __FILE__, __LINE__, t_current, #got, g_ ? g_ : "(null)", w_); } \
} while (0)

#define RUN(fn) do { t_current = #fn; fn(); } while (0)

#define TEST_SUMMARY(name) do { \
	printf("%-22s %5d checks, %d failed\n", name, t_checks, t_failed); \
	return t_failed ? 1 : 0; \
} while (0)

// PRNG for the fuzz loops (xorshift64*). Deterministic by default, so a
// failure is always reproducible. For longer or different runs:
//   FUZZ_SEED=<number>  start from another seed (printed on failure)
//   FUZZ_SCALE=<n>      run n times as many random iterations
// `make fuzz` uses both.
static unsigned long long t_rng = 0x9E3779B97F4A7C15ULL;
static int t_seeded;

static inline void t_seed(void)
{
	if (t_seeded) return;
	t_seeded = 1;
	const char *s = getenv("FUZZ_SEED");
	if (s && *s) {
		unsigned long long v = strtoull(s, NULL, 0);
		t_rng = v ? v : 1;
		fprintf(stderr, "  fuzz seed %llu\n", v);
	}
}

static inline unsigned t_rand(void)
{
	t_seed();
	t_rng ^= t_rng >> 12; t_rng ^= t_rng << 25; t_rng ^= t_rng >> 27;
	return (unsigned)((t_rng * 0x2545F4914F6CDD1DULL) >> 33);
}

static inline int t_iters(int n)
{
	const char *s = getenv("FUZZ_SCALE");
	long k = s && *s ? strtol(s, NULL, 10) : 1;
	if (k < 1) k = 1;
	if (k > 1000) k = 1000;
	return (int)((long)n * k);
}

// A heap copy of exactly n bytes plus the NUL, so AddressSanitizer catches a
// read or write even one byte past the end (a stack or static buffer would
// hide it).
static inline char *t_dup(const char *s, size_t n)
{
	char *d = malloc(n + 1);
	if (!d) abort();
	memcpy(d, s, n);
	d[n] = 0;
	return d;
}
