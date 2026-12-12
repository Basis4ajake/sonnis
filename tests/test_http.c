// http_parse: response framing, Content-Length, chunked decoding, URLs, the
// request-line guard, log redaction and the SOAP retry policy.
#include "test.h"
#include "http_parse.h"

#include <limits.h>

static void headers_end_cases(void)
{
	size_t hl = 99;
	CHECK(!http_headers_end("", &hl));
	CHECK(!http_headers_end("HTTP/1.1 200 OK\r\n", &hl));
	CHECK(!http_headers_end("HTTP/1.1 200 OK\r\nA: b\r\n\r", &hl));
	CHECK(http_headers_end("HTTP/1.1 200 OK\r\n\r\n", &hl)); CHECK_INT(hl, 19);
	CHECK(http_headers_end("HTTP/1.1 200 OK\r\n\r\nbody\r\n\r\n", &hl)); CHECK_INT(hl, 19);
}

static long cl(const char *head)
{
	char *b = t_dup(head, strlen(head));
	size_t hl = 0;
	long v = http_headers_end(b, &hl) ? http_content_length(b, hl) : -99;
	free(b);
	return v;
}

static void content_length_cases(void)
{
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\n"), 12);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\ncontent-length:0\r\n\r\n"), 0);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nCONTENT-LENGTH: \t 7 \t\r\n\r\n"), 7);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nServer: x\r\n\r\n"), HTTP_LEN_NONE);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nX-Content-Length: 5\r\n\r\n"), HTTP_LEN_NONE); // name must start the line
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: +5\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: 0x10\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: 5x\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: 5 6\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length:\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999999\r\n\r\n"), HTTP_LEN_BAD);
	CHECK_INT(cl("HTTP/1.1 200 OK\r\nContent-Length: 1000000000\r\n\r\n"), 1000000000L); // big but sane
	// The header is only looked for inside the header block, never in the body.
	const char *r = "HTTP/1.1 200 OK\r\nA: b\r\n\r\n\r\nContent-Length: 3\r\n";
	size_t hl = 0;
	CHECK(http_headers_end(r, &hl));
	CHECK_INT(http_content_length(r, hl), HTTP_LEN_NONE);
}

static void eof_cases(void)
{
	CHECK_INT(http_eof_result(110, 100, 10), HTTP_OK);
	CHECK_INT(http_eof_result(109, 100, 10), HTTP_ERR_IO);   // cut short: never "complete"
	CHECK_INT(http_eof_result(100, 100, 0), HTTP_OK);
	CHECK_INT(http_eof_result(500, 100, HTTP_LEN_NONE), HTTP_OK); // read-to-close is fine
	CHECK_INT(http_eof_result(50, 0, HTTP_LEN_NONE), HTTP_ERR_IO); // headers never finished
	CHECK_INT(http_eof_result(0, 0, HTTP_LEN_NONE), HTTP_ERR_IO);  // closed without a word
	CHECK_INT(http_eof_result(120, 100, 10), HTTP_OK);        // extra bytes do no harm
}

static void chunked_detection(void)
{
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\ntransfer-encoding: CHUNKED\r\nA: b"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: identity\r\nX-Note: chunked"));  // audit V12
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nX-Transfer-Encoding: chunked"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunk"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK"));
	// Whole tokens only.
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: notchunked"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunkedx"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip;chunked"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked x"));
	CHECK(!http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding:"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding:chunked"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: \tChunked \r\n"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip,chunked"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked , gzip"));
	CHECK(http_is_chunked("HTTP/1.1 200 OK\r\nTransfer-Encoding: x-notchunked, chunked\r\n"));
}

static void dechunk_case(const char *in, long want_len, const char *want, bool want_complete)
{
	char *b = t_dup(in, strlen(in));
	bool complete = !want_complete;
	long n = http_dechunk(b, strlen(in), &complete);
	CHECK_INT(n, want_len);
	if (n >= 0 && want) { CHECK(memcmp(b, want, (size_t)n) == 0); CHECK(b[n] == 0); }
	if (n >= 0) CHECK(complete == want_complete);
	free(b);
}

static void dechunk_cases(void)
{
	dechunk_case("5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n", 11, "hello world", true);
	dechunk_case("A\r\n0123456789\r\n0\r\n\r\n", 10, "0123456789", true);
	dechunk_case("a;ext=1\r\n0123456789\r\n0\r\n\r\n", 10, "0123456789", true); // chunk extension ignored
	dechunk_case("0\r\n\r\n", 0, "", true);
	dechunk_case("3\r\nabc\r\n0\r\nX-Trailer: 1\r\n\r\n", 3, "abc", true); // trailers ignored
	dechunk_case("3\r\nabc\r\n0\r\n", 3, "abc", true);   // final chunk seen, blank line lost
	// Cut short (the connection dropped): decode what is there, not complete.
	dechunk_case("", 0, "", false);
	dechunk_case("5\r\nhel", 3, "hel", false);               // mid-chunk
	dechunk_case("5\r\nhello", 5, "hello", false);           // no trailing CRLF, no final chunk
	dechunk_case("5\r\nhello\r\n", 5, "hello", false);     // final chunk missing
	dechunk_case("5", -1, NULL, false);                       // size line never ends
	// Hostile sizes: huge, overflowing, or sign/prefix junk. Never past the end.
	dechunk_case("FFFFFFFF\r\nabc", 3, "abc", false);
	dechunk_case("FFFFFFFFFFFFFFFFFFFFFFFF\r\nabc", 3, "abc", false);
	dechunk_case("-5\r\nabc", -1, NULL, false);              // no digits: malformed
	dechunk_case("\r\nabc", -1, NULL, false);
	dechunk_case("0x5\r\nabcde", 0, "", true);               // reads as "0": the last chunk
	// complete may be NULL.
	char nb[] = "3\r\nabc\r\n0\r\n\r\n";
	CHECK_INT(http_dechunk(nb, strlen(nb), NULL), 3);
}

static int finish(const char *raw, int *status, char **body, size_t *blen)
{
	char *b = t_dup(raw, strlen(raw));
	int rc = http_finish_response(b, strlen(raw), status, blen);
	*body = b;
	return rc;
}

static void finish_cases(void)
{
	int st; char *b; size_t n;
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nhi", &st, &b, &n), HTTP_OK);
	CHECK_INT(st, 200); CHECK_INT(n, 2); CHECK_STR(b, "hi"); free(b);
	CHECK_INT(finish("HTTP/1.0 204 No Content\r\n\r\n", &st, &b, &n), HTTP_OK);
	CHECK_INT(n, 0); free(b);
	CHECK_INT(finish("HTTP/1.1 500 Internal Server Error\r\n\r\n<errorCode>701</errorCode>", &st, &b, &n), HTTP_ERR_STATUS);
	CHECK_INT(st, 500); CHECK_INT(soap_fault_code(b), 701); free(b);
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n", &st, &b, &n), HTTP_OK);
	CHECK_INT(n, 3); CHECK_STR(b, "abc"); free(b);
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3", &st, &b, &n), HTTP_ERR_PROTO); free(b);
	// Chunked reply cut off by a closed connection: a dropped reply, not a
	// complete one, so the caller's retry policy applies.
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n20\r\n<a>partial", &st, &b, &n), HTTP_ERR_IO);
	CHECK_INT(n, 0); CHECK_STR(b, ""); free(b);
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n", &st, &b, &n), HTTP_ERR_IO);
	CHECK_INT(n, 0); free(b);
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", &st, &b, &n), HTTP_ERR_IO);
	CHECK_INT(n, 0); free(b);
	CHECK_INT(finish("HTTP/1.1 500 Error\r\nTransfer-Encoding: chunked\r\n\r\n5\r\n<err", &st, &b, &n), HTTP_ERR_IO);
	free(b);
	// Complete, with a trailer.
	CHECK_INT(finish("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\nX-T: 1\r\n\r\n", &st, &b, &n), HTTP_OK);
	CHECK_INT(n, 3); CHECK_STR(b, "abc"); free(b);
	// Not a response.
	static const char *bad[] = {
		"", "HTTP/1.1", "HTTP/1.1 200", "HTTP/1.1 200 OK", "HTTP/1.1 200 OK\r\n",
		"HTTP/2 200 OK\r\n\r\n", "HTTP/1.1 2x0 OK\r\n\r\n", "HTTP/1.1  200 OK\r\n\r\n",
		"ICY 200 OK\r\n\r\n", "http/1.1 200 OK\r\n\r\n", "HTTP/1.1 -20 OK\r\n\r\n",
	};
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		CHECK_INT(finish(bad[i], &st, &b, &n), HTTP_ERR_PROTO);
		CHECK_INT(n, 0);
		free(b);
	}
	CHECK_INT(finish("HTTP/1.1 302 Found\r\n\r\n", &st, &b, &n), HTTP_ERR_STATUS); CHECK_INT(st, 302); free(b);
}

static void url_cases(void)
{
	char host[16], path[32]; int port;
	CHECK(http_parse_url("http://192.0.2.10:1400/xml/device_description.xml", host, sizeof host, &port, path, sizeof path));
	CHECK_STR(host, "192.0.2.10"); CHECK_INT(port, 1400); CHECK_STR(path, "/xml/device_description.xml");
	CHECK(http_parse_url("http://192.0.2.10", host, sizeof host, &port, path, sizeof path));
	CHECK_INT(port, 80); CHECK_STR(path, "/");
	CHECK(http_parse_url("http://192.0.2.10/a:b", host, sizeof host, &port, path, sizeof path));
	CHECK_STR(host, "192.0.2.10"); CHECK_INT(port, 80); CHECK_STR(path, "/a:b");
	CHECK(http_parse_url("http://192.0.2.10:65535/", host, sizeof host, &port, path, sizeof path)); CHECK_INT(port, 65535);
	static const char *bad[] = {
		"https://192.0.2.10/", "ftp://x/", "http://", "http:///x", "http://:80/",
		"http://192.0.2.10:/", "http://192.0.2.10:0/", "http://192.0.2.10:65536/",
		"http://192.0.2.10:99999999999/", "http://192.0.2.10:-1/", "http://192.0.2.10:+80/",
		"http://192.0.2.10:8a/", "http://192.0.2.10/a\r\nHost: evil", "http://192.0.2.10/\n",
		"http://192.0.2.10/\x7f", "http://a-very-long-host-name.example.com/", // longer than host[]
		"",
	};
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		strcpy(host, "stale");
		CHECK(!http_parse_url(bad[i], host, sizeof host, &port, path, sizeof path));
		CHECK(strlen(host) < sizeof host);
	}
	// A path that does not fit is rejected, like an over-long host, rather
	// than cut down to a different path.
	char small[8];
	strcpy(host, "stale");
	CHECK(!http_parse_url("http://192.0.2.1/abcdefghijkl", host, sizeof host, &port, small, sizeof small));
	CHECK_STR(small, ""); CHECK_STR(host, ""); CHECK_INT(port, 0);
	CHECK(!http_parse_url("http://192.0.2.1/abcdefg", host, sizeof host, &port, small, sizeof small)); // 8 + NUL
	CHECK(http_parse_url("http://192.0.2.1/abcdef", host, sizeof host, &port, small, sizeof small));  // exactly fits
	CHECK_STR(small, "/abcdef");
}

static void line_safe_cases(void)
{
	CHECK(http_line_safe("/getaa?s=1&u=x-sonos-http%3a"));
	CHECK(http_line_safe(""));
	CHECK(http_line_safe("caf\xC3\xA9"));
	CHECK(!http_line_safe("/a\r\nX: y"));
	CHECK(!http_line_safe("/a\n"));
	CHECK(!http_line_safe("/a\tb"));
	CHECK(!http_line_safe("\x7f"));
}

static void log_path_cases(void)
{
	char out[96];
	http_log_path("/MediaRenderer/AVTransport/Control", out, sizeof out);
	CHECK_STR(out, "/MediaRenderer/AVTransport/Control");
	http_log_path("/getaa?s=1&u=x-sonos-spotify%3aspotify%3atrack%3aSECRET", out, sizeof out);
	CHECK_STR(out, "/getaa?...");
	CHECK(!strstr(out, "SECRET"));
	char tiny[8];
	http_log_path("/abcdefghij?secret", tiny, sizeof tiny);
	CHECK(strlen(tiny) < sizeof tiny); CHECK(!strstr(tiny, "secret"));
	char t3[3];
	http_log_path("/a?b", t3, sizeof t3);
	CHECK(strlen(t3) < sizeof t3); CHECK(!strchr(t3, 'b'));
	char t1[1] = { 'x' };
	http_log_path("/a?b", t1, sizeof t1);
	CHECK(t1[0] == 0);
}

static void soap_policy(void)
{
	// Lost reply: repeat only what is safe to repeat.
	CHECK(soap_should_retry(HTTP_ERR_TIMEOUT, 0, "Play"));
	CHECK(soap_should_retry(HTTP_ERR_IO, 0, "SetVolume"));
	CHECK(soap_should_retry(HTTP_ERR_TIMEOUT, 0, "GetZoneGroupState"));
	static const char *unsafe[] = { "Next", "Previous", "AddURIToQueue", "RemoveTrackFromQueue",
	                                "DelegateGroupCoordinationTo", "BecomeCoordinatorOfStandaloneGroup" };
	for (size_t i = 0; i < sizeof unsafe / sizeof *unsafe; i++) {
		CHECK(!soap_is_idempotent(unsafe[i]));
		CHECK(!soap_should_retry(HTTP_ERR_TIMEOUT, 0, unsafe[i]));
		CHECK(!soap_should_retry(HTTP_ERR_IO, 0, unsafe[i]));
		CHECK(soap_should_retry(HTTP_ERR_STATUS, 701, unsafe[i])); // busy: nothing was done
	}
	// Speaker said no for another reason, or never answered at all.
	CHECK(!soap_should_retry(HTTP_ERR_STATUS, 0, "Play"));
	CHECK(!soap_should_retry(HTTP_ERR_STATUS, 402, "Play"));
	CHECK(!soap_should_retry(HTTP_ERR_STATUS, 714, "Seek"));
	CHECK(!soap_should_retry(HTTP_ERR_CONNECT, 0, "Play")); // connect has its own retry
	CHECK(!soap_should_retry(HTTP_ERR_PROTO, 0, "Play"));
	CHECK(!soap_should_retry(HTTP_ERR_ABORTED, 0, "Play"));
	CHECK(!soap_should_retry(HTTP_OK, 0, "Play"));
}

static void fault_cases(void)
{
	CHECK_INT(soap_fault_code(NULL), 0);
	CHECK_INT(soap_fault_code(""), 0);
	CHECK_INT(soap_fault_code("<s:Fault><detail><UPnPError><errorCode>701</errorCode></UPnPError></detail></s:Fault>"), 701);
	CHECK_INT(soap_fault_code("<errorCode> 402 </errorCode>"), 402);
	CHECK_INT(soap_fault_code("<errorCode>-1</errorCode>"), 0);
	CHECK_INT(soap_fault_code("<errorCode>70x</errorCode>"), 0);
	CHECK_INT(soap_fault_code("<errorCode>99999999999999</errorCode>"), 0);
	CHECK_INT(soap_fault_code("<errorCode></errorCode>"), 0);
	CHECK_INT(soap_fault_code("<errorCode>701"), 0);
}

static void strerror_cases(void)
{
	for (int e = -12; e <= 2; e++) CHECK(http_strerror(e) && http_strerror(e)[0]);
	CHECK_STR(http_strerror(HTTP_ERR_TIMEOUT), "speaker timed out");
}

// Every prefix of realistic responses and random damage: framing and
// decoding must stay in bounds and keep their documented results.
static void fuzz(void)
{
	static const char *RESP[] = {
	    "HTTP/1.1 200 OK\r\nCONTENT-LENGTH: 41\r\nContent-Type: text/xml\r\n\r\n"
	    "<s:Envelope><CurrentVolume>23</CurrentVolume></s:Envelope>",
	    "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nServer: Linux UPnP/1.0\r\n\r\n"
	    "1a\r\n<s:Envelope><Track>3</Tra\r\nf\r\nck></s:Envelope>\r\n0\r\n\r\n",
	    "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 60\r\n\r\n"
	    "<s:Fault><errorCode>701</errorCode></s:Fault>",
	};
	for (size_t r = 0; r < sizeof RESP / sizeof *RESP; r++) {
		size_t len = strlen(RESP[r]);
		for (size_t cut = 0; cut <= len; cut++) {
			char *b = t_dup(RESP[r], cut);
			size_t hl = 0;
			if (http_headers_end(b, &hl)) {
				CHECK(hl <= cut);
				long c = http_content_length(b, hl);
				CHECK(c == HTTP_LEN_NONE || c == HTTP_LEN_BAD || c >= 0);
				int e = http_eof_result(cut, hl, c);
				CHECK(e == HTTP_OK || e == HTTP_ERR_IO);
			}
			int st; size_t n;
			int rc = http_finish_response(b, cut, &st, &n);
			CHECK(rc == HTTP_OK || rc == HTTP_ERR_STATUS || rc == HTTP_ERR_PROTO || rc == HTTP_ERR_IO);
			CHECK(n <= cut);
			if (rc == HTTP_ERR_IO) CHECK_INT(n, 0);
			if (rc != HTTP_ERR_PROTO) { CHECK(b[n] == 0); soap_fault_code(b); }
			free(b);
		}
	}
	static const char NASTY[] = "\r\n:0123456789abcdefABCDEFxX;- \t\0\xFF";
	for (int iter = 0; iter < t_iters(30000); iter++) {
		const char *src = RESP[t_rand() % (sizeof RESP / sizeof *RESP)];
		size_t len = strlen(src);
		char *b = t_dup(src, len);
		int flips = 1 + (int)(t_rand() % 10);
		for (int f = 0; f < flips; f++) b[t_rand() % len] = NASTY[t_rand() % (sizeof NASTY - 1)];
		size_t blen = strlen(b); // a planted NUL ends the data early, as recv would not
		size_t hl = 0;
		if (http_headers_end(b, &hl)) http_content_length(b, hl);
		http_is_chunked(b);
		int st; size_t n;
		int rc = http_finish_response(b, blen, &st, &n);
		CHECK(n <= blen);
		if (rc != HTTP_ERR_PROTO) CHECK(st >= 0 && st <= 999);
		free(b);
		// Raw chunked bodies made of noise.
		size_t m = t_rand() % 64;
		char *c = malloc(m + 1);
		for (size_t i = 0; i < m; i++) c[i] = NASTY[t_rand() % (sizeof NASTY - 2)]; // no NUL
		c[m] = 0;
		bool done = false;
		long d = http_dechunk(c, m, &done);
		CHECK(d >= -1 && d <= (long)m);
		if (d >= 0) CHECK(c[d] == 0);
		free(c);
		// URLs made of noise.
		char url[48] = "http://", host[16], path[16]; int port;
		size_t u = 7 + t_rand() % 32;
		for (size_t i = 7; i < u; i++) url[i] = "0123456789.:/?a\r"[t_rand() % 16];
		url[u] = 0;
		if (http_parse_url(url, host, sizeof host, &port, path, sizeof path)) {
			CHECK(port >= 1 && port <= 65535);
			CHECK(host[0] && strlen(host) < sizeof host && strlen(path) < sizeof path);
			CHECK(http_line_safe(host) && http_line_safe(path));
		}
	}
}

int main(void)
{
	RUN(headers_end_cases); RUN(content_length_cases); RUN(eof_cases); RUN(chunked_detection);
	RUN(dechunk_cases); RUN(finish_cases); RUN(url_cases); RUN(line_safe_cases);
	RUN(log_path_cases); RUN(soap_policy); RUN(fault_cases); RUN(strerror_cases); RUN(fuzz);
	TEST_SUMMARY("http_parse");
}
