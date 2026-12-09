#include "http_parse.h"
#include "xml_util.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *http_strerror(int err)
{
	switch (err) {
	case HTTP_OK: return "OK";
	case HTTP_ERR_SOCKET: return "socket error";
	case HTTP_ERR_CONNECT: return "speaker unreachable";
	case HTTP_ERR_TIMEOUT: return "speaker timed out";
	case HTTP_ERR_IO: return "connection dropped";
	case HTTP_ERR_PROTO: return "bad response";
	case HTTP_ERR_NOMEM: return "out of memory";
	case HTTP_ERR_TOOBIG: return "response too large";
	case HTTP_ERR_STATUS: return "speaker rejected request";
	case HTTP_ERR_ABORTED: return "cancelled";
	default: return "unknown error";
	}
}

bool http_headers_end(const char *buf, size_t *header_len)
{
	const char *he = strstr(buf, "\r\n\r\n");
	if (!he) return false;
	*header_len = (size_t)(he + 4 - buf);
	return true;
}

static bool is_blank(char c) { return c == ' ' || c == '\t'; }

// Finds header `name` (which must end in ':') at the start of a line within
// the first header_len bytes. Returns a pointer just past the colon, or NULL.
static const char *find_header(const char *buf, size_t header_len, const char *name)
{
	size_t nl = strlen(name);
	const char *end = buf + header_len;
	for (const char *p = buf; p + 2 + nl <= end; p++) {
		if (p[0] != '\r' || p[1] != '\n') continue;
		if (!strncasecmp(p + 2, name, nl)) return p + 2 + nl;
	}
	return NULL;
}

long http_content_length(const char *buf, size_t header_len)
{
	const char *p = find_header(buf, header_len, "Content-Length:");
	if (!p) return HTTP_LEN_NONE;
	const char *end = buf + header_len;
	while (p < end && is_blank(*p)) p++;
	if (p >= end || *p < '0' || *p > '9') return HTTP_LEN_BAD;
	long v = 0;
	for (; p < end && *p >= '0' && *p <= '9'; p++) {
		// Far above any size cap used here, and far below overflow.
		if (v > (LONG_MAX / 2 - 9) / 10) return HTTP_LEN_BAD;
		v = v * 10 + (*p - '0');
	}
	while (p < end && is_blank(*p)) p++;
	if (p >= end || *p != '\r') return HTTP_LEN_BAD;
	return v;
}

int http_eof_result(size_t len, size_t header_len, long content_len)
{
	// Closed before the header block was complete (or before anything was
	// sent): the reply was lost, not malformed.
	if (header_len == 0) return HTTP_ERR_IO;
	if (content_len >= 0 && header_len > 0 && len >= header_len && len - header_len < (size_t)content_len)
		return HTTP_ERR_IO;
	return HTTP_OK;
}

bool http_is_chunked(const char *headers)
{
	static const char name[] = "Transfer-Encoding:";
	for (const char *h = strstr(headers, "\r\n"); h; h = strstr(h + 2, "\r\n")) {
		const char *v = h + 2;
		if (strncasecmp(v, name, sizeof name - 1)) continue;
		v += sizeof name - 1;
		const char *eol = strstr(v, "\r\n");
		const char *end = eol ? eol : v + strlen(v);
		// A comma-separated list of codings: "chunked" must be one of them
		// whole, not part of a longer word.
		while (v < end) {
			while (v < end && (is_blank(*v) || *v == ',')) v++;
			const char *t = v;
			while (v < end && !is_blank(*v) && *v != ',') v++;
			size_t tl = (size_t)(v - t);
			while (v < end && is_blank(*v)) v++;
			bool whole = v == end || *v == ',';
			if (tl == 7 && whole && !strncasecmp(t, "chunked", 7)) return true;
		}
	}
	return false;
}

static int hex_val(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

long http_dechunk(char *body, size_t len, bool *complete)
{
	char *r = body, *w = body, *end = body + len;
	bool done = false;
	while (r < end) {
		char *eol = strstr(r, "\r\n");
		if (!eol) return -1;
		// Plain hex digits only (no sign, blanks or "0x"); saturate rather
		// than overflow. A size line with no digits is malformed.
		if (hex_val(*r) < 0) return -1;
		size_t n = 0;
		for (const char *d = r; hex_val(*d) >= 0; d++)
			n = n > (SIZE_MAX >> 4) ? SIZE_MAX : (n << 4) | (size_t)hex_val(*d);
		r = eol + 2;
		if (n == 0) { done = true; break; } // trailers, if any, are ignored
		// Compare lengths, not pointers: a huge (hostile) chunk size would wrap
		// r + n past the 32-bit address space and slip under the check.
		if (n > (size_t)(end - r)) { // cut short: keep what is there
			memmove(w, r, (size_t)(end - r));
			w += end - r;
			break;
		}
		memmove(w, r, n);
		w += n; r += n;
		if (end - r >= 2 && r[0] == '\r') r += 2;
	}
	*w = 0;
	if (complete) *complete = done;
	return (long)(w - body);
}

int http_finish_response(char *buf, size_t len, int *status, size_t *body_len)
{
	*status = 0;
	*body_len = 0;
	// "HTTP/1.x SSS": anything shorter or differently shaped is not a reply.
	if (len < 12 || strncmp(buf, "HTTP/1.", 7) != 0 || buf[8] != ' ') return HTTP_ERR_PROTO;
	for (int i = 9; i < 12; i++)
		if (buf[i] < '0' || buf[i] > '9') return HTTP_ERR_PROTO;
	char *hend = strstr(buf, "\r\n\r\n");
	if (!hend) return HTTP_ERR_PROTO;
	*status = (buf[9] - '0') * 100 + (buf[10] - '0') * 10 + (buf[11] - '0');

	*hend = 0;
	bool chunked = http_is_chunked(buf);

	char *bstart = hend + 4;
	size_t blen = len - (size_t)(bstart - buf);
	memmove(buf, bstart, blen);
	buf[blen] = 0;
	if (chunked) {
		bool complete = false;
		long d = http_dechunk(buf, blen, &complete);
		if (d < 0) return HTTP_ERR_PROTO;
		blen = (size_t)d;
		// No terminating 0-size chunk (or a chunk cut short): the connection
		// dropped mid-reply. Report it as such so it can be retried.
		if (!complete) { buf[0] = 0; return HTTP_ERR_IO; }
	}
	*body_len = blen;
	return (*status >= 200 && *status < 300) ? HTTP_OK : HTTP_ERR_STATUS;
}

bool http_line_safe(const char *s)
{
	for (; *s; s++)
		if ((unsigned char)*s < 0x20 || *s == 0x7F) return false;
	return true;
}

// The only scheme http_parse_url() accepts.
static const char http_scheme[] = "http://";
#define HTTP_SCHEME_LEN (sizeof http_scheme - 1)

bool http_parse_url(const char *url, char *host, size_t host_cap, int *port,
                    char *path, size_t path_cap)
{
	if (host_cap) host[0] = 0;
	if (path_cap) path[0] = 0;
	*port = 0;
	if (strncmp(url, http_scheme, HTTP_SCHEME_LEN) != 0) return false;
	if (!http_line_safe(url)) return false;
	const char *h = url + HTTP_SCHEME_LEN;
	const char *slash = strchr(h, '/');
	const char *colon = strchr(h, ':');
	if (colon && slash && colon > slash) colon = NULL;
	const char *hend = colon ? colon : (slash ? slash : h + strlen(h));
	if (hend == h || (size_t)(hend - h) >= host_cap) return false; // empty, or would be cut short
	str_copy_n(host, h, (size_t)(hend - h), host_cap);
	*port = 80;
	if (colon) {
		const char *p = colon + 1, *pend = slash ? slash : p + strlen(p);
		if (p == pend || pend - p > 5) return false;
		int v = 0;
		for (; p < pend; p++) {
			if (*p < '0' || *p > '9') return false;
			v = v * 10 + (*p - '0');
		}
		if (v < 1 || v > 65535) return false;
		*port = v;
	}
	const char *src = slash ? slash : "/";
	if (strlen(src) >= path_cap) { if (host_cap) host[0] = 0; *port = 0; return false; } // would be cut short
	str_copy(path, src, path_cap);
	return true;
}

void http_log_path(const char *path, char *out, size_t cap)
{
	const char *q = strchr(path, '?');
	if (!q) { str_copy(out, path, cap); return; }
	str_copy_n(out, path, (size_t)(q - path), cap > 4 ? cap - 4 : cap);
	if (cap > strlen(out) + 4) strcat(out, "?...");
}

bool soap_is_idempotent(const char *action)
{
	// Repeating these after a lost reply would act twice (or, for the group
	// changes, fail because the first attempt already worked).
	static const char *unsafe[] = { "Next", "Previous", "AddURIToQueue", "RemoveTrackFromQueue",
	                                "DelegateGroupCoordinationTo", "BecomeCoordinatorOfStandaloneGroup" };
	for (size_t i = 0; i < sizeof unsafe / sizeof *unsafe; i++)
		if (!strcmp(action, unsafe[i])) return false;
	return true;
}

bool soap_should_retry(int rc, int upnp_error, const char *action)
{
	return ((rc == HTTP_ERR_TIMEOUT || rc == HTTP_ERR_IO) && soap_is_idempotent(action)) ||
	       (rc == HTTP_ERR_STATUS && upnp_error == 701);
}

int soap_fault_code(const char *body)
{
	char c[16];
	if (!body || !xml_get(body, "errorCode", c, sizeof c)) return 0;
	// UPnP codes are 3-4 digit positive numbers; ignore anything else.
	const char *p = c;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	int v = 0, n = 0;
	for (; *p >= '0' && *p <= '9'; p++, n++) {
		if (n >= 6) return 0;
		v = v * 10 + (*p - '0');
	}
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	return (*p || !n) ? 0 : v;
}
