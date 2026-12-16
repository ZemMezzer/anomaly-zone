#pragma once

#include <steam/steamnetworkingtypes.h>

struct XrrReader;
struct XrrUp;
struct XrrDown;
struct XrrHost;
struct lua_State;
class CSE_Abstract;

void xrr_apply_faction_community(u16 obj_id, pcstr bare_community);
void xrr_seed_cse_community(CSE_Abstract* se, pcstr bare_community);
void xrr_handle_peer_faction_change(XrrUp& up);

void xrr_send_peer_faction_change(pcstr community);

void xrr_handle_host_faction_set(XrrReader& rd, lua_State* L);

void xrr_send_host_faction_set(u64 peer_netid, pcstr community);
void xrr_handle_faction_mirror(XrrDown& down);
void xrr_send_faction_mirror(u64 player_netid, pcstr community);
void xrr_send_faction_mirror_to(u64 to_netid, u64 player_netid,
                                 pcstr community);
void xrr_send_my_faction(pcstr community);
