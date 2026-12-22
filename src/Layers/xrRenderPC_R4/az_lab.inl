#include "../../xrSound/Sound.h"
// Menu backdrop. Only the visible static batches, no CLevel or ALife.
namespace
{
struct LabBatch
{
    ref_shader material;
    xr_vector<FVF::LIT> vertices;
};
struct LabRoom : public pureAppEnd
{
    ref_geom geometry;
    xr_vector<LabBatch> batches;
    ref_sound squeak[2];
    u32 start = 0, nextSound = 0;
    void _BCL OnAppEnd() override
    {
        for (auto& sound : squeak)
            if (sound._handle()) { sound.stop(); sound.destroy(); }
    }
    ~LabRoom() { Device.seqAppEnd.Remove(this); }
    LabRoom()
    {
        Device.seqAppEnd.Add(this);
        IReader* file = FS.r_open("$game_data$", "x8.room");
        if (!file) return;
        geometry.create(FVF::F_LIT, RCache.Vertex.Buffer(), 0);
        while (file->elapsed() > 0)
        {
            shared_str name;
            file->r_stringZ(name);
            u32 count = file->r_u32();
            if (!count || count % 3 || count > 3000000 || count > file->elapsed()/sizeof(FVF::LIT)) break;
            batches.emplace_back();
            auto& batch = batches.back();
            batch.vertices.resize(count);
            file->r(batch.vertices.data(), count*sizeof(FVF::LIT));
            batch.material.create("az_lab", name.c_str());
        }
        FS.r_close(file);
        squeak[0].create("interface\\x8_lamp_1", st_Effect, sg_SourceType);
        squeak[1].create("interface\\x8_lamp_2", st_Effect, sg_SourceType);
        start = Device.dwTimeContinual;
        Msg("[X8] loaded %u batches", (u32)batches.size());
    }
    void draw()
    {
        const u32 elapsed = Device.dwTimeContinual-start;
        if (elapsed >= nextSound*2150+620)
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
            RCache.set_c("az_view", elapsed*.001f, float(Device.dwHeight)/Device.dwWidth, 0.f, 0.f);
            for (u32 i=0; i<batch.vertices.size();)
            {
                const u32 count = _min(12000u, (u32)batch.vertices.size()-i);
                u32 offset;
                auto dst = RCache.Vertex.Lock(count, sizeof(FVF::LIT), offset);
                CopyMemory(dst, batch.vertices.data()+i, count*sizeof(FVF::LIT));
                RCache.Vertex.Unlock(count, sizeof(FVF::LIT));
                RCache.Render(D3DPT_TRIANGLELIST,offset,count/3);
                i+=count;
            }
        }
        RCache.set_CullMode(CULL_CCW);
    }
};
// The main viewport's pre-HUD quarter-resolution blur survives while the menu
// skips world rendering. Never read Generic_0 here: it holds the menu itself.
struct PauseBackdrop
{
    ref_shader shader;
    ref_geom quad;
    PauseBackdrop()
    {
        shader.create("az_pause", r2_RT_blur_4);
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
PauseBackdrop* pauseBackdrop = nullptr;
LabRoom* labRoom = nullptr;
void drawMenuBackground()
{
    static const bool available = !!FS.exist("$game_data$", "x8.room");
    if (!available) return;
    if (g_pGameLevel)
    {
        if (!g_pGamePersistent || !g_pGamePersistent->m_pMainMenu ||
            !g_pGamePersistent->m_pMainMenu->CanSkipSceneRendering()) return;
        if (!pauseBackdrop) pauseBackdrop=xr_new<PauseBackdrop>();
        pauseBackdrop->draw();
    }
    else
    {
        if (!labRoom) labRoom=xr_new<LabRoom>();
        labRoom->draw();
    }
}
}
void releaseLabRoom() { xr_delete(labRoom); xr_delete(pauseBackdrop); }
