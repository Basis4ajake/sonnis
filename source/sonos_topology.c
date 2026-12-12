// The pure half of sonos_discovery: turning a GetZoneGroupState reply into
// the room list. No sockets and no 3DS calls, so it is unit-tested and fuzzed
// on a PC (tests/).
#include "sonos_discovery.h"
#include "http_parse.h"
#include "xml_util.h"

#include <string.h>

int sonos_find_coordinator(const sonos_speaker_t *s, int count, int i)
{
	for (int j = 0; j < count; j++)
		if (!strcmp(s[j].uuid, s[i].coordinator_uuid)) return j;
	return i;
}

int sonos_parse_topology(char *soap_body, sonos_speaker_t *out, int max)
{
	// The state document is XML escaped inside the SOAP envelope. Unescape it
	// in place (escaped text is always longer, so this is safe).
	const char *c; size_t n;
	if (!xml_find(soap_body, "ZoneGroupState", NULL, &c, &n, NULL)) return HTTP_ERR_PROTO;
	char *state = (char *)c;
	state[n] = 0;
	xml_unescape(state);

	int count = 0;
	const char *p = state, *grp_open, *grp_c, *grp_after;
	size_t grp_n;
	while (count < max && xml_find(p, "ZoneGroup", &grp_open, &grp_c, &grp_n, &grp_after)) {
		char coord[48], gid[64];
		xml_attr(grp_open, "Coordinator", coord, sizeof coord);
		xml_attr(grp_open, "ID", gid, sizeof gid);

		// Iterate members only inside this group's content.
		char saved = grp_c[grp_n];
		((char *)grp_c)[grp_n] = 0;
		const char *m = grp_c, *mopen, *mafter;
		int first_in_group = count;
		while (count < max && xml_find(m, "ZoneGroupMember", &mopen, NULL, NULL, &mafter)) {
			sonos_speaker_t *s = &out[count];
			memset(s, 0, sizeof *s);
			char loc[128], invis[8], host[sizeof s->ip], path[sizeof loc];
			int port;
			xml_attr(mopen, "UUID", s->uuid, sizeof s->uuid);
			xml_attr(mopen, "ZoneName", s->name, sizeof s->name);
			xml_attr(mopen, "Location", loc, sizeof loc);
			xml_attr(mopen, "Invisible", invis, sizeof invis);
			// host is exactly as big as s->ip: an over-long host is rejected
			// instead of being cut down to a different, valid-looking address.
			if (http_parse_url(loc, host, sizeof host, &port, path, sizeof path))
				str_copy(s->ip, host, sizeof s->ip);
			str_copy(s->group_id, gid, sizeof s->group_id);
			str_copy(s->coordinator_uuid, coord, sizeof s->coordinator_uuid);
			s->is_coordinator = !strcmp(s->uuid, coord);
			s->invisible = invis[0] == '1';
			s->reachable = true;
			if (s->ip[0]) count++;
			m = mafter;
		}
		((char *)grp_c)[grp_n] = saved;

		int visible = 0;
		for (int i = first_in_group; i < count; i++) if (!out[i].invisible) visible++;
		for (int i = first_in_group; i < count; i++) out[i].group_size = visible;
		p = grp_after;
	}
	return count;
}
