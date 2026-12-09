// Host stand-in for <3ds.h>, used ONLY by the tests in this directory.
// It maps the handful of libctru calls the networking code uses onto POSIX,
// so the real source files (sonos_http.c, logserver.c, netlog.c, ...) can be
// compiled and exercised on a PC over the loopback interface. It is never
// part of a console build.
#pragma once
#include <3ds/types.h>
#include <pthread.h>

// ---- time ---------------------------------------------------------------------
u64 osGetTime(void);            // milliseconds, monotonic
void svcSleepThread(s64 ns);
u64 svcGetSystemTick(void);

// ---- threads ------------------------------------------------------------------
#define CUR_THREAD_HANDLE 0
typedef struct shim_thread *Thread;
typedef void (*ThreadFunc)(void *);
Result svcGetThreadPriority(s32 *out, Handle h);
Thread threadCreate(ThreadFunc entry, void *arg, size_t stack, int prio, int core, bool detached);
// Like libctru: fails (negative) if the thread has not finished in time.
Result threadJoin(Thread t, u64 timeout_ns);
// Aborts the test run if the thread is still running: on the console that is
// a use-after-free of the thread's stack.
void threadFree(Thread t);

// ---- locks and events ---------------------------------------------------------
typedef pthread_mutex_t LightLock;
void LightLock_Init(LightLock *l);
void LightLock_Lock(LightLock *l);
void LightLock_Unlock(LightLock *l);

typedef struct { pthread_mutex_t m; pthread_cond_t c; bool set; } LightEvent;
enum { RESET_ONESHOT, RESET_STICKY };
void LightEvent_Init(LightEvent *e, int reset);
void LightEvent_Signal(LightEvent *e);
int LightEvent_WaitTimeout(LightEvent *e, s64 timeout_ns);

// ---- ps (system random generator) -----------------------------------------------
extern bool shim_ps_fail; // tests set this to exercise the fallback path
extern bool shim_join_timeout; // threadJoin() reports a timeout without waiting
Result psInit(void);
void psExit(void);
Result PS_GenerateRandomBytes(void *out, size_t len);
