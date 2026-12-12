#include "update.h"

#include <3ds.h>
#include <string.h>

#include "sonos_http.h" // net_aborting()

// HTTPS goes through the console's own HTTP service (httpc), which does the
// TLS and certificate checking. Certificate verification is left at its
// default (on); it is never disabled. The reply is read into a small fixed
// buffer: the release tag sits near the start of the JSON, so a truncated
// reply is fine and nothing larger is ever allocated.
#define LATEST_URL "https://api.github.com/repos/Basis4ajake/sonnis/releases/latest"
#define BODY_MAX 16384
#define SLICE_NS (250ULL * 1000000ULL)
#define TOTAL_MS 12000

static bool expired(u64 start) { return osGetTime() - start > TOTAL_MS; }

update_rc_t update_fetch_latest(char tag[UPDATE_TAG_MAX], u32 *detail)
{
	*detail = 0;
	tag[0] = 0;

	Result r = httpcInit(0);
	if (R_FAILED(r)) { *detail = (u32)r; return UPDATE_ERR_NET; }

	static char body[BODY_MAX + 1];
	size_t got = 0;
	update_rc_t rc = UPDATE_ERR_NET;
	httpcContext ctx;
	u64 start = osGetTime();

	r = httpcOpenContext(&ctx, HTTPC_METHOD_GET, LATEST_URL, 1);
	if (R_FAILED(r)) { *detail = (u32)r; goto out; }

	// GitHub's API rejects requests without a User-Agent.
	httpcAddRequestHeaderField(&ctx, "User-Agent", "Sonnis-3DS-update-check");
	httpcAddRequestHeaderField(&ctx, "Accept", "application/vnd.github+json");

	r = httpcBeginRequest(&ctx);
	if (R_FAILED(r)) { *detail = (u32)r; goto close; }

	// Wait for the status line in short slices so an app exit or a dead
	// connection can never wedge the worker.
	u32 status = 0;
	for (;;) {
		if (net_aborting()) { rc = UPDATE_ERR_ABORT; goto close; }
		r = httpcGetResponseStatusCodeTimeout(&ctx, &status, SLICE_NS);
		if (R_SUCCEEDED(r)) break;
		if ((u32)r != HTTPC_RESULTCODE_TIMEDOUT || expired(start)) { *detail = (u32)r; goto close; }
	}
	if (status != 200) { *detail = status; rc = UPDATE_ERR_STATUS; goto close; }

	// Read until the buffer is full or the body ends. A full buffer is not an
	// error: the tag is near the start.
	u32 base = 0;
	httpcGetDownloadSizeState(&ctx, &base, NULL);
	while (got < BODY_MAX) {
		if (net_aborting()) { rc = UPDATE_ERR_ABORT; goto close; }
		r = httpcReceiveDataTimeout(&ctx, (u8 *)body + got, (u32)(BODY_MAX - got), SLICE_NS);
		u32 pos = 0;
		if (R_FAILED(httpcGetDownloadSizeState(&ctx, &pos, NULL))) break;
		if (pos >= base && pos - base <= BODY_MAX) got = pos - base;
		if (R_SUCCEEDED(r)) break; // body complete
		if ((u32)r != HTTPC_RESULTCODE_DOWNLOADPENDING && (u32)r != HTTPC_RESULTCODE_TIMEDOUT) {
			if (!got) { *detail = (u32)r; goto close; }
			break; // use what we have
		}
		if (expired(start)) break;
	}
	body[got] = 0;

	rc = update_extract_tag(body, got, tag, UPDATE_TAG_MAX) ? UPDATE_OK : UPDATE_ERR_PARSE;
close:
	httpcCloseContext(&ctx);
out:
	httpcExit();
	return rc;
}
