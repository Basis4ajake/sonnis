// End-to-end tests of the real client code (sonos_http.c, sonos_player.c,
// sonos_library.c, albumart.c, settings.c) against a scripted fake speaker
// on the loopback interface. Covers what the pure parser tests cannot: cut-
// off replies, stalls, retries, oversized replies and hostile values arriving
// through the actual socket loop.
//
// The fake speaker listens on 127.0.0.1:1400 (the Sonos port is fixed in the
// client). Files the code writes ("sdmc:/...") land in a scratch directory.
#define _GNU_SOURCE
#include "test.h"

#include <3ds.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "albumart.h"
#include "netlog.h"
#include "settings.h"
#include "sonos_http.h"
#include "sonos_library.h"
#include "sonos_player.h"
#include "xml_util.h"

#define IP "127.0.0.1"

// ---- the fake speaker -----------------------------------------------------------

// What to do with the n-th connection.
typedef struct {
	const char *data;  // bytes to send (NULL: close without answering)
	size_t len;        // 0: strlen(data)
	int stall_ms;      // after sending `stall_after` bytes, go quiet this long
	size_t stall_after;
} script_t;

#define MAX_SCRIPT 4
static struct {
	pthread_t tid;
	int listen_fd;
	bool stop;  // accessed with __atomic builtins only
	script_t script[MAX_SCRIPT];
	int nscript;
	int conns;  // same
	char req[MAX_SCRIPT][8192]; // what the client sent, per connection
} fake;

static void read_request(int c, char *out, size_t cap)
{
	size_t used = 0;
	long want = -1;
	u64 deadline = osGetTime() + 2000;
	out[0] = 0;
	while (used < cap - 1 && osGetTime() < deadline) {
		struct pollfd p = { .fd = c, .events = POLLIN };
		if (poll(&p, 1, 50) <= 0) continue;
		ssize_t n = recv(c, out + used, cap - 1 - used, 0);
		if (n <= 0) break;
		used += (size_t)n;
		out[used] = 0;
		char *he = strstr(out, "\r\n\r\n");
		if (he && want < 0) {
			const char *cl = strcasestr(out, "\r\nContent-Length:");
			want = (long)(he + 4 - out) + (cl ? atol(cl + 17) : 0);
		}
		if (want >= 0 && (long)used >= want) break;
	}
}

static void *fake_main(void *arg)
{
	(void)arg;
	while (!__atomic_load_n(&fake.stop, __ATOMIC_SEQ_CST)) {
		struct pollfd p = { .fd = fake.listen_fd, .events = POLLIN };
		if (poll(&p, 1, 20) <= 0) continue;
		int c = accept(fake.listen_fd, NULL, NULL);
		if (c < 0) continue;
		int i = __atomic_fetch_add(&fake.conns, 1, __ATOMIC_SEQ_CST);
		script_t s = i < fake.nscript ? fake.script[i] : fake.script[fake.nscript - 1];
		read_request(c, fake.req[i < MAX_SCRIPT ? i : MAX_SCRIPT - 1], sizeof fake.req[0]);
		if (s.data) {
			size_t len = s.len ? s.len : strlen(s.data);
			size_t first = s.stall_ms && s.stall_after < len ? s.stall_after : len;
			send(c, s.data, first, MSG_NOSIGNAL);
			if (s.stall_ms) {
				for (int t = 0; t < s.stall_ms && !__atomic_load_n(&fake.stop, __ATOMIC_SEQ_CST); t += 10) svcSleepThread(10 * 1000000LL);
				if (first < len) send(c, s.data + first, len - first, MSG_NOSIGNAL);
			}
		}
		close(c);
	}
	return NULL;
}

static void fake_start(const script_t *s, int n)
{
	memset(fake.req, 0, sizeof fake.req);
	memcpy(fake.script, s, sizeof *s * (size_t)n);
	fake.nscript = n;
	__atomic_store_n(&fake.conns, 0, __ATOMIC_SEQ_CST);
	__atomic_store_n(&fake.stop, false, __ATOMIC_SEQ_CST);
	fake.listen_fd = socket(AF_INET, SOCK_STREAM, 0);
	int one = 1;
	setsockopt(fake.listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(SONOS_PORT) };
	inet_aton(IP, &a.sin_addr);
	if (bind(fake.listen_fd, (struct sockaddr *)&a, sizeof a) || listen(fake.listen_fd, 8)) {
		perror("fake speaker: bind 127.0.0.1:1400");
		exit(2);
	}
	pthread_create(&fake.tid, NULL, fake_main, NULL);
}

static void fake_stop(void)
{
	__atomic_store_n(&fake.stop, true, __ATOMIC_SEQ_CST);
	pthread_join(fake.tid, NULL);
	close(fake.listen_fd);
}

static int conns(void) { return __atomic_load_n(&fake.conns, __ATOMIC_SEQ_CST); }

// One scripted reply for every connection.
static void fake_one(const char *data)
{
	script_t s = { .data = data };
	fake_start(&s, 1);
}

static char *soap_ok(const char *inner)
{
	static char buf[1 << 16];
	char body[1 << 15];
	int bl = snprintf(body, sizeof body, "<s:Envelope><s:Body>%s</s:Body></s:Envelope>", inner);
	snprintf(buf, sizeof buf, "HTTP/1.1 200 OK\r\nContent-Type: text/xml\r\nContent-Length: %d\r\n\r\n%s", bl, body);
	return buf;
}

static const char FAULT_701[] =
    "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 75\r\n\r\n"
    "<s:Fault><detail><UPnPError><errorCode>701</errorCode></UPnPError></detail>";

static int get(const char *path, http_response_t *r, size_t max, int timeout_ms)
{
	return http_request(IP, SONOS_PORT, "GET", path, NULL, NULL, 0, r, max, timeout_ms);
}

// ---- HTTP client ------------------------------------------------------------------

static void http_complete_and_cut(void)
{
	http_response_t r;
	fake_one("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello");
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_OK);
	CHECK_INT(r.status, 200); CHECK_INT(r.len, 5); CHECK_STR(r.body, "hello");
	http_response_free(&r);
	fake_stop(); // joins the fake speaker: its record of the request is complete
	CHECK(strstr(fake.req[0], "GET /x HTTP/1.1\r\n") == fake.req[0]);
	CHECK(strstr(fake.req[0], "\r\nUser-Agent: Sonnis/test (Nintendo 3DS)\r\n") != NULL);

	// Speaker drops the connection 3 bytes short (audit V6).
	fake_one("HTTP/1.1 200 OK\r\nContent-Length: 8\r\n\r\nhello");
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_ERR_IO);
	CHECK(r.body == NULL);
	http_response_free(&r);
	fake_stop();

	// Chunked reply that stops mid-chunk.
	fake_one("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n20\r\n<a>partial");
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_ERR_IO);
	CHECK(r.body == NULL);
	http_response_free(&r);
	fake_stop();

	// No length: read to close is still fine.
	fake_one("HTTP/1.1 200 OK\r\n\r\nuntil close");
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_OK);
	CHECK_STR(r.body, "until close");
	http_response_free(&r);
	fake_stop();

	// Chunked, delivered in two pieces with a pause in between.
	script_t s = { .data = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nRock\r\n6\r\n & Rol\r\n1\r\nl\r\n0\r\n\r\n",
	               .stall_ms = 300, .stall_after = 50 };
	fake_start(&s, 1);
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_OK);
	CHECK_STR(r.body, "Rock & Roll");
	http_response_free(&r);
	fake_stop();
}

static void http_bad_framing(void)
{
	http_response_t r;
	static const char *bad[] = {
		"HTTP/1.1 200 OK\r\nContent-Length: -5\r\n\r\nhello",
		"HTTP/1.1 200 OK\r\nContent-Length: 5x\r\n\r\nhello",
		"SSH-2.0-OpenSSH\r\n\r\n",
	};
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		fake_one(bad[i]);
		CHECK_INT(get("/x", &r, 4096, 2000), HTTP_ERR_PROTO);
		http_response_free(&r);
		fake_stop();
	}
	// Closed before the headers were complete: a lost reply, not a bad one.
	fake_one("HTTP/1.1 200 OK\r\nContent-Le");
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_ERR_IO);
	http_response_free(&r);
	fake_stop();
	fake_one(NULL);
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_ERR_IO);
	http_response_free(&r);
	fake_stop();
	// Non-2xx: body still delivered so a fault can be read.
	fake_one(FAULT_701);
	CHECK_INT(get("/x", &r, 4096, 2000), HTTP_ERR_STATUS);
	CHECK_INT(r.status, 500);
	CHECK(r.body && strstr(r.body, "701"));
	http_response_free(&r);
	fake_stop();
}

static void http_size_caps(void)
{
	http_response_t r;
	// Declared too big: refused as soon as the headers arrive.
	fake_one("HTTP/1.1 200 OK\r\nContent-Length: 100000000\r\n\r\nxx");
	CHECK_INT(get("/x", &r, 64 * 1024, 2000), HTTP_ERR_TOOBIG);
	http_response_free(&r);
	fake_stop();
	// Undeclared and too big: refused once the cap is reached.
	size_t big = 300 * 1024;
	char *data = malloc(big + 64);
	int hl = sprintf(data, "HTTP/1.1 200 OK\r\n\r\n");
	memset(data + hl, 'A', big);
	script_t s = { .data = data, .len = (size_t)hl + big };
	fake_start(&s, 1);
	CHECK_INT(get("/x", &r, 64 * 1024, 2000), HTTP_ERR_TOOBIG);
	http_response_free(&r);
	fake_stop();
	free(data);
}

static void http_stalls(void)
{
	http_response_t r;
	// Headers, then silence longer than the timeout.
	script_t s = { .data = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", .stall_ms = 1500, .stall_after = 20 };
	fake_start(&s, 1);
	u64 t0 = osGetTime();
	CHECK_INT(get("/x", &r, 4096, 400), HTTP_ERR_TIMEOUT);
	u64 took = osGetTime() - t0;
	CHECK(took >= 350 && took < 1400);
	http_response_free(&r);
	fake_stop();
	// Nobody listening: connect fails (with its one retry), quickly.
	t0 = osGetTime();
	CHECK_INT(http_request(IP, 9, "GET", "/", NULL, NULL, 0, &r, 4096, 400), HTTP_ERR_CONNECT);
	CHECK(osGetTime() - t0 < 3000);
	http_response_free(&r);
}

static void http_request_line_guard(void)
{
	http_response_t r;
	fake_one("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
	// CR/LF or other control bytes in any part: refused before connecting (V8).
	CHECK_INT(get("/a\r\nX-Evil: 1", &r, 4096, 500), HTTP_ERR_PROTO);
	CHECK_INT(get("/a\n", &r, 4096, 500), HTTP_ERR_PROTO);
	CHECK_INT(http_request(IP, SONOS_PORT, "GET\r\n", "/", NULL, NULL, 0, &r, 4096, 500), HTTP_ERR_PROTO);
	CHECK_INT(http_request("127.0.0.1\r\n", SONOS_PORT, "GET", "/", NULL, NULL, 0, &r, 4096, 500), HTTP_ERR_PROTO);
	CHECK_INT(http_request(IP, 0, "GET", "/", NULL, NULL, 0, &r, 4096, 500), HTTP_ERR_PROTO);
	CHECK_INT(http_request(IP, 70000, "GET", "/", NULL, NULL, 0, &r, 4096, 500), HTTP_ERR_PROTO);
	svcSleepThread(100 * 1000000LL);
	CHECK_INT(conns(), 0);
	http_response_free(&r);
	fake_stop();
}

// ---- SOAP retry policy through the real socket loop -------------------------------

static void soap_retries(void)
{
	// Reply lost on a repeatable action: retried once, succeeds.
	script_t lost_then_ok[2] = { { .data = NULL }, { .data = soap_ok("<u:PlayResponse/>") } };
	fake_start(lost_then_ok, 2);
	CHECK_INT(sonos_play(IP), HTTP_OK);
	CHECK_INT(conns(), 2);
	fake_stop();

	// Same for a cut-off reply (was taken as complete before the V6 fix).
	script_t cut_then_ok[2] = { { .data = "HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n<s:Env" },
	                            { .data = soap_ok("<u:PlayResponse/>") } };
	fake_start(cut_then_ok, 2);
	CHECK_INT(sonos_play(IP), HTTP_OK);
	CHECK_INT(conns(), 2);
	fake_stop();

	// Same for a chunked reply cut off before its final 0-size chunk.
	script_t chunk_cut_then_ok[2] = {
		{ .data = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n20\r\n<s:Env" },
		{ .data = soap_ok("<u:PlayResponse/>") } };
	fake_start(chunk_cut_then_ok, 2);
	CHECK_INT(sonos_play(IP), HTTP_OK);
	CHECK_INT(conns(), 2);
	fake_stop();

	// ...but not for Next, which must not be repeated.
	script_t chunk_cut[1] = {
		{ .data = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n" } };
	fake_start(chunk_cut, 1);
	CHECK_INT(sonos_next(IP), HTTP_ERR_IO);
	svcSleepThread(300 * 1000000LL);
	CHECK_INT(conns(), 1);
	fake_stop();

	// Reply lost on Next: repeating it would skip two tracks. Not retried.
	script_t lost[1] = { { .data = NULL } };
	fake_start(lost, 1);
	CHECK(sonos_next(IP) != HTTP_OK);
	svcSleepThread(300 * 1000000LL);
	CHECK_INT(conns(), 1);
	fake_stop();

	// UPnP 701 (busy): retried even for Next, since nothing was done.
	script_t busy_then_ok[2] = { { .data = FAULT_701 }, { .data = soap_ok("<u:NextResponse/>") } };
	fake_start(busy_then_ok, 2);
	CHECK_INT(sonos_next(IP), HTTP_OK);
	CHECK_INT(conns(), 2);
	fake_stop();

	// Other faults are final, and the code is reported.
	fake_one("HTTP/1.1 500 Internal Server Error\r\nContent-Length: 26\r\n\r\n<errorCode>714</errorCode>");
	CHECK_INT(sonos_play(IP), HTTP_ERR_STATUS);
	CHECK_INT(soap_last_upnp_error(), 714);
	CHECK_INT(conns(), 1);
	fake_stop();
}

// ---- values from the speaker ----------------------------------------------------------

static void untrusted_numbers(void)
{
	static const struct { const char *in; int want; } T[] = {
		{ "0:03:45", 225 }, { "1:00:00", 3600 }, { " 0:00:01", 1 }, { "00:00:00", 0 },
		{ "NOT_IMPLEMENTED", 0 }, { "", 0 }, { "1:2", 0 }, { "-1:00:00", 0 }, { "1:-5:00", 0 },
		{ "99999999999:59:59", 99999 * 3600 + 59 * 60 + 59 },   // capped, no signed overflow (V15)
		{ "1:99999999999999:1", 3600 + 99999 * 60 + 1 },
	};
	for (size_t i = 0; i < sizeof T / sizeof *T; i++) CHECK_INT(sonos_parse_time(T[i].in), T[i].want);

	static const struct { const char *v; int want; } V[] = {
		{ "23", 23 }, { "100", 100 }, { "250", 100 }, { "-5", 0 }, { "0", 0 },
	};
	for (size_t i = 0; i < sizeof V / sizeof *V; i++) {
		char inner[128];
		snprintf(inner, sizeof inner, "<u:GetVolumeResponse><CurrentVolume>%s</CurrentVolume></u:GetVolumeResponse>", V[i].v);
		fake_one(soap_ok(inner));
		int vol = -1;
		CHECK_INT(sonos_get_volume(IP, &vol), HTTP_OK);
		CHECK_INT(vol, V[i].want);
		fake_stop();
	}
	// Missing element: an error, not a made-up value.
	fake_one(soap_ok("<u:GetVolumeResponse/>"));
	int vol = 42;
	CHECK_INT(sonos_get_volume(IP, &vol), HTTP_ERR_PROTO);
	CHECK_INT(vol, 42);
	fake_stop();
}

static void browse_entry_cap(void)
{
	// A reply stuffed with 2000 entries when 10 were asked for (V9).
	size_t cap = 2000 * 64 + 1024;
	char *didl = malloc(cap), *esc = malloc(cap * 6), *inner = malloc(cap * 6 + 256);
	strcpy(didl, "<DIDL-Lite>");
	for (int i = 0; i < 2000; i++) strcat(didl, i % 2 ? "<item id=\"x\"></item>" : "<container id=\"c\"></container>");
	strcat(didl, "</DIDL-Lite>");
	CHECK(xml_escape(didl, esc, cap * 6) != (size_t)-1);
	sprintf(inner, "<u:BrowseResponse><Result>%s</Result><NumberReturned>2000</NumberReturned>"
	               "<TotalMatches>2000</TotalMatches></u:BrowseResponse>", esc);
	char *resp = malloc(strlen(inner) + 512);
	static const char HEAD[] = "<s:Envelope><s:Body>", TAIL[] = "</s:Body></s:Envelope>";
	sprintf(resp, "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n%s%s%s",
	        strlen(inner) + sizeof HEAD - 1 + sizeof TAIL - 1, HEAD, inner, TAIL);
	fake_one(resp);
	lib_list_t l = { 0 };
	CHECK_INT(sonos_browse(IP, "A:TRACKS", 0, 10, &l), HTTP_OK);
	CHECK(l.count <= 10);
	CHECK_INT(l.total, 2000);
	lib_list_clear(&l);
	fake_stop();
	free(didl); free(esc); free(inner); free(resp);
}

// ---- album art --------------------------------------------------------------------

// A valid 2x2 RGB PNG, and the same file claiming to be 5000 x 5000.
static const unsigned char PNG_2X2[] = {
	0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
	0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x02, 0x00, 0x00, 0x00, 0xfd, 0xd4, 0x9a,
	0x73, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0x00,
	0x44, 0x0c, 0x60, 0xf2, 0x3f, 0x00, 0x1b, 0xf2, 0x03, 0xfd, 0xf3, 0xe7, 0x4b, 0xb1, 0x00, 0x00,
	0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};

static void serve_png(const unsigned char *png, size_t n)
{
	static char buf[512];
	int hl = sprintf(buf, "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: %zu\r\n\r\n", n);
	memcpy(buf + hl, png, n);
	script_t s = { .data = buf, .len = (size_t)hl + n };
	fake_start(&s, 1);
}

// ---- a large but valid PNG, made at run time --------------------------------------
// An all-black 8-bit greyscale image of w x h. The pixel data is all zero
// bytes, which deflate (fixed Huffman codes) packs as runs of 258, so even
// 2048 x 2048 is only ~26 KB.

typedef struct { unsigned char *p; size_t n; u32 acc; int bits; } bitw_t;

static void bw_put(bitw_t *b, u32 v, int n) // n bits, least significant first
{
	b->acc |= v << b->bits;
	b->bits += n;
	while (b->bits >= 8) { b->p[b->n++] = (unsigned char)b->acc; b->acc >>= 8; b->bits -= 8; }
}

static void bw_code(bitw_t *b, u32 code, int n) // a Huffman code, most significant bit first
{
	for (int i = n - 1; i >= 0; i--) bw_put(b, (code >> i) & 1, 1);
}

static u32 crc32_of(const unsigned char *p, size_t n)
{
	u32 c = 0xFFFFFFFFu;
	for (size_t i = 0; i < n; i++) {
		c ^= p[i];
		for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
	}
	return ~c;
}

static void put_be32(unsigned char *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (unsigned char)v; }

static size_t put_chunk(unsigned char *out, const char *type, const unsigned char *data, u32 n)
{
	put_be32(out, n);
	memcpy(out + 4, type, 4);
	if (n) memcpy(out + 8, data, n);
	put_be32(out + 8 + n, crc32_of(out + 4, n + 4));
	return 12 + (size_t)n;
}

static unsigned char *make_black_png(u32 w, u32 h, size_t *len)
{
	size_t raw = (size_t)h * (w + 1); // a filter byte (0) before each row
	size_t zcap = raw / 258 * 2 + 1024;
	unsigned char *z = calloc(1, zcap);
	bitw_t b = { .p = z };
	bw_put(&b, 0x78, 8); bw_put(&b, 0x01, 8);  // zlib header
	bw_put(&b, 1, 1); bw_put(&b, 1, 2);         // final block, fixed Huffman
	bw_code(&b, 0x30, 8);                       // literal 0
	size_t left = raw - 1;
	for (; left >= 258; left -= 258) { bw_code(&b, 0xC5, 8); bw_code(&b, 0, 5); } // length 258, distance 1
	for (; left; left--) bw_code(&b, 0x30, 8);
	bw_code(&b, 0, 7);                          // end of block
	if (b.bits) bw_put(&b, 0, 8 - b.bits);
	u32 a = 1, s = 0; // Adler-32 of `raw` zero bytes
	for (size_t i = 0; i < raw; i++) { s = (s + a) % 65521; }
	u32 adler = (s << 16) | a;
	unsigned char tail[4]; put_be32(tail, adler);
	memcpy(z + b.n, tail, 4); b.n += 4;

	unsigned char *png = malloc(b.n + 64);
	static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
	memcpy(png, sig, 8);
	size_t n = 8;
	unsigned char ihdr[13] = { 0 };
	put_be32(ihdr, w); put_be32(ihdr + 4, h);
	ihdr[8] = 8; // bit depth; colour type 0 (grey), no interlace
	n += put_chunk(png + n, "IHDR", ihdr, 13);
	n += put_chunk(png + n, "IDAT", z, (u32)b.n);
	n += put_chunk(png + n, "IEND", NULL, 0);
	free(z);
	*len = n;
	return png;
}

static char *png_reply;

static void serve_big_png(u32 w, u32 h)
{
	size_t n;
	unsigned char *png = make_black_png(w, h, &n);
	png_reply = malloc(n + 128);
	int hl = sprintf(png_reply, "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: %zu\r\n\r\n", n);
	memcpy(png_reply + hl, png, n);
	free(png);
	script_t s = { .data = png_reply, .len = (size_t)hl + n };
	fake_start(&s, 1);
}

static void album_art(void)
{
	serve_png(PNG_2X2, sizeof PNG_2X2);
	u32 *px = albumart_fetch(IP, "/getaa?s=1&u=x");
	CHECK(px != NULL);
	free(px);
	fake_stop();

	// Oversized dimensions (V7): refused before any big allocation. The CRC
	// is left stale; stb checks dimensions first either way.
	unsigned char big[sizeof PNG_2X2];
	memcpy(big, PNG_2X2, sizeof big);
	big[18] = 0x13; big[19] = 0x88; // width 5000
	big[22] = 0x13; big[23] = 0x88; // height 5000
	serve_png(big, sizeof big);
	CHECK(albumart_fetch(IP, "/getaa?s=1&u=x") == NULL);
	fake_stop();

	// Within 4096 px per side but too many pixels in all: refused from the
	// header, so a 4096 x 4096 cover can't take 64 MB to decode.
	serve_big_png(2048, 2048); // the largest accepted
	px = albumart_fetch(IP, "/getaa?s=1&u=big");
	CHECK(px != NULL);
	if (px) CHECK_INT(px[0], 0x000000FF); // black, opaque
	free(px);
	fake_stop(); free(png_reply);
	serve_big_png(2049, 2048);
	CHECK(albumart_fetch(IP, "/getaa?s=1&u=big") == NULL);
	fake_stop(); free(png_reply);
	serve_big_png(4096, 1100);
	CHECK(albumart_fetch(IP, "/getaa?s=1&u=big") == NULL);
	fake_stop(); free(png_reply);

	// Not an image at all.
	fake_one("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nJUNK");
	CHECK(albumart_fetch(IP, "/a.jpg") == NULL);
	fake_stop();

	// Absolute URLs: https, bad port and CR/LF never reach the network.
	fake_one("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
	CHECK(albumart_fetch(IP, "https://192.0.2.1/a.jpg") == NULL);
	CHECK(albumart_fetch(IP, "http://127.0.0.1:99999/a.jpg") == NULL);
	CHECK(albumart_fetch(IP, "http://127.0.0.1:1400/a.jpg\r\nX: y") == NULL);
	CHECK(albumart_fetch(IP, "/a.jpg\r\nX: y") == NULL);
	CHECK(albumart_fetch(IP, NULL) == NULL);
	CHECK(albumart_fetch(IP, "") == NULL);
	svcSleepThread(100 * 1000000LL);
	CHECK_INT(conns(), 0);
	fake_stop();
}

// ---- files on the "SD card" ---------------------------------------------------------

static void history_cap(void)
{
	mkdir("sdmc:", 0700);
	mkdir("sdmc:/3ds", 0700);
	mkdir(SETTINGS_DIR, 0700);
	FILE *f = fopen(SETTINGS_DIR "/history.txt", "w");
	CHECK(f != NULL);
	if (!f) return;
	for (int i = 0; i < 500; i++) fprintf(f, "Song %d\tArtist\tx-file-cifs://example/%d.mp3\t\n", i, i);
	// An over-long line and a line with no URI are handled too.
	for (int i = 0; i < 5000; i++) fputc('A', f);
	fputs("\nno fields at all\n", f);
	fclose(f);
	lib_list_t l = { 0 };
	history_load(&l);
	CHECK_INT(l.count, MAX_HISTORY);
	CHECK_STR(l.items[0].title, "Song 0");
	lib_list_clear(&l);
	remove(SETTINGS_DIR "/history.txt");
}

static long file_size(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

static bool file_contains(const char *path, const char *needle)
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	static char buf[1 << 20];
	size_t n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = 0;
	return strstr(buf, needle) != NULL;
}

static void log_redaction(void)
{
	// A failing album-art fetch is logged; its query string (track and
	// account ids) must not be (audit V5).
	script_t s = { .data = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", .stall_ms = 1000, .stall_after = 10 };
	fake_start(&s, 1);
	http_response_t r;
	CHECK_INT(get("/getaa?s=1&u=x-sonos-spotify%3aSECRETTRACK%3fsn%3d7", &r, 4096, 300), HTTP_ERR_TIMEOUT);
	http_response_free(&r);
	fake_stop();
	CHECK(file_contains(NETLOG_FILE, "/getaa?..."));
	CHECK(!file_contains(NETLOG_FILE, "SECRETTRACK"));
	char lines[NETLOG_LINES][NETLOG_WIDTH];
	int n = netlog_copy(lines, NETLOG_LINES);
	CHECK(n > 0);
	for (int i = 0; i < n; i++) CHECK(!strstr(lines[i], "SECRETTRACK"));
}

static void log_rotation(void)
{
	// The log never grows past two files of about NETLOG_FILE_MAX (V5).
	remove(NETLOG_FILE);
	remove(NETLOG_FILE_OLD);
	char line[200];
	memset(line, 'x', sizeof line - 1);
	line[sizeof line - 1] = 0;
	long written = 0;
	while (written < 3L * NETLOG_FILE_MAX) {
		netlog_file_line(line);
		written += (long)sizeof line;
	}
	long cur = file_size(NETLOG_FILE), old = file_size(NETLOG_FILE_OLD);
	CHECK(cur > 0 && cur <= NETLOG_FILE_MAX + (long)sizeof line);
	CHECK(old > NETLOG_FILE_MAX && old <= NETLOG_FILE_MAX + (long)sizeof line);
	// netlog() goes through the same path.
	for (int i = 0; i < 2000; i++) netlog("event %d %s", i, line);
	CHECK(file_size(NETLOG_FILE) <= NETLOG_FILE_MAX + 400);
	CHECK(file_size(NETLOG_FILE_OLD) <= NETLOG_FILE_MAX + 400);
}

static void *log_writer(void *arg)
{
	for (int i = 0; i < 1500; i++) netlog("thread %d line %d ..........................................", (int)(long)arg, i);
	return NULL;
}

static void log_concurrent(void)
{
	// The worker, diagnostics and the log server can all append at once;
	// rotation must stay consistent (sizes bounded, no lost file).
	pthread_t t[4];
	for (long i = 0; i < 4; i++) pthread_create(&t[i], NULL, log_writer, (void *)i);
	for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
	long cur = file_size(NETLOG_FILE), old = file_size(NETLOG_FILE_OLD);
	CHECK(cur > 0 && cur <= NETLOG_FILE_MAX + 200);
	CHECK(old > NETLOG_FILE_MAX && old <= NETLOG_FILE_MAX + 200);
}

static int file_mode(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 ? (int)(st.st_mode & 0777) : -1;
}

static void files_owner_only(void)
{
	// Files the app creates are owner-only (the console's FAT ignores the
	// mode; a host file system does not). umask 0 so the mode is the code's.
	mode_t old_mask = umask(0);
	mkdir("sdmc:", 0700);
	mkdir("sdmc:/3ds", 0700);
	mkdir(SETTINGS_DIR, 0700);
	remove(SETTINGS_DIR "/settings.ini");
	remove(SETTINGS_DIR "/history.txt");
	remove(NETLOG_FILE);
	settings_t st;
	settings_defaults(&st);
	CHECK(settings_save(&st));
	CHECK_INT(file_mode(SETTINGS_DIR "/settings.ini"), 0600);
	lib_item_t it = { .title = "Song", .subtitle = "Artist", .uri = "x-file-cifs://example/1.mp3" };
	history_add(&it);
	CHECK_INT(file_mode(SETTINGS_DIR "/history.txt"), 0600);
	netlog_file_line("mode check");
	CHECK_INT(file_mode(NETLOG_FILE), 0600);
	// Saving again replaces the contents and keeps the mode.
	CHECK(settings_save(&st));
	CHECK_INT(file_mode(SETTINGS_DIR "/settings.ini"), 0600);
	settings_t back;
	CHECK(settings_load(&back));
	umask(old_mask);
}

int main(void)
{
	// Everything the code writes goes under a fresh scratch directory.
	char dir[] = "build/net-XXXXXX";
	if (!mkdtemp(dir) || chdir(dir)) { perror("scratch dir"); return 2; }
	netlog_init();
	RUN(http_complete_and_cut); RUN(http_bad_framing); RUN(http_size_caps); RUN(http_stalls);
	RUN(http_request_line_guard); RUN(soap_retries); RUN(untrusted_numbers); RUN(browse_entry_cap);
	RUN(album_art); RUN(history_cap); RUN(log_redaction); RUN(log_rotation);
	RUN(log_concurrent); RUN(files_owner_only);
	TEST_SUMMARY("net (fake speaker)");
}
