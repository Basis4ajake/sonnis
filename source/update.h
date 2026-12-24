// update: asks GitHub which release is the latest. It only reads a version
// tag; it never downloads or installs anything. Blocking, so it is only
// called from the controller (worker) thread, and only when the user asks.
#pragma once
#include <3ds/types.h>
#include "update_ver.h"

typedef enum {
	UPDATE_OK = 0,
	UPDATE_ERR_NET,    // could not connect / TLS failed / timed out (see *detail)
	UPDATE_ERR_STATUS, // GitHub answered with a non-200 status (see *detail)
	UPDATE_ERR_PARSE,  // answer did not contain a valid release tag
	UPDATE_ERR_ABORT,  // the app is shutting down
} update_rc_t;

// On UPDATE_OK, tag holds the latest release tag (e.g. "v1.2.3").
// *detail is a libctru Result, a curl error code or an HTTP status, for the
// network log.
update_rc_t update_fetch_latest(char tag[UPDATE_TAG_MAX], u32 *detail);
