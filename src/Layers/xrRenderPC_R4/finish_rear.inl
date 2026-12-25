// Reflection probe for optical sights. Static level visuals only, no secondary
// game viewport, visibility queries, simulation ticks or recursive HUD draws.
#include "../../xrEngine/fmesh.h"
extern Fmatrix nomadsRearVP;
static void updateRearView(CRenderTarget& rt, const xr_vector<dxRender_Visual*>& objects)
{
    if (!rt.s_rear_static || Device.m_SecondViewport.IsSVPFrame()) return;
    auto& data = *g_pGamePersistent->m_pGShaderConstants;
    const bool active = data.hud_fov_params.z > .5f && data.hud_params.x < .8f && !rt.rear_disabled;
    const FLOAT empty[4] = {};
    if (!active)
    {
        if (!rt.rear_empty)
            HW.pContext->ClearRenderTargetView(rt.rt_rear->pRT, empty);
        rt.rear_empty = true;
        return;
    }
    const u32 now = Device.dwTimeGlobal;
    if (!rt.rear_empty && rt.rear_stamp && now - rt.rear_stamp < 50) return;
    rt.rear_empty = false;
    rt.rear_stamp = now;

    const Fvector& eye = Device.vCameraPosition;
    Fvector back;
    back.invert(Device.vCameraDirection);
    Fmatrix view, projection;
    view.build_camera_dir(eye, back, Device.vCameraTop);
    projection.build_projection(deg2rad(89.f), 144.f / 256.f, .10f, 85.f);
    nomadsRearVP.mul(projection, view);
    CFrustum frustum;
    frustum.CreateFromMatrix(nomadsRearVP, FRUSTUM_P_LRTB | FRUSTUM_P_FAR);

    rt.u_setrt(rt.rt_rear, 0, 0, rt.rt_rear_z->pZRT);
    rt.set_viewport_size(HW.pContext, 256, 144);
    HW.pContext->ClearRenderTargetView(rt.rt_rear->pRT, empty);
    HW.pContext->ClearDepthStencilView(rt.rt_rear_z->pZRT, D3D_CLEAR_DEPTH, 1.f, 0);
    bool trees = false;
    RCache.set_Shader(rt.s_rear_static);
    RCache.set_CullMode(CULL_NONE);
    RCache.set_Stencil(FALSE);
    RCache.set_ColorWriteEnable();
    for (auto* v : objects)
    {
        if (!v) continue;
        const bool tree = v->Type == MT_TREE_ST || v->Type == MT_TREE_PM;
        if (!tree && v->Type != MT_NORMAL && v->Type != MT_PROGRESSIVE) continue;
        auto& s = v->vis.sphere;
        const float distance2 = eye.distance_to_sqr(s.P);
        if (distance2 > (85.f+s.R)*(85.f+s.R) || s.R*s.R < distance2*.00018f ||
            !frustum.testSphere_dirty(s.P,s.R)) continue;
        if (!v->shader || !v->shader->E[0] || v->shader->E[0]->passes.empty()) continue;
        auto& textures = v->shader->E[0]->passes[0]->T;
        if (!textures || textures->empty() || textures->begin()->first != 0) continue;
        if (tree != trees)
        {
            trees = tree;
            RCache.set_Shader(tree ? rt.s_rear_tree : rt.s_rear_static);
            RCache.set_CullMode(CULL_NONE);
        }
        RCache.set_Textures(textures);
        v->Render(0.f);
    }
    RCache.set_CullMode(CULL_CCW);
    rt.set_viewport_size(HW.pContext, Device.dwWidth, Device.dwHeight);
}
