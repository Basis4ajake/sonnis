// xml_util: find / get / attr / unescape / escape / bounded copies.
#include "test.h"
#include "xml_util.h"

static void find_basic(void)
{
	const char *doc = "<a><Track>7</Track><b x=\"1\"/><Track>8</Track></a>";
	const char *open, *c, *after; size_t n;
	CHECK(xml_find(doc, "Track", &open, &c, &n, &after));
	CHECK_INT(n, 1); CHECK(c[0] == '7'); CHECK(open == doc + 3);
	CHECK(xml_find(after, "Track", NULL, &c, &n, NULL)); CHECK(c[0] == '8');
	CHECK(xml_find(doc, "b", &open, &c, &n, &after)); CHECK_INT(n, 0); // self-closing
	CHECK(!xml_find(doc, "Trac", NULL, NULL, NULL, NULL));  // prefix of a name is not the name
	CHECK(!xml_find(doc, "missing", NULL, NULL, NULL, NULL));
	CHECK(!xml_find(NULL, "a", NULL, NULL, NULL, NULL));
	CHECK(!xml_find(doc, NULL, NULL, NULL, NULL, NULL));
	CHECK(!xml_find(doc, "", NULL, NULL, NULL, NULL));
}

static void find_malformed(void)
{
	const char *open, *c, *after; size_t n;
	CHECK(!xml_find("<Track>7", "Track", &open, &c, &n, &after));      // never closed
	CHECK(!xml_find("<Track", "Track", &open, &c, &n, &after));        // no '>'
	CHECK(!xml_find("<Track>7</Trac", "Track", &open, &c, &n, &after)); // cut inside the close tag
	CHECK(!xml_find("<", "Track", NULL, NULL, NULL, NULL));
	CHECK(!xml_find("", "Track", NULL, NULL, NULL, NULL));
	CHECK(!xml_find("<<<<>>>>", "Track", NULL, NULL, NULL, NULL));
	CHECK(xml_find("<Track\n a='1'\t>x</Track>", "Track", NULL, &c, &n, NULL)); CHECK_INT(n, 1);
	// A tag name too long for the internal close-tag buffer is refused, not truncated.
	char longtag[200]; memset(longtag, 'q', sizeof longtag - 1); longtag[sizeof longtag - 1] = 0;
	char doc[512]; snprintf(doc, sizeof doc, "<%s>v</%s>", longtag, longtag);
	CHECK(!xml_find(doc, longtag, NULL, NULL, NULL, NULL));
	char tag64[65]; memset(tag64, 'q', 64); tag64[64] = 0;
	snprintf(doc, sizeof doc, "<%s>v</%s>", tag64, tag64);
	CHECK(xml_find(doc, tag64, NULL, &c, &n, NULL)); CHECK_INT(n, 1);
}

static void get_basic(void)
{
	char out[16];
	CHECK(xml_get("<a>Rock &amp; Roll</a>", "a", out, sizeof out)); CHECK_STR(out, "Rock & Roll");
	strcpy(out, "stale");
	CHECK(!xml_get("<a>x</a>", "b", out, sizeof out)); CHECK_STR(out, ""); // missing clears the output
	CHECK(xml_get("<a></a>", "a", out, sizeof out)); CHECK_STR(out, "");
	CHECK(xml_get("<a/>", "a", out, sizeof out)); CHECK_STR(out, "");
	// Truncation: never overflows, always terminated.
	char small[4];
	CHECK(xml_get("<a>abcdefgh</a>", "a", small, sizeof small)); CHECK_STR(small, "abc");
	char one[1] = { 'x' };
	CHECK(xml_get("<a>abc</a>", "a", one, 1)); CHECK(one[0] == 0);
	char guard[2] = { 'x', 'y' };
	CHECK(!xml_get("<a>abc</a>", "a", guard, 0)); CHECK(guard[0] == 'x'); // cap 0 writes nothing
	// Entity straddling the cut: unescaped first, so no half entity is left.
	char five[5];
	CHECK(xml_get("<a>abc&amp;def</a>", "a", five, sizeof five)); CHECK_STR(five, "abc&");
}

static void get_utf8_truncation(void)
{
	// "é" is C3 A9. Cutting must not leave a lone lead byte.
	char out[4];
	CHECK(xml_get("<a>ab\xC3\xA9z</a>", "a", out, sizeof out)); CHECK_STR(out, "ab");
	char out5[5];
	CHECK(xml_get("<a>ab\xC3\xA9z</a>", "a", out5, sizeof out5)); CHECK_STR(out5, "ab\xC3\xA9");
	// 4-byte character (U+1F600) cut at every possible capacity.
	const char *src = "<a>x\xF0\x9F\x98\x80y</a>";
	for (size_t cap = 1; cap <= 8; cap++) {
		char *o = malloc(cap);
		CHECK(xml_get(src, "a", o, cap));
		size_t l = strlen(o);
		CHECK(l < cap);
		CHECK(l == 0 || l == 1 || l == 5 || l == 6); // never inside the 4-byte sequence
		free(o);
	}
	// Input made only of continuation bytes: still bounded and terminated.
	char o3[3];
	CHECK(xml_get("<a>\x80\x80\x80\x80\x80</a>", "a", o3, sizeof o3)); CHECK(strlen(o3) < sizeof o3);
}

static void attr_basic(void)
{
	char out[32];
	const char *tag = "<ZoneGroupMember UUID=\"RINCON_1\" ZoneName='Living &amp; Dining' Invisible=\"1\"/>";
	CHECK(xml_attr(tag, "UUID", out, sizeof out)); CHECK_STR(out, "RINCON_1");
	CHECK(xml_attr(tag, "ZoneName", out, sizeof out)); CHECK_STR(out, "Living & Dining");
	CHECK(xml_attr(tag, "Invisible", out, sizeof out)); CHECK_STR(out, "1");
	strcpy(out, "stale");
	CHECK(!xml_attr(tag, "Missing", out, sizeof out)); CHECK_STR(out, "");
	// "ID" must not match the tail of "UUID".
	CHECK(!xml_attr("<m UUID=\"x\">", "ID", out, sizeof out));
	CHECK(xml_attr("<m UUID=\"x\" ID=\"y\">", "ID", out, sizeof out)); CHECK_STR(out, "y");
	// Attributes of a LATER tag are not this tag's.
	CHECK(!xml_attr("<m a=\"1\"><n b=\"2\">", "b", out, sizeof out));
	char small[4];
	CHECK(xml_attr("<m a=\"abcdefgh\">", "a", small, sizeof small)); CHECK_STR(small, "abc");
	char guard[1] = { 'x' };
	CHECK(!xml_attr(tag, "UUID", guard, 0)); CHECK(guard[0] == 'x');
}

static void attr_malformed(void)
{
	char out[32];
	CHECK(!xml_attr("<m a=\"1\"", "a", out, sizeof out));          // no '>'
	CHECK(!xml_attr("<m a=\"unterminated>", "a", out, sizeof out)); // no closing quote
	CHECK(!xml_attr("<m a=1>", "a", out, sizeof out));              // unquoted
	CHECK(!xml_attr("<m a>", "a", out, sizeof out));
	CHECK(!xml_attr("<m>", "", out, sizeof out));
	CHECK(!xml_attr(NULL, "a", out, sizeof out));
	CHECK(!xml_attr("<m>", NULL, out, sizeof out));
	// Regression: a name matching at offset 0 used to read the byte BEFORE
	// the buffer. The heap copy puts that byte outside the allocation.
	char *exact = t_dup("a=\"1\">", 6);
	CHECK(!xml_attr(exact, "a", out, sizeof out));
	free(exact);
	exact = t_dup("UUID=\"x\" UUID=\"y\">", 18);
	CHECK(xml_attr(exact, "UUID", out, sizeof out)); CHECK_STR(out, "y"); // the second one has a blank before it
	free(exact);
}

static void unescape_cases(void)
{
	struct { const char *in, *want; } T[] = {
		{ "plain", "plain" },
		{ "&lt;&gt;&amp;&quot;&apos;", "<>&\"'" },
		{ "&#65;&#x42;&#X43;", "ABC" },
		{ "&#233;", "\xC3\xA9" },
		{ "&#x20AC;", "\xE2\x82\xAC" },
		{ "&#x1F600;", "\xF0\x9F\x98\x80" },
		{ "&amp;amp;", "&amp;" },               // one level only
		{ "&", "&" }, { "&&&", "&&&" }, { "&amp", "&amp" }, { "&lt", "&lt" },
		{ "&unknown;", "&unknown;" },
		{ "&#;", "&#;" }, { "&#x;", "&#x;" }, { "&#0;", "&#0;" },
		{ "&#1114112;", "&#1114112;" },          // above U+10FFFF
		{ "&#99999999999999999999;", "&#99999999999999999999;" },
		{ "&#-65;", "&#-65;" }, { "&# 65;", "&# 65;" }, { "&#+65;", "&#+65;" },
		{ "&#x-41;", "&#x-41;" }, { "&#65", "&#65" }, { "&#x41", "&#x41" },
		{ "&#x0x41;", "&#x0x41;" }, { "&#x 41;", "&#x 41;" }, { "&#6A;", "&#6A;" },
		{ "&#000065;", "A" }, { "&#x10FFFF;", "\xF4\x8F\xBF\xBF" },
		{ "&#xD800;", "\xEF\xBF\xBD" },          // surrogates become U+FFFD, never raw
		{ "&#xDFFF;", "\xEF\xBF\xBD" }, { "&#55296;", "\xEF\xBF\xBD" },
		{ "", "" },
	};
	for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
		char *b = t_dup(T[i].in, strlen(T[i].in));
		size_t n = xml_unescape(b);
		CHECK_STR(b, T[i].want);
		CHECK_INT(n, strlen(T[i].want));
		CHECK(n <= strlen(T[i].in)); // in-place decoding relies on never growing
		free(b);
	}
}

static void escape_cases(void)
{
	char out[64];
	CHECK_INT(xml_escape("a<b>&\"'", out, sizeof out), 27); CHECK_STR(out, "a&lt;b&gt;&amp;&quot;&apos;");
	CHECK_INT(xml_escape("", out, sizeof out), 0); CHECK_STR(out, "");
	// Exact fit and one-short.
	char six[6];
	CHECK_INT(xml_escape("a&", six, sizeof six), (size_t)-1); CHECK_STR(six, "");
	char seven[7];
	CHECK_INT(xml_escape("a&", seven, sizeof seven), 6); CHECK_STR(seven, "a&amp;");
	char guard[1] = { 'x' };
	CHECK_INT(xml_escape("a", guard, 0), (size_t)-1); CHECK(guard[0] == 'x');
	CHECK_INT(xml_escape("", guard, 0), 0);
	// Round trip, including bytes that are not valid UTF-8.
	const char *raw = "x-rincon:\xFF\xFE <&> \"q\" 'a' \xC3\xA9";
	char esc[128];
	CHECK(xml_escape(raw, esc, sizeof esc) != (size_t)-1);
	xml_unescape(esc);
	CHECK_STR(esc, raw);
}

static void str_copy_cases(void)
{
	char d[4];
	str_copy(d, "abcdef", sizeof d); CHECK_STR(d, "abc");
	str_copy(d, "ab", sizeof d); CHECK_STR(d, "ab");
	str_copy(d, NULL, sizeof d); CHECK_STR(d, "");
	char g[1] = { 'x' };
	str_copy(g, "abc", 0); CHECK(g[0] == 'x');
	str_copy_n(d, "abcdef", 2, sizeof d); CHECK_STR(d, "ab");
	str_copy_n(d, "abcdef", 3, sizeof d); CHECK_STR(d, "abc");
	str_copy_n(d, "abcdef", 4, sizeof d); CHECK_STR(d, "abc");
}

// Every prefix of a realistic document, and random byte damage: none of the
// functions may read or write out of bounds (ASan/UBSan decide).
static void fuzz(void)
{
	static const char DOC[] =
	    "<s:Envelope><s:Body><u:GetPositionInfoResponse><Track>3</Track>"
	    "<TrackDuration>0:03:45</TrackDuration><TrackMetaData>&lt;DIDL-Lite&gt;&lt;item id=&quot;-1&quot;&gt;"
	    "&lt;dc:title&gt;Caf&#233; &amp;amp; Bar &#x1F600;&lt;/dc:title&gt;&lt;/item&gt;&lt;/DIDL-Lite&gt;"
	    "</TrackMetaData><ZoneGroup Coordinator=\"RINCON_A\" ID='g:1'><ZoneGroupMember UUID=\"RINCON_A\" "
	    "Location=\"http://192.0.2.10:1400/xml\"/></ZoneGroup></u:GetPositionInfoResponse></s:Body></s:Envelope>";
	static const char *TAGS[] = { "Track", "TrackMetaData", "ZoneGroup", "ZoneGroupMember", "dc:title", "item", "x" };
	static const char *ATTRS[] = { "UUID", "ID", "Location", "Coordinator", "id", "x" };
	size_t len = sizeof DOC - 1;
	for (size_t cut = 0; cut <= len; cut++) {
		char *b = t_dup(DOC, cut);
		for (size_t t = 0; t < sizeof TAGS / sizeof *TAGS; t++) {
			const char *open, *c, *after; size_t n; char out[24];
			if (xml_find(b, TAGS[t], &open, &c, &n, &after)) {
				CHECK(open >= b && c >= open && c + n <= b + cut && after <= b + cut);
				for (size_t a = 0; a < sizeof ATTRS / sizeof *ATTRS; a++) xml_attr(open, ATTRS[a], out, sizeof out);
			}
			xml_get(b, TAGS[t], out, sizeof out);
			CHECK(strlen(out) < sizeof out);
		}
		size_t n = xml_unescape(b);
		CHECK(n <= cut && b[n] == 0);
		free(b);
	}
	for (int iter = 0; iter < t_iters(20000); iter++) {
		char *b = t_dup(DOC, len);
		int flips = 1 + (int)(t_rand() % 8);
		static const char NASTY[] = "<>&;#x\"'/= \0\xFF\x80\xC3";
		for (int f = 0; f < flips; f++) b[t_rand() % len] = NASTY[t_rand() % (sizeof NASTY - 1)];
		size_t blen = strlen(b); // a planted NUL shortens the string; that is fine
		for (size_t t = 0; t < sizeof TAGS / sizeof *TAGS; t++) {
			const char *open, *c, *after; size_t n; char out[24];
			if (xml_find(b, TAGS[t], &open, &c, &n, &after)) {
				CHECK(c + n <= b + blen && after <= b + blen);
				for (size_t a = 0; a < sizeof ATTRS / sizeof *ATTRS; a++) xml_attr(open, ATTRS[a], out, sizeof out);
			}
			xml_get(b, TAGS[t], out, 1 + t_rand() % sizeof out);
		}
		char esc[2048];
		size_t e = xml_escape(b, esc, 1 + t_rand() % sizeof esc);
		CHECK(e == (size_t)-1 || esc[e] == 0);
		size_t n = xml_unescape(b);
		CHECK(n <= blen && b[n] == 0);
		free(b);
	}
	// Pure noise.
	for (int iter = 0; iter < t_iters(20000); iter++) {
		size_t n = t_rand() % 96;
		char *b = malloc(n + 1);
		for (size_t i = 0; i < n; i++) b[i] = (char)("<>&;#xX0123456789abcdef /=\"'\xC3\xA9\xF0"[t_rand() % 31]);
		b[n] = 0;
		char out[16];
		xml_get(b, "a", out, sizeof out);
		xml_attr(b, "a", out, sizeof out);
		size_t u = xml_unescape(b);
		CHECK(u <= n);
		free(b);
	}
}

int main(void)
{
	RUN(find_basic); RUN(find_malformed); RUN(get_basic); RUN(get_utf8_truncation);
	RUN(attr_basic); RUN(attr_malformed); RUN(unescape_cases); RUN(escape_cases);
	RUN(str_copy_cases); RUN(fuzz);
	TEST_SUMMARY("xml");
}
