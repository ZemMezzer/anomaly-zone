#include "stdafx.h"
extern LPCSTR zone_expedition_faction();
#include "pch_script.h"
#include "xrr_faction_sync.h"
#include "xrr_relation_sync.h"
#include "../net/xrr_net_manager.h"
#include "../net/xrr_send.h"
#include "../net/xrr_rpc_pda.h"
#include "../net/xrr_dispatch_ctx.h"
#include "../net/xrr_host_clock.h"
#include "../core/xrr_buf.h"
#include "../core/xrr_lifetime.h"
#include "../core/xrr_lua_call.h"
#include "../player/xrr_player_manager.h"
#include "../ai/xrr_ai_broadcast.h"
#include "../player/xrr_peer_data.h"
#include "Level.h"
#include "Actor.h"
#include "entity.h"
#include "InventoryOwner.h"
#include "relation_registry.h"
#include "alife_registry_wrappers.h"
#include "relation_registry_defs.h"
#include "character_community.h"
#include "ai_space.h"
#include "alife_simulator.h"
#include "alife_object_registry.h"
#include "alife_graph_registry.h"
#include "alife_graph_registry_inline.h"
#include "xrServer_Objects_ALife_Monsters.h"
#include "ai/stalker/ai_stalker.h"
#include "../../xrEngine/xr_object_list.h"
#include "memory_manager.h"
#include "visual_memory_manager.h"
#include "enemy_manager.h"
#include "script_engine.h"
#include "character_info.h"

// Proxies, like the actor, carry an "actor_<faction>" community; the peer reports
// the bare name.
static bool proxy_community(pcstr bare_community, CHARACTER_COMMUNITY& community)
{
    string128 full;
    strconcat(sizeof(full), full, "actor_", bare_community);
    community.set(full);
    return community.index() >= 0;
}

void xrr_apply_faction_community(u16 obj_id, pcstr bare_community)
{
    if (!bare_community || !bare_community[0]) return;

    CObject* obj = Level().Objects.net_Find(obj_id);
    CInventoryOwner* iown = smart_cast<CInventoryOwner*>(obj);
    CEntity*         ent  = smart_cast<CEntity*>(obj);
    if (!iown || !ent) return;

    CHARACTER_COMMUNITY community;
    if (!proxy_community(bare_community, community)) return;

    iown->SetCommunity(community.index());
    ent->ChangeTeam(community.team(), ent->g_Squad(), ent->g_Group());
}

void xrr_seed_cse_community(CSE_Abstract* se, pcstr bare_community)
{
    if (!se || !bare_community || !bare_community[0]) return;

    auto* trader   = smart_cast<CSE_ALifeTraderAbstract*>(se);
    auto* creature = smart_cast<CSE_ALifeCreatureAbstract*>(se);
    if (!trader || !creature) return;

    CHARACTER_COMMUNITY community;
    if (!proxy_community(bare_community, community)) return;

    trader->m_community_index = community.index();
    creature->s_team          = community.team();
}

static void host_send_faction_mirror(XrrHost& host, u64 player_netid, pcstr community);

void xrr_send_peer_faction_change(pcstr community)
{
    XrrPeer* peer = xrr_peer();
    if (!peer) return;

    XrrWriter writer;
    writer.w_str(community ? community : "");
    xrr_send(*peer, XrrMsgType::PEER_FACTION_CHANGE, writer.buf);
}

void xrr_handle_peer_faction_change(XrrUp& up)
{
    XrrStrView comm = up.rd.r_str();

    PeerPlayerData* pd = xrr_peer_data_for(up.host, up.sender);
    const xr_string bare(comm.ptr, comm.len);
    if (bare.empty()) return;
    if (!pd) return;

    if (bare != zone_expedition_faction())
    {
        xrr_send_host_faction_set(up.sender,zone_expedition_faction());
        return;
    }
    if (pd->faction == bare) return;
    pd->faction = bare;

    const u16 proxy_id = up.host.net.dummies().avatar_id(up.sender);
    if (proxy_id != u16(-1))
    {
        xrr_apply_faction_community(proxy_id, bare.c_str());
        host_send_faction_mirror(up.host, up.sender, bare.c_str());
    }
}

void xrr_send_host_faction_set(u64 peer_netid, pcstr community)
{
    if (!community || xr_strcmp(community,zone_expedition_faction())) return;
    XrrHost* host = xrr_host();
    if (!host) return;

    XrrWriter writer;
    writer.w_str(community ? community : "");
    xrr_send_to(*host, peer_netid, XrrMsgType::HOST_FACTION_SET, writer.buf);
}

void xrr_handle_host_faction_set(XrrReader& rd, lua_State* L)
{
    XrrStrView comm = rd.r_str();
    lua_pushlstring(L, comm.ptr, comm.len);
    xrr_lua_call_safe(L, "OnHostFactionSet", 1);
}

static void host_send_faction_mirror(XrrHost& host, u64 player_netid, pcstr community)
{
    XrrWriter writer;
    writer.w_u64(player_netid);
    writer.w_str(community ? community : "");
    for (const auto& info : host.net.get_player_manager()->peers())
    {
        if (info.netid == player_netid) continue;
        xrr_send_to_conn(info.conn, XrrMsgType::FACTION_MIRROR, writer.buf);
    }
}

void xrr_send_faction_mirror(u64 player_netid, pcstr community)
{
    if (XrrHost* host = xrr_host())
        host_send_faction_mirror(*host, player_netid, community);
}

void xrr_send_faction_mirror_to(u64 to_netid, u64 player_netid,
                                 pcstr community)
{
    XrrHost* host = xrr_host();
    if (!host) return;
    if (!community || !community[0]) return;

    XrrWriter writer;
    writer.w_u64(player_netid);
    writer.w_str(community);
    xrr_send_to(*host, to_netid, XrrMsgType::FACTION_MIRROR, writer.buf);
}

void xrr_send_my_faction(pcstr community)
{
    XrrHost* host = xrr_host();
    if (!host) return;
    host_send_faction_mirror(*host, host->net.get_my_snetid(), community);
}

void xrr_handle_faction_mirror(XrrDown& down)
{
    const u64  player_netid = down.rd.r_u64();
    XrrStrView comm         = down.rd.r_str();

    const xr_string bare(comm.ptr, comm.len);
    if (bare.empty()) return;

    // Stored per netid even without a local avatar: the join seed can land before the
    // avatars spawn, and the party HUD reads this map rather than the entity.
    down.peer.net.dummies().set_community(player_netid, bare.c_str());

    const u16 avatar_id = down.peer.net.dummies().avatar_id(player_netid);
    if (avatar_id == u16(-1)) return;
    if (CActor* actor = Actor(); actor && actor->ID() == avatar_id) return;

    xrr_apply_faction_community(avatar_id, bare.c_str());
}
