// sonos_topology: GetZoneGroupState replies -> room list, groups and
// coordinators, including hostile and truncated replies.
#include "test.h"
#include "sonos_discovery.h"
#include "http_parse.h"
#include "xml_util.h"

// Builds a SOAP reply around a ZoneGroupState document, escaping it the way
// a speaker does.
static char *reply(const char *state)
{
	size_t cap = strlen(state) * 6 + 256;
	char *esc = malloc(cap);
	if (!esc || xml_escape(state, esc, cap) == (size_t)-1) abort();
	char *out = malloc(cap + 256);
	if (!out) abort();
	snprintf(out, cap + 256,
	         "<s:Envelope><s:Body><u:GetZoneGroupStateResponse><ZoneGroupState>%s</ZoneGroupState>"
	         "</u:GetZoneGroupStateResponse></s:Body></s:Envelope>", esc);
	free(esc);
	char *exact = t_dup(out, strlen(out)); // exact-size heap copy for ASan
	free(out);
	return exact;
}

static const char HOUSE[] =
    "<ZoneGroupState><ZoneGroups>"
    "<ZoneGroup Coordinator=\"RINCON_A\" ID=\"RINCON_A:1\">"
    "<ZoneGroupMember UUID=\"RINCON_A\" Location=\"http://192.0.2.10:1400/xml/device_description.xml\" ZoneName=\"Living Room\"/>"
    "<ZoneGroupMember UUID=\"RINCON_S\" Location=\"http://192.0.2.11:1400/xml/device_description.xml\" ZoneName=\"Living Room\" Invisible=\"1\"/>"
    "<ZoneGroupMember UUID=\"RINCON_B\" Location=\"http://192.0.2.12:1400/xml/device_description.xml\" ZoneName=\"Kitchen &amp; Bar\"/>"
    "</ZoneGroup>"
    "<ZoneGroup Coordinator=\"RINCON_C\" ID=\"RINCON_C:7\">"
    "<ZoneGroupMember UUID=\"RINCON_C\" Location=\"http://192.0.2.13:1400/xml/device_description.xml\" ZoneName=\"Office\">"
    "<Satellite UUID=\"RINCON_X\" Location=\"http://192.0.2.14:1400/xml\" ZoneName=\"Office\" Invisible=\"1\"/>"
    "</ZoneGroupMember>"
    "</ZoneGroup>"
    "</ZoneGroups><VanishedDevices/></ZoneGroupState>";

static void parse_house(void)
{
	sonos_speaker_t sp[MAX_SPEAKERS];
	char *b = reply(HOUSE);
	int n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 4);
	CHECK_STR(sp[0].uuid, "RINCON_A"); CHECK_STR(sp[0].ip, "192.0.2.10"); CHECK_STR(sp[0].name, "Living Room");
	CHECK(sp[0].is_coordinator); CHECK(!sp[0].invisible); CHECK_INT(sp[0].group_size, 2);
	CHECK(sp[1].invisible); CHECK(!sp[1].is_coordinator); CHECK_STR(sp[1].coordinator_uuid, "RINCON_A");
	CHECK_STR(sp[2].name, "Kitchen & Bar"); // attribute values are unescaped
	CHECK_STR(sp[2].group_id, "RINCON_A:1");
	CHECK_INT(sonos_find_coordinator(sp, n, 2), 0);
	CHECK_STR(sp[3].uuid, "RINCON_C"); CHECK_INT(sp[3].group_size, 1); CHECK_STR(sp[3].group_id, "RINCON_C:7");
	CHECK_INT(sonos_find_coordinator(sp, n, 3), 3);
	for (int i = 0; i < n; i++) CHECK(sp[i].reachable);
	free(b);
}

// The kitchen leaves the living-room group and becomes its own coordinator;
// then the living room joins the office (coordinator moves to another room).
static void coordinator_changes(void)
{
	sonos_speaker_t sp[MAX_SPEAKERS];
	char *b = reply(
	    "<ZoneGroupState><ZoneGroups>"
	    "<ZoneGroup Coordinator=\"RINCON_A\" ID=\"RINCON_A:2\">"
	    "<ZoneGroupMember UUID=\"RINCON_A\" Location=\"http://192.0.2.10:1400/x\" ZoneName=\"Living Room\"/></ZoneGroup>"
	    "<ZoneGroup Coordinator=\"RINCON_B\" ID=\"RINCON_B:1\">"
	    "<ZoneGroupMember UUID=\"RINCON_B\" Location=\"http://192.0.2.12:1400/x\" ZoneName=\"Kitchen\"/></ZoneGroup>"
	    "</ZoneGroups></ZoneGroupState>");
	int n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 2);
	CHECK(sp[0].is_coordinator && sp[1].is_coordinator);
	CHECK_INT(sonos_find_coordinator(sp, n, 1), 1);
	CHECK_INT(sp[0].group_size, 1); CHECK_INT(sp[1].group_size, 1);
	free(b);

	b = reply(
	    "<ZoneGroupState><ZoneGroups>"
	    "<ZoneGroup Coordinator=\"RINCON_C\" ID=\"RINCON_C:9\">"
	    "<ZoneGroupMember UUID=\"RINCON_A\" Location=\"http://192.0.2.10:1400/x\" ZoneName=\"Living Room\"/>"
	    "<ZoneGroupMember UUID=\"RINCON_C\" Location=\"http://192.0.2.13:1400/x\" ZoneName=\"Office\"/></ZoneGroup>"
	    "</ZoneGroups></ZoneGroupState>");
	n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 2);
	CHECK(!sp[0].is_coordinator); CHECK(sp[1].is_coordinator);
	CHECK_INT(sonos_find_coordinator(sp, n, 0), 1);
	CHECK_INT(sp[0].group_size, 2);
	free(b);

	// Coordinator not among the members (stale reply): a member maps to itself.
	b = reply("<ZoneGroupState><ZoneGroups><ZoneGroup Coordinator=\"RINCON_GONE\" ID=\"g\">"
	          "<ZoneGroupMember UUID=\"RINCON_A\" Location=\"http://192.0.2.10:1400/x\" ZoneName=\"A\"/>"
	          "</ZoneGroup></ZoneGroups></ZoneGroupState>");
	n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 1);
	CHECK_INT(sonos_find_coordinator(sp, n, 0), 0);
	free(b);
}

static void malformed(void)
{
	sonos_speaker_t sp[MAX_SPEAKERS];
	char *b = t_dup("<s:Envelope></s:Envelope>", 25);
	CHECK_INT(sonos_parse_topology(b, sp, MAX_SPEAKERS), HTTP_ERR_PROTO);
	free(b);
	b = t_dup("", 0);
	CHECK_INT(sonos_parse_topology(b, sp, MAX_SPEAKERS), HTTP_ERR_PROTO);
	free(b);
	// Members without a usable address are skipped: https, junk, CR/LF,
	// bad port, a host longer than an IPv4 address, no Location at all.
	b = reply("<ZoneGroupState><ZoneGroups><ZoneGroup Coordinator=\"A\" ID=\"g\">"
	          "<ZoneGroupMember UUID=\"A\" Location=\"https://192.0.2.10:1443/x\" ZoneName=\"A\"/>"
	          "<ZoneGroupMember UUID=\"B\" Location=\"junk\" ZoneName=\"B\"/>"
	          "<ZoneGroupMember UUID=\"C\" Location=\"http://192.0.2.10:99999/x\" ZoneName=\"C\"/>"
	          "<ZoneGroupMember UUID=\"D\" Location=\"http://192.0.2.100.example.com:1400/x\" ZoneName=\"D\"/>"
	          "<ZoneGroupMember UUID=\"E\" ZoneName=\"E\"/>"
	          "<ZoneGroupMember UUID=\"F\" Location=\"http://192.0.2.15:1400/x&#13;&#10;X: y\" ZoneName=\"F\"/>"
	          "<ZoneGroupMember UUID=\"G\" Location=\"http://192.0.2.16:1400/x\" ZoneName=\"G\"/>"
	          "</ZoneGroup></ZoneGroups></ZoneGroupState>");
	int n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 1);
	CHECK_STR(sp[0].uuid, "G");
	free(b);
	// A long Location path is fine: only the host is used, and the path buffer
	// holds anything the Location buffer can (http_parse_url rejects paths
	// that don't fit).
	b = reply("<ZoneGroupState><ZoneGroups><ZoneGroup Coordinator=\"H\" ID=\"g\">"
	          "<ZoneGroupMember UUID=\"H\" Location=\"http://192.0.2.17:1400/xml/"
	          "a-rather-long-device-description-path/that-goes-on-and-on/and-on/device_description.xml\" ZoneName=\"H\"/>"
	          "</ZoneGroup></ZoneGroups></ZoneGroupState>");
	n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 1);
	CHECK_STR(sp[0].ip, "192.0.2.17");
	free(b);
	// Over-long attribute values are cut to the field size, never overflowed.
	char big[600];
	memset(big, 'N', sizeof big - 1); big[sizeof big - 1] = 0;
	char state[1400];
	snprintf(state, sizeof state, "<ZoneGroupState><ZoneGroup Coordinator=\"%s\" ID=\"%s\">"
	         "<ZoneGroupMember UUID=\"%s\" Location=\"http://192.0.2.10:1400/\" ZoneName=\"%.300s\"/>"
	         "</ZoneGroup></ZoneGroupState>", big + 400, big + 400, big + 400, big);
	b = reply(state);
	n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
	CHECK_INT(n, 1);
	CHECK_INT(strlen(sp[0].name), sizeof sp[0].name - 1);
	CHECK_INT(strlen(sp[0].uuid), sizeof sp[0].uuid - 1);
	free(b);
}

static void respects_max(void)
{
	// 40 members, room for 32 (and for 3): never writes past `max`.
	char state[8192] = "<ZoneGroupState><ZoneGroup Coordinator=\"R0\" ID=\"g\">";
	for (int i = 0; i < 40; i++) {
		char m[160];
		snprintf(m, sizeof m, "<ZoneGroupMember UUID=\"R%d\" Location=\"http://192.0.2.%d:1400/\" ZoneName=\"Room %d\"/>",
		         i, i + 1, i);
		strcat(state, m);
	}
	strcat(state, "</ZoneGroup></ZoneGroupState>");
	char *b = reply(state);
	sonos_speaker_t *sp = malloc(sizeof *sp * MAX_SPEAKERS); // exact size: ASan sees any overrun
	CHECK_INT(sonos_parse_topology(b, sp, MAX_SPEAKERS), MAX_SPEAKERS);
	free(b);
	free(sp);
	b = reply(state);
	sp = malloc(sizeof *sp * 3);
	CHECK_INT(sonos_parse_topology(b, sp, 3), 3);
	free(b);
	free(sp);
}

static void fuzz(void)
{
	char *full = reply(HOUSE);
	size_t len = strlen(full);
	for (size_t cut = 0; cut <= len; cut++) {
		char *b = t_dup(full, cut);
		sonos_speaker_t sp[MAX_SPEAKERS];
		int n = sonos_parse_topology(b, sp, MAX_SPEAKERS);
		CHECK(n == HTTP_ERR_PROTO || (n >= 0 && n <= 4));
		for (int i = 0; i < n; i++) {
			CHECK(sp[i].ip[0] && strlen(sp[i].ip) < sizeof sp[i].ip);
			int c = sonos_find_coordinator(sp, n, i);
			CHECK(c >= 0 && c < n);
		}
		free(b);
	}
	static const char NASTY[] = "<>&;#\"'/= \0x";
	for (int iter = 0; iter < t_iters(20000); iter++) {
		char *b = t_dup(full, len);
		int flips = 1 + (int)(t_rand() % 8);
		for (int f = 0; f < flips; f++) b[t_rand() % len] = NASTY[t_rand() % (sizeof NASTY - 1)];
		sonos_speaker_t *sp = malloc(sizeof *sp * 4);
		int n = sonos_parse_topology(b, sp, 4);
		CHECK(n == HTTP_ERR_PROTO || (n >= 0 && n <= 4));
		for (int i = 0; i < n; i++) CHECK(sonos_find_coordinator(sp, n, i) < n);
		free(sp);
		free(b);
	}
	free(full);
}

int main(void)
{
	RUN(parse_house); RUN(coordinator_changes); RUN(malformed); RUN(respects_max); RUN(fuzz);
	TEST_SUMMARY("topology");
}
