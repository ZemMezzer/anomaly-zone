#pragma once
#include "game_graph.h"
#include <queue>
#include <set>
#include <functional>

// Single-player actors stay alive during network observation. Never retain
// an object across net_Destroy, including during a host-directed level change.
namespace zone_recovery
{
static std::set<const CObject*> ghosts;
static bool orbit = false;
static float heading = 0, pitch = 0;
static int cycle = 0;

static int peer(lua_State* L)
{
    std::string id, name;
    if (!zone_mail::resolve(_strtoui64(luaL_checkstring(L,1),nullptr,10),id,name)) return 0;
    lua_pushstring(L,id.c_str());
    return 1;
}
static int ghost(lua_State* L)
{
    auto* object = Level().Objects.net_Find(u16(luaL_checkinteger(L,1)));
    if (!object || !smart_cast<CActor*>(object)) return 0;
    if (lua_toboolean(L,2)) ghosts.insert(object);
    else ghosts.erase(object);
    const bool present = ghosts.count(object) == 0;
    object->setVisible(present);
    object->setEnabled(present);
    return 0;
}
static int watch(lua_State* L)
{
    const int id = int(luaL_checkinteger(L,1));
    if (id < 0)
    {
        if (orbit && Actor()) remove_cam_position_direction();
        orbit = false;
        cycle = 0;
        return 0;
    }
    auto* target = Level().Objects.net_Find(u16(id));
    if (!target || target==Actor()) return 0;
    if (!orbit)
    {
        orbit=true;
        pitch=-0.18f;
        heading=target->XFORM().k.getH();
    }
    Fvector pivot=target->Position(), back, camera, angles;
    pivot.y+=1.55f;
    back.setHP(heading,pitch).mul(-1.f);
    collide::rq_result hit;
    float range=3.4f;
    if (Level().ObjectSpace.RayPick(pivot,back,range,collide::rqtStatic,hit,target))
        range=_max(0.05f,hit.range-0.18f);
    camera.mad(pivot,back,range);
    angles.set(heading,pitch,0);
    set_cam_position_direction(camera,angles,1,false,false);
    lua_pushinteger(L,cycle);
    cycle=0;
    return 1;
}

// Travel distances along the actual ALife graph. Local coordinates of two
// different levels are unrelated, especially underground.
static std::vector<float> routes(u32 start)
{
    const auto& graph=ai().game_graph();
    std::vector<float> cost(graph.header().vertex_count(),FLT_MAX);
    using Entry=std::pair<float,u32>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> todo;
    cost[start]=0;
    todo.emplace(0.f,start);
    while (!todo.empty())
    {
        auto current=todo.top();
        todo.pop();
        const u32 v=current.second;
        if (current.first!=cost[v]) continue;
        CGameGraph::const_iterator it,end;
        graph.begin(v,it,end);
        for (;it!=end;++it)
        {
            const auto to=graph.value(v,it);
            const float next=current.first+graph.edge_weight(it);
            if (to<cost.size() && next<cost[to])
            {
                cost[to]=next;
                todo.emplace(next,to);
            }
        }
    }
    return cost;
}

static int levels(lua_State* L)
{
    const auto& g=ai().game_graph();
    lua_newtable(L);
    for (u32 i=0;i<g.header().vertex_count();++i)
    {
        lua_pushinteger(L,i);
        lua_rawseti(L,-2,g.vertex(i)->level_id()+1);
    }
    return 1;
}
static float field(lua_State* L,int index)
{
    lua_rawgeti(L,-1,index);
    const float v=float(lua_tonumber(L,-1));
    lua_pop(L,1);
    return v;
}

// Host decision. Roster rows: object id, phase (0 live, 1 transferring,
// 2 spectator). Camp rows: graph vertex, xyz, eligibility, home base.
// A living player must physically reach a camp. Only a wipe may change maps.
static int decide(lua_State* L)
{
    luaL_checktype(L,1,LUA_TTABLE);
    luaL_checktype(L,2,LUA_TTABLE);
    const u32 source=u32(luaL_checkinteger(L,3));
    const auto& g=ai().game_graph();
    if (!g.valid_vertex_id(source)) return 0;
    std::vector<Fvector> living;
    bool waiting=false;
    for (int i=1;i<=int(lua_objlen(L,1));++i)
    {
        lua_rawgeti(L,1,i);
        const int phase=int(field(L,2));
        if (phase==1) return 0;
        if (phase==0)
        {
            auto* player=Level().Objects.net_Find(u16(field(L,1)));
            if (!player) return 0;
            living.push_back(player->Position());
        }
        else waiting=true;
        lua_pop(L,1);
    }
    if (!waiting) return 0;
    std::vector<float> cost;
    if (living.empty()) cost=routes(source);
    int best=0,home=0;
    float score=FLT_MAX;
    for (int i=1;i<=int(lua_objlen(L,2));++i)
    {
        lua_rawgeti(L,2,i);
        const u32 gv=u32(field(L,1));
        Fvector point;
        point.set(field(L,2),field(L,3),field(L,4));
        const bool allowed=field(L,5)>0, base=field(L,6)>0;
        lua_pop(L,1);
        if (!g.valid_vertex_id(gv)) continue;
        if (base) home=i;
        if (!allowed) continue;
        if (living.empty())
        {
            if (cost[gv]<score) { best=i; score=cost[gv]; }
        }
        else if (g.vertex(gv)->level_id()==g.vertex(source)->level_id())
        {
            for (const auto& pos:living)
            {
                const float d=point.distance_to(pos);
                if (d<=45.f && fabsf(pos.y-point.y)<10.f && d<score)
                { best=i; score=d; }
            }
        }
    }
    if (!best && living.empty()) best=home;
    if (!best) return 0;
    lua_pushinteger(L,best);
    lua_pushboolean(L,living.empty());
    return 2;
}
static void bind(lua_State* L)
{
    lua_getglobal(L,"game");
    const luaL_Reg methods[]={{"zone_peer_character",peer},{"zone_ghost",ghost},{"zone_watch",watch},
        {"zone_recovery",decide},{"zone_levels",levels},{nullptr,nullptr}};
    luaL_register(L,nullptr,methods);
    lua_pop(L,1);
}
}

bool zone_observing(const CObject* o) { return !zone_recovery::ghosts.empty() && zone_recovery::ghosts.count(o)!=0; }
void zone_forget_actor(const CObject* o)
{
    zone_recovery::ghosts.erase(o);
    if (o==Actor()) { zone_recovery::orbit=false; zone_recovery::cycle=0; }
}
bool zone_orbit_input(int dx,int dy,int step)
{
    using namespace zone_recovery;
    if (!orbit) return false;
    heading-=dx*0.004f;
    pitch-=dy*0.004f;
    clamp(pitch,-1.15f,0.9f);
    cycle+=step;
    return true;
}
