#include "stdafx.h"
#include "xrr_transport.h"

// Only here: steam_api.h carries the inline SteamAPI_Init wrapper and its
// interface-version check.
#include <steam/steam_api.h>
#include <steam/isteamuser.h>
#include <steam/isteamfriends.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>

// Exported by GameNetworkingSockets.dll but declared in no partner-SDK header.
extern "C" {
    __declspec(dllimport) bool GameNetworkingSockets_Init(
        const SteamNetworkingIdentity* pIdentity, SteamNetworkingErrMsg& errMsg);
    __declspec(dllimport) void GameNetworkingSockets_Kill();
}

namespace
{
    xrr::transport::Mode g_mode = xrr::transport::Mode::None;
    u64                   g_lan_id = 0;
    bool                  g_lan_id_loaded = false;

    // Heap-held: a joinable global std::thread would std::terminate in its static
    // dtor on any exit that skips shutdown().
    std::thread*          g_pump = nullptr;
    std::atomic<bool>     g_pump_running{ false };

    // Capped to 48 bits so it round-trips through a Lua double.
    u64 load_or_create_lan_id()
    {
        string_path path;
        xr_strcpy(path, FS.get_path("$app_data_root$")->m_Path);
        xr_strcat(path, "xrrazom_lan_id.bin");

        static const u64 k_id_mask = 0x0000FFFFFFFFFFFFull;

        FILE* file = fopen(path, "rb");
        if (file)
        {
            u64 id = 0;
            fread(&id, sizeof(id), 1, file);
            fclose(file);
            if (id != 0 && id <= k_id_mask) return id;
        }

        std::random_device rd;
        std::mt19937_64    gen(rd());
        u64 id = (gen() & k_id_mask) | 1ull;

        file = fopen(path, "wb");
        if (file)
        {
            fwrite(&id, sizeof(id), 1, file);
            fclose(file);
        }
        return id;
    }

    void ensure_lan_id()
    {
        if (!g_lan_id_loaded)
        {
            g_lan_id = load_or_create_lan_id();
            g_lan_id_loaded = true;
        }
    }

    bool g_admitted = false;

    void pump_loop()
    {
        PROF_THREAD("xrRazom Net Pump");
        while (g_pump_running.load(std::memory_order_relaxed))
        {
            {
                PROF_EVENT("xrr::net_callbacks");
                if (g_mode == xrr::transport::Mode::Steam)
                    SteamAPI_RunCallbacks();
                else if (auto* sockets = SteamNetworkingSockets_LibV12())
                    sockets->RunCallbacks();   // standalone GNS has no SteamAPI pipe
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    void start_pump()
    {
        g_pump_running = true;
        g_pump = new std::thread(pump_loop);
    }

    // Steamworks forbids any Steam call racing SteamAPI_Shutdown / GameNetworkingSockets_Kill.
    void stop_pump()
    {
        if (!g_pump) return;
        g_pump_running = false;
        g_pump->join();
        delete g_pump;
        g_pump = nullptr;
    }
}

// Called once from WinMain, before mounting game data or starting a callback thread.
const char* xrr_steam_admit()
{
    constexpr AppId_t cop = 41700;
    char app[32]{};
    if (GetEnvironmentVariableA("SteamAppId", app, sizeof(app)) != 5 || strcmp(app, "41700"))
        return "Launch S.T.A.L.K.E.R.: Call of Pripyat (classic) from your Steam library.";

    SteamErrMsg error{};
    if (SteamAPI_InitEx(&error) != k_ESteamAPIInitResult_OK)
        return "Steam initialization failed. Sign in to Steam and launch Call of Pripyat again.";

    const char* failure = nullptr;
    auto* apps = SteamApps();
    auto* user = SteamUser();
    auto* utils = SteamUtils();
    if (!utils || utils->GetAppID() != cop || !apps || !user || !user->GetSteamID().IsValid())
        failure = "A valid Steam session for Call of Pripyat (41700) is required.";
    else if (!apps->BIsSubscribedApp(cop))
        failure = "Your Steam account has no active license for Call of Pripyat (classic).";
    else if (!apps->BIsAppInstalled(cop))
        failure = "Install Call of Pripyat (classic) in Steam to play Anomaly Zone.";

    if (failure)
        SteamAPI_Shutdown();
    else
        g_admitted = true;
    return failure;
}

namespace xrr::transport
{

bool init()
{
    if (!g_admitted) return false;
    if (g_mode == Mode::Steam) return true;
    g_mode = Mode::Steam;
    Msg("[xrRazom] transport=Steam, Call of Pripyat license verified (41700)");
    start_pump();
    return true;
}

void shutdown()
{
    stop_pump();
    if (g_admitted) SteamAPI_Shutdown();
    g_admitted = false;
    g_mode = Mode::None;
}

Mode mode()        { return g_mode; }
bool has_friends() { return g_mode == Mode::Steam; }
bool has_relay()   { return g_mode == Mode::Steam; }
// A failed Steam login must not silently expose a direct-IP listener.
bool can_host_lan() { return g_mode == Mode::Gns && !SteamAPI_IsSteamRunning(); }
bool has_p2p()     { return g_mode == Mode::Steam; }

u64 self_id()
{
    if (g_mode == Mode::Steam)
    {
        if (auto* user = ::SteamUser())
        {
            u64 id = user->GetSteamID().ConvertToUint64();
            if (id != 0) return id;
        }
    }
    return lan_id();
}

u64 lan_id()
{
    ensure_lan_id();
    return g_lan_id;
}

pcstr nickname()
{
    if (g_mode == Mode::Steam)
    {
        if (auto* friends = ::SteamFriends()) return friends->GetPersonaName();
    }
    return "Player";
}

ISteamNetworkingSockets* sockets()
{
    switch (g_mode)
    {
        case Mode::Steam: return SteamNetworkingSockets_SteamAPI();
        case Mode::Gns:   return SteamNetworkingSockets_LibV12();
        case Mode::None:  return nullptr;
    }
    return nullptr;
}

ISteamNetworkingUtils* utils()
{
    switch (g_mode)
    {
        case Mode::Steam: return SteamNetworkingUtils_SteamAPI();
        case Mode::Gns:   return SteamNetworkingUtils_LibV4();
        case Mode::None:  return nullptr;
    }
    return nullptr;
}

ISteamNetworkingMessages* messages()
{
    switch (g_mode)
    {
        case Mode::Steam: return SteamNetworkingMessages_SteamAPI();
        case Mode::Gns:   return SteamNetworkingMessages_LibV2();
        case Mode::None:  return nullptr;
    }
    return nullptr;
}

} // namespace xrr::transport

namespace
{
    // -1 = not reported, by a Steam client that predates the knob.
    int netsim_read_i32(ISteamNetworkingUtils* utils, ESteamNetworkingConfigValue config)
    {
        int32 out = 0; size_t cb = sizeof(out);
        const auto result = utils->GetConfigValue(config, k_ESteamNetworkingConfig_Global, 0, nullptr, &out, &cb);
        return (result == k_ESteamNetworkingGetConfigValue_OK
             || result == k_ESteamNetworkingGetConfigValue_OKInherited) ? int(out) : -1;
    }
    float netsim_read_float(ISteamNetworkingUtils* utils, ESteamNetworkingConfigValue config)
    {
        float out = 0.f; size_t cb = sizeof(out);
        const auto result = utils->GetConfigValue(config, k_ESteamNetworkingConfig_Global, 0, nullptr, &out, &cb);
        return (result == k_ESteamNetworkingGetConfigValue_OK
             || result == k_ESteamNetworkingGetConfigValue_OKInherited) ? out : -1.f;
    }
}

void xrr_net_sim_cmd(const char* args)
{
    ISteamNetworkingUtils* utils = xrr::transport::utils();
    if (!utils)
    {
        Msg("![xrRazom][netsim] transport not initialized yet");
        return;
    }

    if (args && *args)
    {
        // "off" is the all-defaults parse, not a second assignment path.
        int lag = 0, rtime = 20;
        float loss = 0.f, reorder = 0.f;
        if (0 != xr_strcmp(args, "off")
            && sscanf(args, "%d %f %f %d", &lag, &loss, &reorder, &rtime) < 1)
        {
            Msg("![xrRazom][netsim] usage: xrr_net_sim <lag_ms> [loss_pct] [reorder_pct] [reorder_ms] | off");
            return;
        }
        clamp(lag,     0, 100000);   // two-sided: lag*2 in the print must not overflow
        clamp(loss,    0.f, 100.f);
        clamp(reorder, 0.f, 100.f);
        clamp(rtime,   0, 10000);

        bool ok = true;
        ok &= utils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send, lag);
        ok &= utils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv, lag);
        ok &= utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send, loss);
        ok &= utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Recv, loss);
        ok &= utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketReorder_Send, reorder);
        ok &= utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketReorder_Recv, reorder);
        ok &= utils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketReorder_Time, rtime);
        if (!ok)
            Msg("![xrRazom][netsim] transport rejected one or more values (older Steam client?)");
    }

    // Read back, never echoed: in Steam mode the installed client may silently
    // ignore a knob.
    const int   lag_ms  = netsim_read_i32(utils, k_ESteamNetworkingConfig_FakePacketLag_Send);
    const float loss_p  = netsim_read_float(utils, k_ESteamNetworkingConfig_FakePacketLoss_Send);
    const float reo_p   = netsim_read_float(utils, k_ESteamNetworkingConfig_FakePacketReorder_Send);
    const int   reo_ms  = netsim_read_i32(utils,k_ESteamNetworkingConfig_FakePacketReorder_Time);
    Msg("[xrRazom][netsim] applied: lag=%d ms each way (RTT +%d ms), loss=%.1f%%, reorder=%.1f%% (+%d ms) — this process only (-1 = not reported)",
        lag_ms, lag_ms >= 0 ? lag_ms * 2 : -1, loss_p, reo_p, reo_ms);
}
