// http_parse: the pure half of the HTTP/SOAP client. Nothing in here touches
// a socket or the 3DS: it only inspects bytes that a speaker (or anything
// pretending to be one) sent, so all of it is untrusted-input handling and
// all of it is unit-tested and fuzzed on a PC (see tests/).
#pragma once
#include <stdbool.h>
#include <stddef.h>

enum {
	HTTP_OK = 0,
	HTTP_ERR_SOCKET = -1,
	HTTP_ERR_CONNECT = -2,
	HTTP_ERR_TIMEOUT = -3,
	HTTP_ERR_IO = -4,
	HTTP_ERR_PROTO = -5,
	HTTP_ERR_NOMEM = -6,
	HTTP_ERR_TOOBIG = -7,
	HTTP_ERR_STATUS = -8, // non-2xx response; see resp->status
	HTTP_ERR_ABORTED = -9, // app is shutting down
};

// Human-readable text for an HTTP_ERR_* code.
const char *http_strerror(int err);

// True once buf (NUL-terminated) holds a complete header block. *header_len
// is then the number of bytes up to and including the blank line.
bool http_headers_end(const char *buf, size_t *header_len);

#define HTTP_LEN_NONE (-1L) // no Content-Length header: read until close
#define HTTP_LEN_BAD (-2L)  // present but not a plain decimal number, or absurdly large

// Reads Content-Length from a header block of header_len bytes. Only digits
// (with optional blanks around them) are accepted: no sign, no hex, no junk.
long http_content_length(const char *buf, size_t header_len);

// What a closed connection means once `len` bytes have arrived: HTTP_OK when
// the response is whole, HTTP_ERR_IO when the speaker promised more body
// than it sent, or closed before the headers were complete (so a cut-off
// reply is never mistaken for a complete one, and can be retried).
int http_eof_result(size_t len, size_t header_len, long content_len);

// True if the NUL-terminated header block declares a chunked body: "chunked"
// is one of the comma-separated codings on a Transfer-Encoding line, as a
// whole word, ignoring case.
bool http_is_chunked(const char *headers);

// Decodes a chunked body in place. Returns the decoded length or -1 (a size
// line that never ends or has no hex digits). body[len] must be a NUL; the
// result is NUL-terminated too. If complete is not NULL it is set to true
// only when the terminating 0-size chunk was seen; a body that stops early
// (missing final chunk, or a chunk cut short) decodes what is there and sets
// it to false.
long http_dechunk(char *body, size_t len, bool *complete);

// Turns a complete raw response (buf[len] == 0) into its body, in place:
// checks the status line, strips the headers and decodes chunking.
// Returns HTTP_OK (2xx), HTTP_ERR_STATUS (any other status; the body is still
// delivered so a UPnP fault can be read), HTTP_ERR_IO (a chunked body that
// stops before its final 0-size chunk, i.e. the connection dropped; *body_len
// is 0) or HTTP_ERR_PROTO.
int http_finish_response(char *buf, size_t len, int *status, size_t *body_len);

// Splits "http://host:port/path" into its parts. https is rejected because the
// 2DS has no practical TLS stack here. The port must be 1-65535 and neither
// host nor path may contain control characters. A host or path that does not
// fit its buffer is rejected rather than cut short.
bool http_parse_url(const char *url, char *host, size_t host_cap, int *port,
                    char *path, size_t path_cap);

// False if s contains a control character (CR, LF, NUL-adjacent bytes, DEL).
// A request line or header built from such a string could smuggle extra lines.
bool http_line_safe(const char *s);

// Copies a request path for logging without its query string ("?..." marks
// the cut), so track and account identifiers never reach the log file.
void http_log_path(const char *path, char *out, size_t cap);

// ---- SOAP / UPnP ------------------------------------------------------------

// False for actions that must not be repeated when the reply was lost: they
// step a state instead of setting one, or fail if the first try worked.
bool soap_is_idempotent(const char *action);

// Retry policy for one failed SOAP call: a lost reply (timeout / dropped
// connection) on a repeatable action, or UPnP 701 "transition not available"
// on any action (the speaker is briefly busy and nothing was done).
bool soap_should_retry(int rc, int upnp_error, const char *action);

// UPnP error code from a SOAP fault body, or 0 if there is none.
int soap_fault_code(const char *body);
