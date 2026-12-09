#define _GNU_SOURCE // strcasestr
#include "logserver.h"

#include <3ds.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include "netlog.h"
#include <strings.h>
#include "sound.h"
#include "http_parse.h"
#include "file_util.h"

#define LOG_PATH NETLOG_FILE
#define MAX_SEND (128 * 1024) // tail of the file; plenty for debugging

// Anyone on the Wi-Fi can connect, so no client may hold this thread for
// long: the whole request head must arrive within HEAD_DEADLINE_MS, and a
// client that stops reading (or sending an upload) is dropped after
// STALL_MS without progress. Every wait is cut into SLICE_MS pieces that
// check `running`, so logserver_stop() is honoured within a fraction of a
// second whatever a client does.
#define HEAD_DEADLINE_MS 3000
#define STALL_MS 5000
#define SLICE_MS 200

static Thread thread;
// Shared between the UI thread and the server thread: always accessed
// through these atomics, never directly.
static bool running_flag;
static int hits_count;
static bool running_now(void) { return __atomic_load_n(&running_flag, __ATOMIC_ACQUIRE); }
static void set_running(bool v) { __atomic_store_n(&running_flag, v, __ATOMIC_RELEASE); }
static void count_hit(void) { __atomic_fetch_add(&hits_count, 1, __ATOMIC_RELAXED); }

static bool would_block(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINTR; }

// poll() on one socket for at most ms. Returns > 0 when it is ready, 0 when
// nothing happened (timeout or an interrupted wait), and -1 when poll itself
// failed: callers must then give up or sleep, never loop straight back into
// poll, or a persistent failure would spin this thread at full speed.
static int poll_one(struct pollfd *p, int ms)
{
	errno = 0;
	int r = poll(p, 1, ms);
	if (r < 0 && errno == EINTR) return 0;
	return r < 0 ? -1 : r;
}

// Sends everything or gives up; never blocks longer than STALL_MS without
// progress. The socket is non-blocking: a full send buffer shows up as
// EAGAIN, which is retried after a short nap rather than waited on.
static bool send_all(int fd, const char *p, size_t n)
{
	u64 last = osGetTime();
	while (n > 0) {
		if (!running_now() || osGetTime() - last > STALL_MS) return false;
		errno = 0;
		ssize_t s = send(fd, p, n, 0);
		if (s > 0) { p += s; n -= (size_t)s; last = osGetTime(); continue; }
		if (s < 0 && would_block(errno)) { svcSleepThread(20 * 1000000LL); continue; }
		return false;
	}
	return true;
}

static void respond(int c, const char *status, const char *type, const char *body, size_t size)
{
	char hdr[256];
	int hl = snprintf(hdr, sizeof hdr,
	                  "HTTP/1.0 %s\r\nContent-Type: %s\r\n"
	                  "Content-Length: %lu\r\nCache-Control: no-store\r\n"
	                  "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n",
	                  status, type, (unsigned long)size);
	if (hl <= 0 || hl >= (int)sizeof hdr) return;
	if (send_all(c, hdr, (size_t)hl)) send_all(c, body, size);
}

static void respond_text(int c, const char *status, const char *msg)
{
	respond(c, status, "text/plain; charset=utf-8", msg, strlen(msg));
}

// Reads up to max bytes from the END of a file (whole file if smaller).
static char *read_tail(const char *path, long max, size_t *out_size)
{
	*out_size = 0;
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	long size = -1;
	if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
	if (size < 0) { fclose(f); return NULL; } // never size a read from a failed ftell
	long start = size > max ? size - max : 0;
	if (fseek(f, start, SEEK_SET) != 0) { fclose(f); return NULL; }
	size -= start;
	char *buf = malloc((size_t)size + 1);
	if (buf) *out_size = fread(buf, 1, (size_t)size, f);
	fclose(f);
	return buf;
}

// Receives into buf, waiting at most until `deadline` (osGetTime ms).
// Returns bytes read, 0 if the peer closed, -1 on timeout, error or stop.
static int recv_until(int c, char *buf, int cap, u64 deadline)
{
	for (;;) {
		u64 now = osGetTime();
		if (!running_now() || now >= deadline) return -1;
		int left = (int)(deadline - now);
		struct pollfd p = { .fd = c, .events = POLLIN };
		int pr = poll_one(&p, left > SLICE_MS ? SLICE_MS : left);
		if (pr < 0) return -1;
		if (pr == 0) continue;
		errno = 0;
		int n = recv(c, buf, (size_t)cap, 0);
		if (n >= 0) return n;
		if (!would_block(errno)) return -1;
		svcSleepThread(20 * 1000000LL); // the 3DS socket layer reports spurious EAGAIN
	}
}

#ifdef SONNIS_DEV
#define DUMP_DIR "sdmc:/luma/dumps/arm11"
#define MAX_FILE (4 * 1024 * 1024)
#define INSTALL_PATH "sdmc:/3ds/sonnis/sonnis.3dsx"
#define MAX_UPLOAD (8 * 1024 * 1024)
#define TOKEN_HEADER "X-Sonnis-Token:"
#define MAX_BAD_TOKENS 5

// ---- dev endpoint authorisation ---------------------------------------------
// The dev endpoints can replace the app and hand out crash dumps, so they are
// off until the person holding the console arms them (Y on the Network log
// screen). Arming shows a random token on that screen; every dev request must
// repeat it. It is forgotten when the screen closes, and after a few wrong
// guesses the endpoints switch themselves off again.
static LightLock dev_lock;
static bool dev_lock_ready;
static bool dev_armed;
static char dev_token[LOGSERVER_TOKEN_LEN + 1];
static int dev_bad;

static void dev_lock_init(void)
{
	if (!dev_lock_ready) { LightLock_Init(&dev_lock); dev_lock_ready = true; }
}

static void dev_disarm(void)
{
	dev_lock_init();
	LightLock_Lock(&dev_lock);
	dev_armed = false;
	memset(dev_token, 0, sizeof dev_token);
	dev_bad = 0;
	LightLock_Unlock(&dev_lock);
}

void logserver_dev_arm(void)
{
	// No 0/O or 1/I: the token is read off a small screen and typed on a PC.
	static const char ALPHABET[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // 32 symbols, 5 bits each
	u8 rnd[LOGSERVER_TOKEN_LEN];
	bool ok = false;
	// The system's own random generator. Under the Homebrew Launcher (how dev
	// builds run) the ps service is available.
	if (R_SUCCEEDED(psInit())) {
		ok = R_SUCCEEDED(PS_GenerateRandomBytes(rnd, sizeof rnd));
		psExit();
	}
	if (!ok) {
		// Fallback, weaker: stir CPU tick counts taken around short sleeps
		// (their low bits jitter) with the clock. Better than a fixed
		// token, not a substitute for the real generator.
		u64 h = 0xcbf29ce484222325ULL ^ osGetTime();
		for (size_t i = 0; i < sizeof rnd; i++) {
			for (int k = 0; k < 4; k++) {
				svcSleepThread(50000);
				h = (h ^ svcGetSystemTick()) * 0x100000001b3ULL;
				h ^= h >> 29;
			}
			rnd[i] = (u8)(h >> 24);
		}
		netlog("dev token: system RNG unavailable, using timing fallback");
	}
	dev_lock_init();
	LightLock_Lock(&dev_lock);
	for (int i = 0; i < LOGSERVER_TOKEN_LEN; i++) dev_token[i] = ALPHABET[rnd[i] & 31];
	dev_token[LOGSERVER_TOKEN_LEN] = 0;
	dev_bad = 0;
	dev_armed = true;
	LightLock_Unlock(&dev_lock);
}

bool logserver_dev_armed(void)
{
	dev_lock_init();
	LightLock_Lock(&dev_lock);
	bool a = dev_armed;
	LightLock_Unlock(&dev_lock);
	return a;
}

void logserver_dev_token(char out[LOGSERVER_TOKEN_LEN + 1])
{
	dev_lock_init();
	LightLock_Lock(&dev_lock);
	memcpy(out, dev_token, LOGSERVER_TOKEN_LEN + 1);
	LightLock_Unlock(&dev_lock);
}

// Pulls the token out of the request: "X-Sonnis-Token: <t>" or "?token=<t>".
static void request_token(const char *head, const char *query, char out[LOGSERVER_TOKEN_LEN + 2])
{
	memset(out, 0, LOGSERVER_TOKEN_LEN + 2);
	const char *v = NULL;
	const char *h = strcasestr(head, "\r\n" TOKEN_HEADER);
	if (h) {
		v = h + 2 + strlen(TOKEN_HEADER);
		while (*v == ' ' || *v == '\t') v++;
	} else if (query) {
		for (const char *q = query; q && *q; q = strchr(q, '&') ? strchr(q, '&') + 1 : NULL)
			if (!strncmp(q, "token=", 6)) { v = q + 6; break; }
	}
	if (!v) return;
	size_t n = 0;
	// One byte more than a real token, so "right token plus junk" differs.
	while (n < LOGSERVER_TOKEN_LEN + 1 && isalnum((unsigned char)v[n])) { out[n] = v[n]; n++; }
	out[n] = 0;
}

// True if this request may use the dev endpoints; otherwise answers it.
static bool dev_authorised(int c, const char *req, size_t head_len, const char *query)
{
	// Look for the header in the head only, never in upload bytes that
	// arrived with it.
	char head[1024];
	if (head_len >= sizeof head) head_len = sizeof head - 1;
	memcpy(head, req, head_len);
	head[head_len] = 0;
	char got[LOGSERVER_TOKEN_LEN + 2];
	request_token(head, query, got);

	dev_lock_init();
	LightLock_Lock(&dev_lock);
	bool armed = dev_armed, ok = false, locked_out = false;
	if (armed) {
		// Compare every byte whatever happens, so timing says nothing
		// about how much of a guess was right.
		unsigned diff = (unsigned)(strlen(got) ^ LOGSERVER_TOKEN_LEN);
		for (int i = 0; i < LOGSERVER_TOKEN_LEN; i++) diff |= (unsigned)(got[i] ^ dev_token[i]);
		ok = diff == 0;
		if (ok) dev_bad = 0;
		else if (++dev_bad >= MAX_BAD_TOKENS) {
			dev_armed = false;
			memset(dev_token, 0, sizeof dev_token);
			dev_bad = 0;
			locked_out = true;
		}
	}
	LightLock_Unlock(&dev_lock);

	if (ok) return true;
	if (!armed) {
		respond_text(c, "403 Forbidden", "dev endpoints are off: press Y on the Network log screen, then send the token it shows\n");
	} else if (locked_out) {
		netlog("dev endpoints switched off after %d wrong tokens", MAX_BAD_TOKENS);
		respond_text(c, "403 Forbidden", "too many wrong tokens: dev endpoints are off until re-armed on the console\n");
	} else {
		svcSleepThread(300 * 1000000LL); // slow guessing down
		respond_text(c, "403 Forbidden", "missing or wrong token (header X-Sonnis-Token, or ?token=...)\n");
	}
	return false;
}

// Only plain file names: no path separators or "..", so nothing outside
// DUMP_DIR can be requested.
static bool safe_name(const char *n)
{
	if (!*n || strstr(n, "..")) return false;
	for (; *n; n++)
		if (!(isalnum((unsigned char)*n) || *n == '_' || *n == '-' || *n == '.')) return false;
	return true;
}

#ifdef SONNIS_SOUND
// The sound bites PUT /sounds/<name> may add: the events sound_play() knows,
// plus a few random*.wav. The file is always written under the name from this
// table, never under a name taken from the request.
static const char *const sound_uploads[] = {
	"start.wav", "eleven.wav", "bears.wav", "sharon.wav", "lastsong.wav", "quit.wav",
	"random1.wav", "random2.wav", "random3.wav", "random4.wav", "random5.wav",
	"random6.wav", "random7.wav", "random8.wav", "random9.wav",
};

// The table entry matching `name` (ASCII case ignored, as on FAT), or NULL.
static const char *sound_upload_name(const char *name)
{
	for (size_t i = 0; i < sizeof sound_uploads / sizeof *sound_uploads; i++)
		if (!strcasecmp(name, sound_uploads[i])) return sound_uploads[i];
	return NULL;
}
#endif

// Finds the crash dump called `name` by listing DUMP_DIR, and builds its path
// from the directory entry's own name (exact match), so only a file that is
// really in the folder, and listed by GET /dumps, can be read.
static bool find_dump(const char *name, char *full, size_t cap)
{
	bool found = false;
	DIR *d = opendir(DUMP_DIR);
	if (!d) return false;
	struct dirent *e;
	while (!found && (e = readdir(d))) {
		if (e->d_name[0] == '.' || !safe_name(e->d_name) || strlen(e->d_name) > 64) continue;
		if (strcmp(e->d_name, name)) continue;
		snprintf(full, cap, DUMP_DIR "/%s", e->d_name);
		found = true;
	}
	closedir(d);
	return found;
}

// PUT body -> file. Written to <dest>.part and renamed only when complete,
// so a dropped upload never leaves a half-written app or clip behind.
static void receive_upload(int c, const char *dest, long len, const char *early, int early_n)
{
	char msg[400]; // fits a full 300-byte dest path plus the message
	if (len == HTTP_LEN_NONE) { respond_text(c, "411 Length Required", "need Content-Length (max 8 MB)\n"); return; }
	if (len <= 0) { respond_text(c, "400 Bad Request", "bad Content-Length\n"); return; }
	if (len > MAX_UPLOAD) { respond_text(c, "413 Payload Too Large", "too large (max 8 MB)\n"); return; }
	if (early_n > len) { respond_text(c, "400 Bad Request", "body is longer than Content-Length\n"); return; }
	char part[310]; // dest (< 300) + ".part"
	snprintf(part, sizeof part, "%s.part", dest);
	FILE *f = file_open_private(part, false);
	if (!f) { respond_text(c, "500 Internal Server Error", "cannot write to SD card\n"); return; }
	long got = 0;
	bool write_failed = false;
	if (early_n > 0) {
		if (fwrite(early, 1, (size_t)early_n, f) != (size_t)early_n) write_failed = true;
		got = early_n;
	}
	static char buf[16 * 1024];
	// The 3DS socket layer hiccups under sustained transfers (spurious
	// EAGAIN, empty polls), so only give up after 15 s with no progress.
	u64 last_progress = osGetTime();
	int last_rc = 0, last_errno = 0;
	while (got < len && running_now() && !write_failed && osGetTime() - last_progress < 15000) {
		int want = len - got < (long)sizeof buf ? (int)(len - got) : (int)sizeof buf;
		struct pollfd p = { .fd = c, .events = POLLIN };
		int pr = poll_one(&p, SLICE_MS);
		if (pr < 0) { last_rc = -1; last_errno = errno; break; }
		if (pr == 0) continue;
		errno = 0;
		int n = recv(c, buf, (size_t)want, 0);
		if (n == 0) { last_rc = 0; break; } // sender closed early
		if (n < 0) {
			last_rc = n; last_errno = errno;
			if (would_block(errno)) { svcSleepThread(20 * 1000000LL); continue; }
			break;
		}
		if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) { write_failed = true; break; }
		got += n;
		last_progress = osGetTime();
	}
	if (fclose(f) != 0) write_failed = true;
	if (got != len || write_failed) {
		remove(part);
		netlog("upload %s: %ld/%ld bytes, rc %d errno %d%s", dest, got, len, last_rc, last_errno,
		       write_failed ? " (SD write failed)" : "");
		snprintf(msg, sizeof msg, "upload incomplete: %ld of %ld bytes (rc %d, errno %d%s)\n", got, len,
		         last_rc, last_errno, write_failed ? ", SD write failed" : "");
		respond_text(c, "400 Bad Request", msg);
		return;
	}
	remove(dest); // FAT rename won't replace an existing file
	if (rename(part, dest)) { respond_text(c, "500 Internal Server Error", "rename failed\n"); return; }
	netlog("upload saved: %s (%ld bytes)", dest, got);
	snprintf(msg, sizeof msg, "saved %ld bytes to %s\n", got, dest);
	respond_text(c, "200 OK", msg);
}

// Handles the dev-only requests. Returns false if the request is not one.
static bool serve_dev(int c, const char *method, const char *path, const char *query,
                      const char *req, size_t head_len, int used)
{
	bool put = !strcmp(method, "PUT");
	bool dumps = !strcmp(method, "GET") && (!strcmp(path, "/dumps") || !strncmp(path, "/dump/", 6));
	if (!put && !dumps) return false;
	if (!dev_authorised(c, req, head_len, query)) return true;

	if (put) {
		// PUT /install          -> the app itself (keeps the build on the SD card)
		// PUT /sounds/<name>.wav -> a sound bite
		long len = http_content_length(req, head_len); // strict: digits only, headers only
		const char *body = req + head_len;
		int early = used - (int)head_len;
		if (!strcmp(path, "/install")) {
			receive_upload(c, INSTALL_PATH, len, body, early);
#ifdef SONNIS_SOUND
		} else if (!strncmp(path, "/sounds/", 8) && sound_upload_name(path + 8)) {
			char dest[300];
			snprintf(dest, sizeof dest, SOUND_DIR "/%s", sound_upload_name(path + 8));
			receive_upload(c, dest, len, body, early);
#endif
		} else {
#ifdef SONNIS_SOUND
			respond_text(c, "404 Not Found", "PUT /install or /sounds/<event>.wav "
			             "(start, eleven, bears, sharon, lastsong, quit, random1..random9)\n");
#else
			respond_text(c, "404 Not Found", "PUT /install\n");
#endif
		}
	} else if (!strcmp(path, "/dumps")) {
		// Newline-separated list of "name size".
		char list[2048] = "";
		size_t n = 0;
		DIR *d = opendir(DUMP_DIR);
		if (d) {
			struct dirent *e;
			while ((e = readdir(d)) && n < sizeof list - 96) {
				if (e->d_name[0] == '.' || !safe_name(e->d_name) || strlen(e->d_name) > 64) continue;
				char full[300];
				struct stat stt;
				snprintf(full, sizeof full, DUMP_DIR "/%s", e->d_name);
				long sz = stat(full, &stt) == 0 ? (long)stt.st_size : -1;
				n += (size_t)snprintf(list + n, sizeof list - n, "%s %ld\n", e->d_name, sz);
			}
			closedir(d);
		}
		respond_text(c, "200 OK", n ? list : "(no crash dumps)\n");
	} else {
		const char *name = path + 6;
		if (!safe_name(name)) { respond_text(c, "400 Bad Request", "bad name\n"); return true; }
		char full[300];
		size_t size = 0;
		char *data = find_dump(name, full, sizeof full) ? read_tail(full, MAX_FILE, &size) : NULL;
		if (!data) { respond_text(c, "404 Not Found", "not found\n"); return true; }
		respond(c, "200 OK", "application/octet-stream", data, size);
		free(data);
	}
	return true;
}
#endif // SONNIS_DEV

static void serve(int c)
{
	// Read the request head (a PUT body may follow in the same packet). It
	// must fit the buffer and arrive before the deadline; a client that
	// trickles bytes or never finishes its headers is simply dropped.
	char req[1024];
	int used = 0;
	size_t head_len = 0;
	u64 deadline = osGetTime() + HEAD_DEADLINE_MS;
	req[0] = 0;
	while (used < (int)sizeof req - 1) {
		int n = recv_until(c, req + used, (int)sizeof req - 1 - used, deadline);
		if (n <= 0) return; // closed, timed out or stopping: nothing to answer
		used += n;
		req[used] = 0;
		if (http_headers_end(req, &head_len)) break;
	}
	if (!head_len) { respond_text(c, "431 Request Header Fields Too Large", "request too large\n"); return; }

	// "GET /path?query HTTP/1.1"
	char method[8] = "", path[128] = "";
	if (sscanf(req, "%7s %127s", method, path) != 2 || path[0] != '/') {
		respond_text(c, "400 Bad Request", "bad request\n");
		return;
	}
	char *query = strchr(path, '?');
	if (query) *query++ = 0;

#ifdef SONNIS_DEV
	if (serve_dev(c, method, path, query, req, head_len, used)) { count_hit(); return; }
#else
	(void)query;
	// Release builds never write to the SD card from the network and never
	// hand out crash dumps: that code is not compiled in at all.
	if (!strcmp(method, "PUT") || !strncmp(path, "/dump", 5)) {
		respond_text(c, "404 Not Found", "not available in this build\n");
		count_hit();
		return;
	}
#endif
	if (strcmp(method, "GET")) { respond_text(c, "405 Method Not Allowed", "GET only\n"); return; }

	// Everything else: the tail of the debug log, read-only.
	size_t size = 0;
	char *body = read_tail(LOG_PATH, MAX_SEND, &size);
	if (body) { respond(c, "200 OK", "text/plain; charset=utf-8", body, size); free(body); }
	else respond_text(c, "200 OK", "(log is empty)\n");
	count_hit();
}

static void thread_main(void *arg)
{
	(void)arg;
	int s = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if (s < 0) { set_running(false); return; }
	// Lets the screen be reopened at once even while connections from the
	// last session are still closing (best effort: the result is ignored).
	int one = 1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(LOGSERVER_PORT), .sin_addr.s_addr = INADDR_ANY };
	// Backlog 1: requests are served strictly one at a time.
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 1) < 0) {
		close(s);
		set_running(false);
		return;
	}
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);

	while (running_now()) {
		struct pollfd p = { .fd = s, .events = POLLIN };
		int pr = poll_one(&p, SLICE_MS); // wake regularly to notice stop
		if (pr < 0) svcSleepThread(SLICE_MS * 1000000LL); // don't spin on a failing poll
		if (pr <= 0) continue;
		int c = accept(s, NULL, NULL);
		if (c < 0) continue;
		// Non-blocking, so no send or recv can pin this thread (see send_all).
		fcntl(c, F_SETFL, fcntl(c, F_GETFL, 0) | O_NONBLOCK);
		serve(c);
		close(c);
	}
	close(s);
}

void logserver_start(void)
{
	if (running_now()) return;
	if (thread) {
		// A previous stop timed out. Only reuse the slot once that thread
		// has really finished; until then log sharing stays off.
		if (R_FAILED(threadJoin(thread, 0))) return;
		threadFree(thread);
		thread = NULL;
	}
#ifdef SONNIS_DEV
	dev_disarm(); // every session starts with the dev endpoints off
#endif
	set_running(true);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	thread = threadCreate(thread_main, NULL, 32 * 1024, prio + 1, -1, false);
	if (!thread) set_running(false);
}

bool logserver_stop(void)
{
	if (!thread) return true;
	set_running(false);
#ifdef SONNIS_DEV
	dev_disarm(); // the token dies with the screen
#endif
	// Every wait in the server checks `running` at least every SLICE_MS, so
	// this normally returns at once. If the thread is somehow still busy
	// (a slow SD write), leave it alone: freeing a running thread's stack
	// crashes the app. logserver_start() reaps it later.
	if (R_FAILED(threadJoin(thread, 3ULL * 1000000000ULL))) return false;
	threadFree(thread);
	thread = NULL;
	return true;
}

bool logserver_running(void) { return running_now(); }
int logserver_hits(void) { return __atomic_load_n(&hits_count, __ATOMIC_RELAXED); }
