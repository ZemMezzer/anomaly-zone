#pragma once
#include <filesystem>
#include <fstream>
#include <array>
#include <unordered_set>
#include <string>
#include <random>
#include "zone_mail.h"
#include "Actor.h"
#include "ActorCondition.h"
#include "relation_registry.h"
#include "alife_registry_wrappers.h"
#include "relation_registry_defs.h"
#include "alife_simulator.h"
#include "alife_object_registry.h"

namespace zone_catalog
{
namespace fs = std::filesystem;
inline fs::path saves()
{
    string_path path;
    FS.update_path(path, "$game_saves$", "");
    return path;
}

inline bool valid_id(const std::string& id)
{
    const auto n = id.find('_');
    return n > 0 && n < id.size() && n + 1 < id.size() && id.size() <= 40 &&
        id.find('_', n + 1) == std::string::npos && id.find_first_not_of("0123456789_") == std::string::npos;
}
inline bool valid_name(const std::string& name)
{
    if (name.empty() || name.size() > 32 || name.front() == ' ' || name.back() == ' ') return false;
    for (unsigned char c : name)
        if (c < 32 || c == 127 || c == '%' || c == '"' || c == ';') return false;
    return true;
}

struct ExpeditionRules
{
    std::string faction, start;
    Fvector position{};
    u32 lv = 0, gv = 0;

    bool resolve(const std::string& group, const std::string& point)
    {
        for (const auto* key : {&group, &point})
            if (key->empty() || key->size()>96 || key->find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos)
                return false;
        string_path path;
        FS.update_path(path,"$game_config$","plugins\\new_game_start_locations.ltx");
        CInifile cfg(path);
        const auto section=group+"_start_locations";
        const auto key=point.c_str();
        if (!cfg.section_exist(section.c_str()) || !cfg.line_exist(section.c_str(),key) || !cfg.section_exist(key))
            return false;
        for (auto field : {"lvid","gvid","x","y","z"})
            if (!cfg.line_exist(key,field)) return false;
        lv=cfg.r_u32(key,"lvid");
        gv=cfg.r_u32(key,"gvid");
        position.set(cfg.r_float(key,"x"),cfg.r_float(key,"y"),cfg.r_float(key,"z"));
        faction=group;
        start=point;
        return true;
    }
};
// Staging a menu selection must not change a running session.
inline ExpeditionRules staged;
inline std::string staged_id;
struct GameSession
{
    ExpeditionRules rules;
    std::string character, world, mode, creation;
    std::unordered_set<u16> portable;
    bool checkpoint = false;
    void clear() { rules = {}; portable.clear(); character.clear(); world.clear(); mode.clear(); creation.clear(); }
};
inline GameSession session;

inline bool write_atomic(const fs::path& dest, const std::string& data)
{
    std::error_code ec;
    fs::create_directories(dest.parent_path(), ec);
    if (ec) return false;
    auto tmp = dest;
    tmp += ".tmp";
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), data.size());
    f.close();
    if (f) fs::rename(tmp, dest, ec);
    if (f && !ec) return true;
    fs::remove(tmp, ec);
    return false;
}
inline bool read_file(const fs::path& src, std::string& data, size_t limit)
{
    std::ifstream f(src, std::ios::binary | std::ios::ate);
    const auto size = f.tellg();
    if (size <= 0 || size > std::streamoff(limit)) return false;
    data.resize(size_t(size));
    f.seekg(0);
    return bool(f.read(data.data(), data.size()));
}

// Validate the header and all payloads together before decoding any Lua data.
constexpr u32 world_tag = 0x32575A41;
struct Record
{
    struct Header
    {
        u32 tag, sizes[4];
        char id[41], name[33];
        char reserved[2];
    } h{};
    std::array<std::string, 4> parts;
    // Optional typed section after the four fixed payloads, before the file CRC.
    std::string mail;
    static constexpr size_t limit = 256u << 20;
    bool load(const fs::path& path, u32 tag, const std::string& id)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(&h),sizeof(h)) || h.tag != tag ||
            h.id[40] || h.name[32] || h.id != id || !valid_name(h.name) ||
            !h.sizes[0] || h.sizes[0] > (8u << 20)) return false;

        u32 crc = crc32(&h,sizeof(h));
        size_t total = 0;
        for (int i=0; i<4; ++i)
        {
            total += h.sizes[i];
            if (total > limit) return false;
            auto& s = parts[i];
            s.resize(h.sizes[i]);
            if (!f.read(s.data(), s.size())) return false;
            if (!s.empty()) crc = crc32(s.data(),h.sizes[i],crc);
        }
        mail.clear();
        const auto tail = f.tellg();
        f.seekg(0,std::ios::end);
        const auto remaining = f.tellg()-tail;
        f.seekg(tail);
        if (tag == world_tag && remaining > 4)
        {
            u32 section[2];
            if (!f.read(reinterpret_cast<char*>(section), sizeof(section)) ||
                section[0] != zone_mail::tag || !section[1] || section[1] > limit-total) return false;
            mail.resize(section[1]);
            if (!f.read(mail.data(), mail.size())) return false;
            crc = crc32(section, sizeof(section), crc);
            crc = crc32(mail.data(), section[1], crc);
        }
        u32 stored;
        return f.read(reinterpret_cast<char*>(&stored),sizeof(stored)) && stored == crc && f.peek() == EOF;
    }
    bool commit(const fs::path& path, u32 tag, const std::string& id, const std::string& name)
    {
        if (!valid_id(id) || !valid_name(name) || parts[0].empty() || parts[0].size() > (8u<<20)) return false;
        h = {};
        h.tag = tag;
        memcpy(h.id,id.data(),id.size());
        memcpy(h.name,name.data(),name.size());
        size_t total = 0;
        for (int i=0; i<4; ++i)
        {
            total += parts[i].size();
            if (total > limit) return false;
            h.sizes[i] = u32(parts[i].size());
        }
        std::string bytes(reinterpret_cast<const char*>(&h),sizeof(h));
        for (auto& s : parts) bytes += s;
        if (!mail.empty())
        {
            if (tag != world_tag || mail.size() > limit-total) return false;
            const u32 section[] = {zone_mail::tag, u32(mail.size())};
            bytes.append(reinterpret_cast<const char*>(section),sizeof(section));
            bytes += mail;
        }
        const u32 crc = crc32(bytes.data(),u32(bytes.size()));
        bytes.append(reinterpret_cast<const char*>(&crc),sizeof(crc));
        return write_atomic(path,bytes);
    }
};
struct Storage
{
    const char* folder;
    const char* ext;
    u32 tag;
    fs::path path(const std::string& id) const { return saves()/folder/(id+ext); }
};
inline const Storage CharacterStorage{"characters",".character",0x31435A41};
inline const Storage ExpeditionStorage{"expeditions",".world",world_tag};
inline const Storage& store(bool world) { return world ? ExpeditionStorage : CharacterStorage; }
inline const char* extensions[] = {".scop",".scoc",".xrr_peers"};
inline std::string slot(const std::string& id) { return "az_"+id+"_1"; }

inline bool erase(LPCSTR id, bool world)
{
    if (g_pGameLevel || !id || !valid_id(id)) return false;
    std::error_code ec;
    if (!fs::remove(store(world).path(id),ec)) return false;
    if (world)
        for (auto ext : {".scop",".scoc",".xrr_peers",".dds"})
            FS.file_delete("$game_saves$",(slot(id)+ext).c_str());
    return true;
}
inline bool rename_entry(LPCSTR id, bool world, LPCSTR name)
{
    if (g_pGameLevel || !id || !valid_id(id) || !name || !valid_name(name)) return false;
    Record r;
    const auto& st = store(world);
    return r.load(st.path(id),st.tag,id) && r.commit(st.path(id),st.tag,id,name);
}
inline int ids(lua_State* L)
{
    const auto& st = store(lua_toboolean(L,1)!=0);
    lua_newtable(L);
    std::error_code ec;
    int n=0;
    for (fs::directory_iterator it(saves()/st.folder,ec),end; !ec && it!=end; it.increment(ec))
    {
        const auto& p = it->path();
        if (p.extension()!=st.ext || !it->is_regular_file(ec)) continue;
        auto id = p.stem().u8string();
        if (!valid_id(id)) continue;
        lua_pushstring(L,id.c_str());
        lua_rawseti(L,-2,++n);
    }
    return 1;
}
// The world metadata begins with two engine-owned keys, followed by the Lua payload.
inline bool split_rules(const std::string& bytes, ExpeditionRules& rules, size_t& offset)
{
    const auto a=bytes.find('\n');
    if (a==std::string::npos || a>96) return false;
    const auto b=bytes.find('\n',a+1);
    if (b==std::string::npos || b-a>97 || b+1>=bytes.size()) return false;
    rules.faction=bytes.substr(0,a);
    rules.start=bytes.substr(a+1,b-a-1);
    offset=b+1;
    return true;
}
inline int get(lua_State* L)
{
    const std::string id=luaL_checkstring(L,1);
    const bool world=lua_toboolean(L,2)!=0;
    const auto& st=store(world);
    Record r;
    if (!valid_id(id) || !r.load(st.path(id),st.tag,id)) return 0;
    size_t offset=0;
    ExpeditionRules rules;
    if (world && !split_rules(r.parts[0],rules,offset)) return 0;
    lua_pushlstring(L,r.parts[0].data()+offset,r.parts[0].size()-offset);
    lua_pushstring(L,r.h.name);
    if (!world) return 2;
    lua_pushstring(L,rules.faction.c_str());
    lua_pushstring(L,rules.start.c_str());
    return 4;
}
inline int save(lua_State* L)
{
    const std::string id=luaL_checkstring(L,1);
    const bool world=lua_toboolean(L,2)!=0;
    const auto& st=store(world);
    const std::string name=luaL_checkstring(L,3);
    size_t n=0;
    const char* data=luaL_checklstring(L,4,&n);
    if (!valid_id(id)) return 0;
    Record r;
    if (world)
    {
        if (id!=session.world || session.rules.faction.empty()) return 0;
        r.parts[0]=session.rules.faction+"\n"+session.rules.start+"\n";
    }
    else if (id!=session.character) return 0;
    r.parts[0].append(data,n);
    if (world)
    {
        if (!lua_isstring(L,5)) return 0;
        const char* state=lua_tolstring(L,5,&n);
        r.parts[2].assign(state,n);
        if (!zone_mail::save(id,r.mail)) return 0;
        for (int i : {0,2})
        {
            const auto p=saves()/(slot(id)+extensions[i]);
            std::error_code ec;
            if (i==2 && !fs::exists(p,ec) && !ec) continue;
            if (!read_file(p,r.parts[i+1],Record::limit)) return 0;
        }
    }
    else if (lua_istable(L,5) && id == session.character)
    {
        session.portable.clear();
        lua_pushnil(L);
        while (lua_next(L,5))
        {
            session.portable.insert(u16(lua_tointeger(L,-1)));
            lua_pop(L,1);
        }
    }
    lua_pushboolean(L,r.commit(st.path(id),st.tag,id,name));
    return 1;
}
inline bool stage_world(LPCSTR id)
{
    if (!id || !valid_id(id)) return false;
    Record r;
    if (!r.load(ExpeditionStorage.path(id), ExpeditionStorage.tag,id) ||
        r.parts[1].empty() || r.parts[2].empty()) return false;
    ExpeditionRules keys;
    size_t offset=0;
    staged_id.clear();
    if (!split_rules(r.parts[0],keys,offset) || !staged.resolve(keys.faction,keys.start)) return false;
    if (!zone_mail::stage(r.mail)) return false;
    staged_id=id;
    for (int i=2;i>=0;--i)
    {
        auto path=saves()/(slot(id)+extensions[i]);
        if (!r.parts[i+1].empty())
        {
            if (!write_atomic(path,r.parts[i+1])) return false;
        }
        else
        {
            std::error_code ec;
            fs::remove(path,ec);
            if (ec) return false;
        }
    }
    string_path dir;
    FS.update_path(dir,"$game_saves$","");
    FS.rescan_path(dir,FALSE);
    FS.rescan_pathes();
    return true;
}
inline int uid(lua_State* L)
{
    static std::random_device rng;
    const auto id=std::to_string(rng())+"_"+std::to_string(rng());
    lua_pushstring(L,id.c_str());
    return 1;
}
// Decimal IDs generated before face selection never had leading zeroes.
// Keep this list append-only. Old profiles keep their original CRC mapping.
inline constexpr LPCSTR character_faces[] = {
    "face01", "face00", "face06", "face05", "facehero", "faceisg", "facer1", "facerng1", "facerng2"
};
inline LPCSTR character_face(const std::string& id)
{
    if (id.size()>2 && id[0]=='0' && id[1]>='1' && id[1]<='9' && id[2]!='_')
        return character_faces[id[1]-'1'];
    return character_faces[crc32(id.data(), (u32)id.size()) % 3];
}
// Initial inventory is committed before any world is started or joined.
inline int create_character(lua_State* L)
{
    const std::string name=luaL_checkstring(L,1);
    size_t size=0;
    const auto data=luaL_checklstring(L,2,&size);
    const int face=luaL_optinteger(L,3,0);
    if (face<0 || face>9) return 0;
    uid(L);
    std::string id=lua_tostring(L,-1);
    if (face)
    {
        id="0"+std::to_string(face)+id;
        lua_pop(L,1);
        lua_pushstring(L,id.c_str());
    }
    const auto path=CharacterStorage.path(id);
    std::error_code ec;
    if (fs::exists(path,ec) || ec) return 0;
    Record r;
    r.parts[0].assign(data,size);
    return r.commit(path,CharacterStorage.tag,id,name) ? 1 : 0;
}
inline int selection(lua_State* L)
{
    if (lua_gettop(L))
    {
        if (lua_isnil(L,1)) { zone_mail::select("","",""); session.clear(); return 0; }
        GameSession next;
        next.character=luaL_checkstring(L,1);
        next.mode=luaL_checkstring(L,2);
        next.world=luaL_optstring(L,3,"");
        next.creation=luaL_optstring(L,4,"");
        if (!valid_id(next.character)) return 0;
        if (next.mode=="create")
        {
            if (!valid_id(next.world) || !next.rules.resolve(luaL_checkstring(L,5),luaL_checkstring(L,6))) return 0;
        }
        else if (next.mode=="local")
        {
            if (next.world.empty() || staged_id!=next.world) return 0;
            next.rules=staged;
        }
        else if (next.mode=="active")
        {
            if (next.world!=session.world || next.character!=session.character) return 0;
            next.rules=session.rules;
        }
        zone_mail::select(next.mode,next.world,next.character);
        session=std::move(next);
        lua_pushboolean(L,1);
        return 1;
    }
    lua_pushstring(L,session.character.c_str());
    lua_pushstring(L,session.mode.c_str());
    lua_pushstring(L,session.world.c_str());
    lua_pushstring(L,session.creation.c_str());
    lua_pushstring(L,session.rules.faction.c_str());
    lua_pushstring(L,session.rules.start.c_str());
    return 6;
}
inline int vitals(lua_State* L)
{
    if (!g_pGameLevel || !Actor()) return 0;
    auto& c=Actor()->conditions();
    if (lua_gettop(L)==5)
    {
        c.SetHealth(float(luaL_checknumber(L,1)));
        c.SetPower(float(luaL_checknumber(L,2)));
        c.SetPsyHealth(float(luaL_checknumber(L,3)));
        c.SetSatiety(float(luaL_checknumber(L,4)));
        c.SetRadiation(float(luaL_checknumber(L,5)));
        return 0;
    }
    lua_pushnumber(L,c.GetHealth());
    lua_pushnumber(L,c.GetPower());
    lua_pushnumber(L,c.GetPsyHealth());
    lua_pushnumber(L,c.GetSatiety());
    lua_pushnumber(L,c.GetRadiation());
    return 5;
}
inline int goodwill(lua_State* L)
{
    auto& reg=RELATION_REGISTRY::relation_registry().registry();
    const bool restore=lua_istable(L,1);
    if (!restore) lua_newtable(L);
    auto sync=[&](int key, auto& map, auto index)
    {
        if (restore)
        {
            lua_rawgeti(L,1,key);
            if (lua_isnumber(L,-1)) map[index].SetGoodwill(int(lua_tointeger(L,-1)));
            else map.erase(index);
            lua_pop(L,1);
        }
        else
        {
            auto it=map.find(index);
            if (it==map.end()) return;
            lua_pushinteger(L,it->second.Goodwill());
            lua_rawseti(L,1,key);
        }
    };
    auto& communities=reg.objects(0).communities;
    for (int i=0;i<256;++i) sync(-1-i,communities,CHARACTER_COMMUNITY_INDEX(i));
    for (const auto& kv : ai().alife().objects().objects())
    {
        if (!kv.first) continue;
        if (!reg.objects_ptr(kv.first))
        {
            if (!restore) continue;
            lua_rawgeti(L,1,kv.first);
            bool needed=lua_isnumber(L,-1);
            lua_pop(L,1);
            if (!needed) continue;
        }
        sync(kv.first,reg.objects(kv.first).personal,u16(0));
    }
    return 1;
}
inline void bind(lua_State* L)
{
    zone_mail::bind(L);
    lua_getglobal(L,"game");
    const luaL_Reg methods[]={{"zone_vitals",vitals},{"zone_ids",ids},{"zone_get",get},{"zone_save",save},
        {"zone_create_character",create_character},{"zone_uid",uid},{"zone_session",selection},{"zone_goodwill",goodwill},{nullptr,nullptr}};
    luaL_register(L,nullptr,methods);
    lua_pop(L,1);
}
}
