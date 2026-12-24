#include "../xrRenderDX10/dx10BufferUtils.h"
#include "../../xrSound/Sound.h"
// Menu backdrop. Only the visible static batches, no CLevel or ALife.
namespace
{
// Persist the choice through device resets and returns from a level.
struct MenuScene
{
    const char* file;
    u32 id;
};
MenuScene chooseScene()
{
    MenuScene options[] = {{"x8.room",0},{"cnpp.room",1},{"generators.room",2}};
    const char* forced = strstr(Core.Params, "-nomads_scene ");
    if (forced) forced += sizeof("-nomads_scene ") - 1;
    u32 count = 0;
    for (auto scene : options)
    {
        if (!FS.exist("$game_data$", scene.file)) continue;
        if (forced && *forced == '0'+scene.id) return scene;
        if (scene.id == 2) continue; // Generators is preview-only via -nomads_scene 2.
        options[count++] = scene;
    }
    if (!count) return {nullptr,0};
    LARGE_INTEGER timer;
    QueryPerformanceCounter(&timer);
    return options[(timer.LowPart ^ GetCurrentProcessId()) % count];
}
struct LabBatch
{
    ref_shader material;
    u32 first, count;
};
struct LabRoom : public pureAppEnd
{
    ID3DVertexBuffer* buffer = nullptr;
    ref_geom geometry;
    xr_vector<LabBatch> batches;
    ref_sound squeak[2];
    ref_sound wind, rumble, crack, thunder[2];
    bool stationPlaying = false;
    void stopStation()
    {
        if (!stationPlaying) return;
        for (auto* sound : {&wind, &rumble, &crack, &thunder[0], &thunder[1]})
            if (sound->_feedback()) sound->stop();
        stationPlaying = false;
    }
    void updateStation(u32 elapsed)
    {
        if (!stationPlaying)
        {
            for (auto* sound : {&wind, &rumble})
                sound->play(nullptr, sm_2D | sm_Intro | sm_Looped);
            wind.set_volume(.76f);
            rumble.set_volume(.23f);
            stationPlaying = true;
        }
        // Match az_landscape.ps peaks at 4130 and 4750 ms, including sample lead-in.
        const u32 cycle = elapsed / 10500;
        const u32 phase = elapsed % 10500;
        for (u32 i = 0; i < 2; ++i)
        {
            const u32 cue = cycle*2+i;
            const u32 at = i ? 4750 : 4090;
            if (cue < nextSound || phase < at) continue;
            nextSound = cue+1;
            if (phase-at > 250) continue;
            auto& sound = i ? thunder[cycle%2] : crack;
            sound.play(nullptr, sm_2D | sm_Intro);
            sound.set_volume(i ? (cycle%2 ? .31f : .19f) : .10f);
            if (strstr(Core.Params, "-nomads_scene"))
                Msg("[menu] CNPP cue %u at %u ms, emitter %d, wind %d, rumble %d",
                    cue, elapsed, !!sound._feedback(), !!wind._feedback(), !!rumble._feedback());
        }
    }
    u32 start = 0, nextSound = 0;
    void _BCL OnAppEnd() override
    {
        stopStation();
        for (auto* sound : {&wind, &rumble, &crack, &thunder[0], &thunder[1]})
            if (sound->_handle()) sound->destroy();
        for (auto& sound : squeak)
            if (sound._handle()) { sound.stop(); sound.destroy(); }
    }
    ~LabRoom()
    {
        stopStation();
        Device.seqAppEnd.Remove(this);
        geometry.destroy();
        if (buffer)
        {
            HW.stats_manager.decrement_stats_vb(buffer);
            _RELEASE(buffer);
        }
    }
    const u32 sceneId;
    explicit LabRoom(MenuScene scene) : sceneId(scene.id)
    {
        Device.seqAppEnd.Add(this);
        IReader* file = FS.r_open("$game_data$", scene.file);
        if (!file) return;
        xr_vector<FVF::LIT> vertices;
        vertices.reserve(file->length()/sizeof(FVF::LIT));
        while (file->elapsed() > 0)
        {
            shared_str name;
            file->r_stringZ(name);
            u32 count = file->r_u32();
            if (!count || count % 3 || count > 3000000 || count > file->elapsed()/sizeof(FVF::LIT)) break;
            batches.emplace_back();
            auto& batch = batches.back();
            batch.first = u32(vertices.size());
            batch.count = count;
            vertices.resize(vertices.size()+count);
            file->r(vertices.data()+batch.first, count*sizeof(FVF::LIT));
            batch.material.create(sceneId ? "az_landscape" : "az_lab", name.c_str());
        }
        FS.r_close(file);
        if (vertices.empty()) return;
        // Camera drift and weather run in the shader. Upload the scene only once.
        R_CHK(dx10BufferUtils::CreateVertexBuffer(&buffer, vertices.data(), u32(vertices.size()*sizeof(FVF::LIT)), true));
        HW.stats_manager.increment_stats_vb(buffer);
        geometry.create(FVF::F_LIT, buffer, 0);
        if (!sceneId)
        {
            squeak[0].create("interface\\x8_lamp_1", st_Effect, sg_SourceType);
            squeak[1].create("interface\\x8_lamp_2", st_Effect, sg_SourceType);
        }
        else if (sceneId == 1)
        {
            wind.create("ambient\\background\\urban_wind_bak", st_Effect, sg_SourceType);
            rumble.create("ambient\\blowout\\blowout_bkgrnd", st_Effect, sg_SourceType);
            crack.create("nature\\restored\\thunder-3", st_Effect, sg_SourceType);
            thunder[0].create("anomaly\\stancia_thunder", st_Effect, sg_SourceType);
            thunder[1].create("nature\\restored\\thunder-0", st_Effect, sg_SourceType);
        }
        start = Device.dwTimeContinual;
        Msg("[menu] %s loaded %u batches", scene.file, (u32)batches.size());
    }
    void draw()
    {
        if (!buffer) return;
        const u32 elapsed = Device.dwTimeContinual-start;
        if (sceneId == 1) updateStation(elapsed);
        if (!sceneId && elapsed >= nextSound*2150+620)
        {
            const u32 id = (elapsed-620)/2150;
            auto& sound = squeak[id%2];
            sound.play(nullptr, sm_2D | sm_Intro);
            sound.set_volume(id%2 ? .22f : .30f);
            nextSound = id+1;
        }
        HW.pContext->ClearDepthStencilView(HW.pBaseZB, D3D11_CLEAR_DEPTH, 1.f, 0);
        for (auto& batch : batches)
        {
            RCache.set_Shader(batch.material);
            RCache.set_Geometry(geometry);
            RCache.set_CullMode(CULL_NONE);
            RCache.set_c("az_view", elapsed*.001f, float(Device.dwHeight)/Device.dwWidth, float(sceneId), 0.f);
            RCache.Render(D3DPT_TRIANGLELIST, batch.first, batch.count/3);
        }
        RCache.set_CullMode(CULL_CCW);
    }
};
// The main viewport's pre-HUD quarter-resolution blur survives while the menu
// skips world rendering. Never read Generic_0 here: it holds the menu itself.
struct MenuQuad
{
    ref_shader shader;
    ref_geom quad;
    MenuQuad(LPCSTR material, LPCSTR texture)
    {
        shader.create(material, texture);
        quad.create(FVF::F_TL, RCache.Vertex.Buffer(), RCache.QuadIB);
    }
    void draw()
    {
        const float w = float(Device.dwWidth), h = float(Device.dwHeight);
        const u32 white = 0xffffffff;
        RCache.set_Shader(shader);
        RCache.set_Geometry(quad);
        RCache.set_CullMode(CULL_NONE);
        RCache.set_Stencil(FALSE);
        u32 offset;
        auto v = (FVF::TL*)RCache.Vertex.Lock(4,quad.stride(),offset);
        v[0].set(0.f,h,white,0.f,1.f);
        v[1].set(0.f,0.f,white,0.f,0.f);
        v[2].set(w,h,white,1.f,1.f);
        v[3].set(w,0.f,white,1.f,0.f);
        RCache.Vertex.Unlock(4,quad.stride());
        RCache.Render(D3DPT_TRIANGLELIST,offset,0,4,0,2);
        RCache.set_CullMode(CULL_CCW);
    }
};
MenuQuad* menuFocus = nullptr;
MenuQuad* pauseBackdrop = nullptr;
LabRoom* labRoom = nullptr;
void drawMenuBackground()
{
    static const MenuScene scene = chooseScene();
    if (!scene.file) return;
    if (g_pGameLevel)
    {
        if (!g_pGamePersistent || !g_pGamePersistent->m_pMainMenu ||
            !g_pGamePersistent->m_pMainMenu->CanSkipSceneRendering()) return;
        if (!pauseBackdrop) pauseBackdrop=xr_new<MenuQuad>("az_pause", r2_RT_blur_4);
        pauseBackdrop->draw();
    }
    else
    {
        if (!labRoom) labRoom=xr_new<LabRoom>(scene);
        // Generic_1 is free until the menu distortion pass. Composite before drawing UI.
        static const bool labFocus = scene.id == 0 && FS.exist("$game_shaders$", "r3\\az_lab_focus.s") &&
            FS.exist("$game_shaders$", "r3\\az_lab_focus.ps");
        static const bool stationFocus = scene.id == 1 && FS.exist("$game_shaders$", "r3\\az_focus.s") &&
            FS.exist("$game_shaders$", "r3\\az_focus.ps");
        if (labFocus || stationFocus)
        {
            if (!menuFocus) menuFocus = xr_new<MenuQuad>(labFocus ? "az_lab_focus" : "az_focus", r2_RT_generic1);
            auto* output = RCache.get_RT();
            RCache.set_RT(RImplementation.Target->rt_Generic_1->pRT);
            labRoom->draw();
            RCache.set_RT(output);
            menuFocus->draw();
        }
        else labRoom->draw();
    }
}
}
void releaseLabRoom() { xr_delete(menuFocus); xr_delete(labRoom); xr_delete(pauseBackdrop); }
