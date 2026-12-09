// Implementation of the host stand-ins declared in shim/3ds.h.
#define _GNU_SOURCE
#include <3ds.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

u64 osGetTime(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u64)ts.tv_sec * 1000 + (u64)ts.tv_nsec / 1000000;
}

void svcSleepThread(s64 ns)
{
	struct timespec ts = { .tv_sec = ns / 1000000000LL, .tv_nsec = ns % 1000000000LL };
	while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {}
}

u64 svcGetSystemTick(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u64)ts.tv_sec * 1000000000ULL + (u64)ts.tv_nsec;
}

Result svcGetThreadPriority(s32 *out, Handle h)
{
	(void)h;
	*out = 0x30;
	return 0;
}

struct shim_thread {
	pthread_t tid;
	ThreadFunc entry;
	void *arg;
	pthread_mutex_t m;
	pthread_cond_t c;
	bool done, joined;
};

static void *trampoline(void *p)
{
	struct shim_thread *t = p;
	t->entry(t->arg);
	pthread_mutex_lock(&t->m);
	t->done = true;
	pthread_cond_broadcast(&t->c);
	pthread_mutex_unlock(&t->m);
	return NULL;
}

Thread threadCreate(ThreadFunc entry, void *arg, size_t stack, int prio, int core, bool detached)
{
	(void)stack; (void)prio; (void)core; (void)detached;
	struct shim_thread *t = calloc(1, sizeof *t);
	if (!t) return NULL;
	t->entry = entry;
	t->arg = arg;
	pthread_mutex_init(&t->m, NULL);
	pthread_condattr_t ca;
	pthread_condattr_init(&ca);
	pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
	pthread_cond_init(&t->c, &ca);
	if (pthread_create(&t->tid, NULL, trampoline, t) != 0) { free(t); return NULL; }
	return t;
}

bool shim_join_timeout;

Result threadJoin(Thread t, u64 timeout_ns)
{
	if (shim_join_timeout) return -1;
	struct timespec dl;
	clock_gettime(CLOCK_MONOTONIC, &dl);
	dl.tv_sec += (time_t)(timeout_ns / 1000000000ULL);
	dl.tv_nsec += (long)(timeout_ns % 1000000000ULL);
	if (dl.tv_nsec >= 1000000000L) { dl.tv_sec++; dl.tv_nsec -= 1000000000L; }
	pthread_mutex_lock(&t->m);
	while (!t->done)
		if (pthread_cond_timedwait(&t->c, &t->m, &dl) == ETIMEDOUT) break;
	bool done = t->done;
	pthread_mutex_unlock(&t->m);
	if (!done) return -1;
	if (!t->joined) { pthread_join(t->tid, NULL); t->joined = true; }
	return 0;
}

void threadFree(Thread t)
{
	pthread_mutex_lock(&t->m);
	bool done = t->done;
	pthread_mutex_unlock(&t->m);
	if (!done) {
		fprintf(stderr, "FATAL: threadFree() on a thread that is still running\n");
		abort();
	}
	if (!t->joined) pthread_join(t->tid, NULL);
	free(t);
}

void LightLock_Init(LightLock *l) { pthread_mutex_init(l, NULL); }
void LightLock_Lock(LightLock *l) { pthread_mutex_lock(l); }
void LightLock_Unlock(LightLock *l) { pthread_mutex_unlock(l); }

void LightEvent_Init(LightEvent *e, int reset)
{
	(void)reset;
	pthread_mutex_init(&e->m, NULL);
	pthread_condattr_t ca;
	pthread_condattr_init(&ca);
	pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
	pthread_cond_init(&e->c, &ca);
	e->set = false;
}

void LightEvent_Signal(LightEvent *e)
{
	pthread_mutex_lock(&e->m);
	e->set = true;
	pthread_cond_signal(&e->c);
	pthread_mutex_unlock(&e->m);
}

int LightEvent_WaitTimeout(LightEvent *e, s64 timeout_ns)
{
	struct timespec dl;
	clock_gettime(CLOCK_MONOTONIC, &dl);
	dl.tv_sec += (time_t)(timeout_ns / 1000000000LL);
	dl.tv_nsec += (long)(timeout_ns % 1000000000LL);
	if (dl.tv_nsec >= 1000000000L) { dl.tv_sec++; dl.tv_nsec -= 1000000000L; }
	pthread_mutex_lock(&e->m);
	while (!e->set)
		if (pthread_cond_timedwait(&e->c, &e->m, &dl) == ETIMEDOUT) break;
	bool was = e->set;
	e->set = false;
	pthread_mutex_unlock(&e->m);
	return was ? 0 : 1;
}

bool shim_ps_fail;
Result psInit(void) { return shim_ps_fail ? -1 : 0; }
void psExit(void) {}
Result PS_GenerateRandomBytes(void *out, size_t len)
{
	FILE *f = fopen("/dev/urandom", "rb");
	if (!f) return -1;
	size_t n = fread(out, 1, len, f);
	fclose(f);
	return n == len ? 0 : -1;
}
