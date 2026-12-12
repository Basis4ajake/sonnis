// Host-side test for source/update_ver.c (no 3DS toolchain needed). Run:
//   gcc -Wall -Wextra -fsanitize=address,undefined -Isource tools/test_update_ver.c source/update_ver.c -o test_update_ver && ./test_update_ver
#include <stdio.h>
#include <string.h>
#include "update_ver.h"
static int fails;
#define CHK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void) {
	CHK(update_is_newer("1.0.1", "v1.0.2"));
	CHK(update_is_newer("1.0.1", "v1.1.0"));
	CHK(update_is_newer("1.0.1", "v2.0.0"));
	CHK(update_is_newer("1.0.9", "v1.0.10"));       // numeric, not lexical
	CHK(!update_is_newer("1.0.1", "v1.0.1"));
	CHK(!update_is_newer("1.0.1", "v1.0.0"));
	CHK(!update_is_newer("1.2.0", "v1.1.9"));
	CHK(!update_is_newer("1.0.1-dev", "v1.0.1"));   // dev of same version: not newer
	CHK(update_is_newer("1.0.1-dev", "v1.0.2"));
	CHK(!update_is_newer("1.0.1", "v1.0.2-beta"));  // tags with suffix rejected
	CHK(!update_is_newer("1.0.1", "v1.0"));
	CHK(!update_is_newer("1.0.1", "v1.0.2.3"));
	CHK(!update_is_newer("1.0.1", "v99999.0.0"));   // >4 digits
	CHK(!update_is_newer("1.0.1", ""));
	CHK(!update_is_newer("1.0.1", NULL));
	CHK(!update_is_newer("garbage", "v1.0.2"));
	CHK(!update_is_newer(NULL, "v1.0.2"));
	char t[UPDATE_TAG_MAX];
	const char *ok = "{\"url\":\"x\",\"author\":{\"login\":\"a\"},\"tag_name\":\"v1.2.3\",\"name\":\"n\"}";
	CHK(update_extract_tag(ok, strlen(ok), t, sizeof t) && !strcmp(t, "v1.2.3"));
	const char *sp = "{ \"tag_name\" :\n \"v10.20.30\" }";
	CHK(update_extract_tag(sp, strlen(sp), t, sizeof t) && !strcmp(t, "v10.20.30"));
	const char *trunc = "{\"tag_name\":\"v1.2";                       // cut off mid-value
	CHK(!update_extract_tag(trunc, strlen(trunc), t, sizeof t));
	const char *none = "{\"id\":1}";
	CHK(!update_extract_tag(none, strlen(none), t, sizeof t));
	const char *evil = "{\"tag_name\":\"v1.2.3; rm -rf /\"}";
	CHK(!update_extract_tag(evil, strlen(evil), t, sizeof t));
	const char *longv = "{\"tag_name\":\"vAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"}";
	CHK(!update_extract_tag(longv, strlen(longv), t, sizeof t));
	const char *nov = "{\"tag_name\":\"1.2.3\"}";                       // must start with v
	CHK(!update_extract_tag(nov, strlen(nov), t, sizeof t));
	const char *num = "{\"tag_name\": 5}";
	CHK(!update_extract_tag(num, strlen(num), t, sizeof t));
	CHK(!update_extract_tag(ok, strlen(ok), t, 4));                   // small out buffer
	CHK(!update_extract_tag(ok, 20, t, sizeof t));                    // len cuts before the key
	CHK(!update_extract_tag(NULL, 0, t, sizeof t));
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
