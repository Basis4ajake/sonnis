// The Network log server (source/logserver.c), built twice from the same
// file: as in a release build, and as in a dev build (-DSONNIS_DEV, plus
// SONNIS_SOUND). Talks to it over loopback like a PC on the Wi-Fi would.
//
// Release: only the read-only log; uploads and crash dumps answer 404.
// Dev: uploads and dumps are refused until armed on the console, then need
// the session token; wrong guesses lock them again.
// Both: slow, silent or non-reading clients cannot hold the server, and
// logserver_stop() returns promptly whatever a client does (the shim aborts
// the run if a still-running thread were freed).
#define _GNU_SOURCE
#include "test.h"

#include <3ds.h>
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "logserver.h"
#include "netlog.h"

// poll() wrapper: while poll_fail is set, every call from a thread other than
// the test's own (i.e. the server) fails with ENOMEM and is counted. Defined
// here, it takes the place of the C library's poll() for the whole program.
static bool poll_fail;          // __atomic builtins only
static int server_polls;        // same
static pthread_t test_thread;

// The C library's poll(), looked up once: the test thread and the server
// thread both call the wrapper, so the lookup must not race.
static int (*real_poll)(struct pollfd *, nfds_t, int);
static pthread_once_t real_poll_once = PTHREAD_ONCE_INIT;

static void find_real_poll(void)
{
	real_poll = (int (*)(struct pollfd *, nfds_t, int))dlsym(RTLD_NEXT, "poll");
	if (!real_poll) abort();
}

int poll(struct pollfd *fds, nfds_t n, int ms)
{
	pthread_once(&real_poll_once, find_real_poll);
	if (__atomic_load_n(&poll_fail, __ATOMIC_SEQ_CST) && !pthread_equal(pthread_self(), test_thread)) {
		__atomic_add_fetch(&server_polls, 1, __ATOMIC_SEQ_CST);
		errno = ENOMEM;
		return -1;
	}
	return real_poll(fds, n, ms);
}

// glibc's _FORTIFY_SOURCE turns poll() calls into this; route them the same way.
int __poll_chk(struct pollfd *fds, nfds_t n, int ms, size_t fdslen);
int __poll_chk(struct pollfd *fds, nfds_t n, int ms, size_t fdslen)
{
	if (fdslen / sizeof *fds < n) abort();
	return poll(fds, n, ms);
}

// Fails the server's poll() for `ms` and returns how often it was called.
static int failing_polls_for(int ms)
{
	__atomic_store_n(&server_polls, 0, __ATOMIC_SEQ_CST);
	__atomic_store_n(&poll_fail, true, __ATOMIC_SEQ_CST);
	svcSleepThread((s64)ms * 1000000LL);
	__atomic_store_n(&poll_fail, false, __ATOMIC_SEQ_CST);
	return __atomic_load_n(&server_polls, __ATOMIC_SEQ_CST);
}

static int dial(void)
{
	for (int tries = 0; tries < 50; tries++) {
		int fd = socket(AF_INET, SOCK_STREAM, 0);
		struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(LOGSERVER_PORT) };
		inet_aton("127.0.0.1", &a.sin_addr);
		if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) return fd;
		close(fd);
		svcSleepThread(20 * 1000000LL); // server thread still starting
	}
	fprintf(stderr, "cannot connect to the log server\n");
	exit(2);
}

// Reads until the server closes (or `ms` pass). Returns a static buffer.
static const char *read_all(int fd, int ms, size_t *out_len)
{
	static char buf[1 << 18];
	size_t used = 0;
	u64 deadline = osGetTime() + (u64)ms;
	while (used < sizeof buf - 1 && osGetTime() < deadline) {
		struct pollfd p = { .fd = fd, .events = POLLIN };
		if (poll(&p, 1, 50) <= 0) continue;
		ssize_t n = recv(fd, buf + used, sizeof buf - 1 - used, 0);
		if (n <= 0) break;
		used += (size_t)n;
	}
	buf[used] = 0;
	if (out_len) *out_len = used;
	return buf;
}

// One request, whole answer.
static const char *ask(const char *req, size_t req_len)
{
	int fd = dial();
	send(fd, req, req_len ? req_len : strlen(req), MSG_NOSIGNAL);
	const char *r = read_all(fd, 5000, NULL);
	close(fd);
	return r;
}

static bool status_is(const char *resp, const char *code)
{
	return !strncmp(resp, "HTTP/1.0 ", 9) && !strncmp(resp + 9, code, strlen(code));
}

static long file_size(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

static __attribute__((unused)) void write_file(const char *path, const char *data, size_t n)
{
	FILE *f = fopen(path, "wb");
	if (!f) { perror(path); exit(2); }
	fwrite(data, 1, n, f);
	fclose(f);
}

static void serves_log(void)
{
	netlog("hello from the test %d", 42);
	const char *r = ask("GET / HTTP/1.1\r\nHost: x\r\n\r\n", 0);
	CHECK(status_is(r, "200"));
	CHECK(strstr(r, "hello from the test 42") != NULL);
	CHECK(strstr(r, "Cache-Control: no-store") != NULL);
	CHECK(strstr(r, "X-Content-Type-Options: nosniff") != NULL);
	r = ask("POST / HTTP/1.1\r\n\r\n", 0);
	CHECK(status_is(r, "405"));
	r = ask("BREW /coffee\r\n\r\n", 0);
	CHECK(status_is(r, "405"));
	r = ask("garbage\r\n\r\n", 0);
	CHECK(status_is(r, "400"));
	r = ask("GET relative HTTP/1.1\r\n\r\n", 0);
	CHECK(status_is(r, "400"));
	// A head that never ends inside the buffer is refused, not waited on.
	char big[3000];
	memset(big, 'A', sizeof big);
	memcpy(big, "GET /", 5);
	r = ask(big, sizeof big);
	CHECK(status_is(r, "431"));
	// Only the tail of a large log is sent.
	for (int i = 0; i < 1500; i++)
		netlog("filler line %04d ......................................................................", i);
	size_t n = 0;
	int fd = dial();
	send(fd, "GET / HTTP/1.0\r\n\r\n", 18, MSG_NOSIGNAL);
	read_all(fd, 5000, &n);
	close(fd);
	CHECK(n > 1000 && n <= 128 * 1024 + 512);
}

// Clients that try to hold the single server thread.
static void hostile_clients(void)
{
	// Trickles one byte every 400 ms: dropped at the head deadline (3 s),
	// not after minutes.
	int fd = dial();
	u64 t0 = osGetTime();
	const char *req = "GET / HTTP/1.1\r\nX-Slow: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\r\n\r\n";
	bool dropped = false;
	for (size_t i = 0; req[i] && osGetTime() - t0 < 8000; i++) {
		if (send(fd, req + i, 1, MSG_NOSIGNAL) < 0) { dropped = true; break; }
		struct pollfd p = { .fd = fd, .events = POLLIN };
		if (poll(&p, 1, 400) > 0) {
			char c;
			if (recv(fd, &c, 1, 0) <= 0) { dropped = true; break; }
		}
	}
	CHECK(dropped);
	CHECK(osGetTime() - t0 < 4500);
	close(fd);

	// The server is free again right away.
	CHECK(status_is(ask("GET / HTTP/1.1\r\n\r\n", 0), "200"));

	// Asks for the log and never reads it, with a tiny receive window.
	fd = socket(AF_INET, SOCK_STREAM, 0);
	int small = 1024;
	setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &small, sizeof small);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(LOGSERVER_PORT) };
	inet_aton("127.0.0.1", &a.sin_addr);
	CHECK(connect(fd, (struct sockaddr *)&a, sizeof a) == 0);
	send(fd, "GET / HTTP/1.1\r\n\r\n", 18, MSG_NOSIGNAL);
	// ...the server gives up on it after the stall limit (5 s) and serves others.
	svcSleepThread(5600 * 1000000LL);
	CHECK(status_is(ask("GET / HTTP/1.1\r\n\r\n", 0), "200"));
	close(fd);
}

// Stop must not wait on (or free the stack of) a thread a client is holding.
static void stop_while_held(void)
{
	int silent = dial(); // connects, never sends
	svcSleepThread(200 * 1000000LL);
	u64 t0 = osGetTime();
	logserver_stop();
	CHECK(osGetTime() - t0 < 1000);
	CHECK(!logserver_running());
	close(silent);

	logserver_start();
	CHECK(logserver_running());
	int fd = dial();
	send(fd, "GET / HTTP/1.1\r\n\r\n", 18, MSG_NOSIGNAL); // then never read
	t0 = osGetTime();
	logserver_stop();
	CHECK(osGetTime() - t0 < 1000);
	close(fd);
	logserver_start();
}

// A failing poll() must not spin the server thread: per-connection waits give
// up, the accept loop sleeps a slice between tries. (Spinning made millions
// of calls a second.)
static void poll_failure_no_spin(void)
{
	// Accept loop.
	CHECK(failing_polls_for(1000) < 30);
	CHECK(status_is(ask("GET / HTTP/1.1\r\n\r\n", 0), "200"));

	// Waiting for a request head on a connection.
	int fd = dial(); // connects, sends nothing yet
	svcSleepThread(300 * 1000000LL);
	CHECK(failing_polls_for(1000) < 30);
	read_all(fd, 500, NULL); // the server dropped it
	close(fd);
	CHECK(status_is(ask("GET / HTTP/1.1\r\n\r\n", 0), "200"));
}

// stop reports whether the thread really finished, so main() only shuts the
// socket service down under a joined thread.
static void stop_reports_join(void)
{
	shim_join_timeout = true;   // as if the thread were stuck
	CHECK(!logserver_stop());
	CHECK(!logserver_running());
	logserver_start();          // not restarted over a thread that may be live
	CHECK(!logserver_running());
	shim_join_timeout = false;
	CHECK(logserver_stop());    // joins it now
	CHECK(logserver_stop());    // nothing left to stop
	logserver_start();
	CHECK(logserver_running());
	CHECK(logserver_stop());
	logserver_start();
	CHECK(logserver_running());
}

#ifndef SONNIS_DEV
static void release_has_no_dev_endpoints(void)
{
	static const char *reqs[] = {
		"PUT /install HTTP/1.1\r\nContent-Length: 4\r\n\r\nEVIL",
		"PUT /sounds/start.wav HTTP/1.1\r\nContent-Length: 4\r\n\r\nEVIL",
		"GET /dumps HTTP/1.1\r\n\r\n",
		"GET /dump/crash_dump_00000001.dmp HTTP/1.1\r\n\r\n",
	};
	for (size_t i = 0; i < sizeof reqs / sizeof *reqs; i++) {
		const char *r = ask(reqs[i], 0);
		CHECK(status_is(r, "404"));
		CHECK(strstr(r, "not available in this build") != NULL);
	}
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), -1);
}
#else
static char token[LOGSERVER_TOKEN_LEN + 1];

static const char *put(const char *path, const char *tok, const char *body, size_t n, const char *len_hdr)
{
	static char req[4096];
	char lh[64];
	if (len_hdr) snprintf(lh, sizeof lh, "%s", len_hdr);
	else snprintf(lh, sizeof lh, "Content-Length: %zu\r\n", n);
	int hl = snprintf(req, sizeof req, "PUT %s HTTP/1.1\r\nHost: x\r\n%s%s%s%s\r\n", path, lh,
	                  tok ? "X-Sonnis-Token: " : "", tok ? tok : "", tok ? "\r\n" : "");
	memcpy(req + hl, body, n);
	return ask(req, (size_t)hl + n);
}

static void dev_off_until_armed(void)
{
	CHECK(!logserver_dev_armed());
	char t[LOGSERVER_TOKEN_LEN + 1];
	logserver_dev_token(t);
	CHECK_STR(t, "");
	CHECK(status_is(put("/install", "", "EVIL", 4, NULL), "403"));
	CHECK(status_is(put("/install", "AAAAAAAA", "EVIL", 4, NULL), "403"));
	CHECK(status_is(ask("GET /dumps HTTP/1.1\r\n\r\n", 0), "403"));
	CHECK(status_is(ask("GET /dump/x.dmp?token= HTTP/1.1\r\n\r\n", 0), "403"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), -1);
	// The read-only log still works.
	CHECK(status_is(ask("GET / HTTP/1.1\r\n\r\n", 0), "200"));
}

static void arm(void)
{
	logserver_dev_arm();
	CHECK(logserver_dev_armed());
	logserver_dev_token(token);
	CHECK_INT(strlen(token), LOGSERVER_TOKEN_LEN);
	for (int i = 0; i < LOGSERVER_TOKEN_LEN; i++)
		CHECK(strchr("ABCDEFGHJKLMNPQRSTUVWXYZ23456789", token[i]) != NULL);
}

static void dev_upload(void)
{
	arm();
	const char *r = put("/install", token, "3DSX-PAYLOAD", 12, NULL);
	CHECK(status_is(r, "200"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), 12);
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx.part"), -1);
	// A token header inside the upload body does not count.
	char body[64];
	int bn = snprintf(body, sizeof body, "\r\nX-Sonnis-Token: %s\r\n", token);
	CHECK(status_is(put("/install", NULL, body, (size_t)bn, NULL), "403"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), 12);
	// Token in the query string works too (for a browser or plain curl -T).
	char path[64];
	snprintf(path, sizeof path, "/install?token=%s", token);
	CHECK(status_is(put(path, NULL, "NEWER-PAYLOAD", 13, NULL), "200"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), 13);
	// A new arming makes a new token; the old one stops working.
	char old[LOGSERVER_TOKEN_LEN + 1];
	memcpy(old, token, sizeof old);
	arm();
	if (strcmp(old, token)) CHECK(status_is(put("/install", old, "X", 1, NULL), "403"));
}

static void dev_upload_framing(void)
{
	arm();
	// Content-Length: missing, negative, junk, too large, shorter than the body.
	CHECK(status_is(put("/install", token, "", 0, ""), "411"));
	CHECK(status_is(put("/install", token, "", 0, "Content-Length: -4\r\n"), "400"));
	CHECK(status_is(put("/install", token, "", 0, "Content-Length: 4x\r\n"), "400"));
	CHECK(status_is(put("/install", token, "", 0, "Content-Length: 0\r\n"), "400"));
	CHECK(status_is(put("/install", token, "", 0, "Content-Length: 99999999999999999999\r\n"), "400"));
	CHECK(status_is(put("/install", token, "", 0, "Content-Length: 8388609\r\n"), "413"));
	CHECK(status_is(put("/install", token, "TOO-LONG-BODY", 13, "Content-Length: 3\r\n"), "400"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), 13); // previous good upload untouched

	// Sender gives up half way: nothing replaced, no .part left behind.
	int fd = dial();
	char req[256];
	int hl = snprintf(req, sizeof req, "PUT /install HTTP/1.1\r\nX-Sonnis-Token: %s\r\nContent-Length: 1000\r\n\r\nPARTIAL", token);
	send(fd, req, (size_t)hl, MSG_NOSIGNAL);
	svcSleepThread(300 * 1000000LL);
	shutdown(fd, SHUT_WR);
	const char *r = read_all(fd, 5000, NULL);
	close(fd);
	CHECK(status_is(r, "400"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx"), 13);
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sonnis.3dsx.part"), -1);

	// Unknown PUT targets and sound names that try to leave the folder.
	CHECK(status_is(put("/etc/passwd", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/../../x.wav", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/a/b.wav", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/clip.exe", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/.wav", token, "x", 1, NULL), "404"));
	// Only the sound-bite names the app plays are accepted.
	CHECK(status_is(put("/sounds/clip.wav", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/random10.wav", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/start.wav.wav", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/start", token, "x", 1, NULL), "404"));
	CHECK(status_is(put("/sounds/", token, "x", 1, NULL), "404"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sounds/clip.wav"), -1);
	mkdir("sdmc:/3ds/sonnis/sounds", 0700);
	CHECK(status_is(put("/sounds/start.wav", token, "RIFF", 4, NULL), "200"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sounds/start.wav"), 4);
	CHECK(status_is(put("/sounds/random9.wav", token, "RIFF9", 5, NULL), "200"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sounds/random9.wav"), 5);
	// Saved under the table's own spelling, whatever case was sent.
	CHECK(status_is(put("/sounds/QUIT.WAV", token, "RIFFQ", 5, NULL), "200"));
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sounds/quit.wav"), 5);
	CHECK_INT(file_size("sdmc:/3ds/sonnis/sounds/QUIT.WAV"), -1);
	// Uploads are created owner-only (mode bits matter on the host only).
	struct stat up;
	CHECK(stat("sdmc:/3ds/sonnis/sounds/quit.wav", &up) == 0 && (up.st_mode & 077) == 0);
}

static void dev_dumps(void)
{
	arm();
	mkdir("sdmc:/luma", 0700);
	mkdir("sdmc:/luma/dumps", 0700);
	mkdir("sdmc:/luma/dumps/arm11", 0700);
	write_file("sdmc:/luma/dumps/arm11/crash_dump_00000001.dmp", "DUMPDATA", 8);
	write_file("sdmc:/3ds/sonnis/secret.txt", "NOT-A-DUMP", 10);
	char req[256];
	snprintf(req, sizeof req, "GET /dumps HTTP/1.1\r\nX-Sonnis-Token: %s\r\n\r\n", token);
	const char *r = ask(req, 0);
	CHECK(status_is(r, "200"));
	CHECK(strstr(r, "crash_dump_00000001.dmp 8") != NULL);
	snprintf(req, sizeof req, "GET /dump/crash_dump_00000001.dmp?token=%s HTTP/1.1\r\n\r\n", token);
	r = ask(req, 0);
	CHECK(status_is(r, "200"));
	CHECK(strstr(r, "\r\n\r\nDUMPDATA") != NULL);
	static const char *bad[] = { "../../3ds/sonnis/secret.txt", "..", "a/b", "%2e%2e", "" };
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		snprintf(req, sizeof req, "GET /dump/%s HTTP/1.1\r\nX-Sonnis-Token: %s\r\n\r\n", bad[i], token);
		r = ask(req, 0);
		CHECK(status_is(r, "400") || status_is(r, "404"));
		CHECK(strstr(r, "NOT-A-DUMP") == NULL);
	}
	// Well-formed names are served only if the dump folder lists them, exactly.
	static const char *absent[] = { "secret.txt", "crash_dump_00000002.dmp", "CRASH_DUMP_00000001.DMP",
	                                "crash_dump_00000001.dm" };
	for (size_t i = 0; i < sizeof absent / sizeof *absent; i++) {
		snprintf(req, sizeof req, "GET /dump/%s HTTP/1.1\r\nX-Sonnis-Token: %s\r\n\r\n", absent[i], token);
		r = ask(req, 0);
		CHECK(status_is(r, "404"));
		CHECK(strstr(r, "NOT-A-DUMP") == NULL && strstr(r, "DUMPDATA") == NULL);
	}
}

static void dev_lockout(void)
{
	arm();
	// Each wrong guess costs time, and five switch the endpoints off.
	u64 t0 = osGetTime();
	for (int i = 0; i < 4; i++) CHECK(status_is(put("/install", "WRONGTOK", "x", 1, NULL), "403"));
	CHECK(osGetTime() - t0 >= 4 * 250);
	CHECK(logserver_dev_armed());
	CHECK(status_is(put("/install", "WRONGTOK", "x", 1, NULL), "403"));
	CHECK(!logserver_dev_armed());
	// Even the right token is refused now, until re-armed on the console.
	CHECK(status_is(put("/install", token, "x", 1, NULL), "403"));
	// Prefixes, extensions and case changes of the real token are wrong.
	arm();
	char t[16];
	snprintf(t, sizeof t, "%.*s", LOGSERVER_TOKEN_LEN - 1, token);
	CHECK(status_is(put("/install", t, "x", 1, NULL), "403"));
	snprintf(t, sizeof t, "%sA", token);
	CHECK(status_is(put("/install", t, "x", 1, NULL), "403"));
	CHECK(logserver_dev_armed());
	// Leaving the screen forgets the token.
	logserver_stop();
	CHECK(!logserver_dev_armed());
	logserver_start();
	CHECK(!logserver_dev_armed());
	CHECK(status_is(put("/install", token, "x", 1, NULL), "403"));
}

static void dev_token_fallback(void)
{
	// Without the system RNG the token still has the right shape.
	shim_ps_fail = true;
	arm();
	char a[LOGSERVER_TOKEN_LEN + 1];
	memcpy(a, token, sizeof a);
	arm();
	CHECK(strcmp(a, token) != 0);
	shim_ps_fail = false;
}
#endif

int main(void)
{
	test_thread = pthread_self();
	char dir[] = "build/logsrv-XXXXXX";
	if (!mkdtemp(dir) || chdir(dir)) { perror("scratch dir"); return 2; }
	mkdir("sdmc:", 0700);
	netlog_init();
	logserver_start();
	CHECK(logserver_running());
	RUN(serves_log);
#ifndef SONNIS_DEV
	RUN(release_has_no_dev_endpoints);
#else
	RUN(dev_off_until_armed); RUN(dev_upload); RUN(dev_upload_framing); RUN(dev_dumps);
	RUN(dev_lockout); RUN(dev_token_fallback);
#endif
	RUN(hostile_clients); RUN(stop_while_held); RUN(stop_reports_join); RUN(poll_failure_no_spin);
	logserver_stop();
#ifdef SONNIS_DEV
	TEST_SUMMARY("logserver (dev)");
#else
	TEST_SUMMARY("logserver (release)");
#endif
}
