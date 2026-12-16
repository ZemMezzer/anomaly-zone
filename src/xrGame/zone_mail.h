#pragma once
#include <string>
struct XrrWriter;
struct XrrReader;
struct lua_State;

namespace zone_mail
{
    constexpr u32 tag = 0x314c4d5a; // ZML1
    bool stage(const std::string& bytes);
    bool save(const std::string& world, std::string& bytes);
    void select(const std::string& mode, const std::string& world, const std::string& character);
    void bind(lua_State* L);
    bool resolve(u64 target, std::string& id, std::string& name);
    bool transmit(u64 target, const std::string& id, const XrrWriter& packet);
    void receive(u64 sender, XrrReader& packet);
}
