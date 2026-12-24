#include "update.h"

#include <3ds.h>
#include <curl/curl.h>
#include <string.h>

#include "netlog.h"
#include "sonos_http.h" // net_aborting()
#ifndef UPDATE_ROOTS_H
#define UPDATE_ROOTS_H "update_roots.h"
#endif
#include UPDATE_ROOTS_H

// GitHub needs TLS 1.2; the console's own HTTPS services stop at TLS 1.1. So
// this uses libcurl with mbedTLS from the devkitPro toolchain. The server's
// certificate and host name are always checked, against the short list in
// update_roots.h. The reply goes into a small fixed buffer: the release tag
// sits near the start of the JSON, so a truncated reply is fine.
#ifndef UPDATE_URL
#define UPDATE_URL "https://api.github.com/repos/Basis4ajake/sonnis/releases/latest"
#endif
#define BODY_MAX 16384
// Generous: the handshake alone can take seconds on a 268 MHz CPU.
#define CONNECT_S 20L
#define TOTAL_S 30L

typedef struct {
	char data[BODY_MAX];
	size_t len;
} body_t;

static size_t on_data(char *p, size_t size, size_t n, void *arg)
{
	body_t *b = arg;
	size_t want = size * n, room = BODY_MAX - b->len; // curl: size is always 1
	size_t take = want < room ? want : room;
	memcpy(b->data + b->len, p, take);
	b->len += take;
	return take; // less than `want` stops the transfer: the buffer is full
}

static int on_progress(void *arg, curl_off_t dt, curl_off_t dn, curl_off_t ut, curl_off_t un)
{
	(void)arg; (void)dt; (void)dn; (void)ut; (void)un;
	return net_aborting(); // non-zero: the app is closing, give up
}

// mbedTLS seeds itself from sslcGenerateRandomData() but ignores its result,
// so make sure the generator works before relying on it for a connection.
static Result check_random(void)
{
	u8 rnd[32] = { 0 }, any = 0;
	Result r = sslcGenerateRandomData(rnd, sizeof rnd);
	for (size_t i = 0; i < sizeof rnd; i++) any |= rnd[i];
	return R_FAILED(r) ? r : any ? 0 : -1;
}

static update_rc_t fetch(CURL *c, char tag[UPDATE_TAG_MAX], u32 *detail)
{
	static body_t body; // only the worker thread gets here
	char err[CURL_ERROR_SIZE] = "";
	struct curl_blob roots = { (void *)UPDATE_ROOTS, sizeof UPDATE_ROOTS, CURL_BLOB_NOCOPY };
	body.len = 0;

	// GitHub's API rejects requests without a User-Agent (sent below).
	if (curl_easy_setopt(c, CURLOPT_URL, UPDATE_URL) ||
	    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https") ||
	    curl_easy_setopt(c, CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2) ||
	    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L) ||
	    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L) ||
	    curl_easy_setopt(c, CURLOPT_CAINFO, NULL) ||
	    curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &roots) ||
	    curl_easy_setopt(c, CURLOPT_USERAGENT, "Sonnis-3DS-update-check") ||
	    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L) ||
	    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L) ||
	    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, CONNECT_S) ||
	    curl_easy_setopt(c, CURLOPT_TIMEOUT, TOTAL_S) ||
	    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L) ||
	    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress) ||
	    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data) ||
	    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body) ||
	    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err))
		return UPDATE_ERR_NET;

	CURLcode r = curl_easy_perform(c);
	if (net_aborting()) return UPDATE_ERR_ABORT;
	bool full = r == CURLE_WRITE_ERROR && body.len == BODY_MAX;
	if (r != CURLE_OK && !full) {
		*detail = (u32)r;
		netlog("update check: %.80s", err[0] ? err : curl_easy_strerror(r));
		return UPDATE_ERR_NET;
	}
	long status = 0;
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
	if (status != 200) { *detail = (u32)status; return UPDATE_ERR_STATUS; }
	return update_extract_tag(body.data, body.len, tag, UPDATE_TAG_MAX) ? UPDATE_OK : UPDATE_ERR_PARSE;
}

update_rc_t update_fetch_latest(char tag[UPDATE_TAG_MAX], u32 *detail)
{
	*detail = 0;
	tag[0] = 0;

	Result r = sslcInit(0);
	if (R_FAILED(r)) { *detail = (u32)r; return UPDATE_ERR_NET; }
	update_rc_t rc = UPDATE_ERR_NET;
	r = check_random();
	if (R_FAILED(r)) {
		*detail = (u32)r;
	} else if (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) {
		CURL *c = curl_easy_init();
		if (c) {
			rc = fetch(c, tag, detail);
			curl_easy_cleanup(c);
		}
		curl_global_cleanup();
	}
	sslcExit();
	return rc;
}
