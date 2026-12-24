// Offline DX11 icon pass. No swap chain, level, simulation or game renderer state.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxsdk/d3dx11.h>
#include <wrl/client.h>
#include "Fmesh.h"

namespace NomadsIcons
{
using Microsoft::WRL::ComPtr;
struct Reader
{
    IReader* p;
    explicit Reader(IReader* r) : p(r) {}
    Reader(const Reader&) = delete;
    ~Reader() { if (p) FS.r_close(p); }
    IReader* operator->() const { return p; }
};

struct Vertex { Fvector p, n; float u, v; };
struct Part
{
    xr_vector<Vertex> vertices;
    xr_vector<u16> indices;
    ComPtr<ID3D11ShaderResourceView> albedo;
};
struct View
{
    Fvector x,y,z;
    View(float yaw, float pitch, float roll)
    {
        float a=deg2rad(yaw), b=deg2rad(pitch), c=deg2rad(roll);
        z.set(sinf(a)*cosf(b),sinf(b),cosf(a)*cosf(b));
        Fvector right, up;
        right.set(cosf(a),0,-sinf(a));
        up.crossproduct(z,right);
        x.mul(right,cosf(c)).mad(up,sinf(c));
        y.crossproduct(z,x);
    }
    Fvector project(const Fvector& p) const
    {
        Fvector result;
        return result.set(x.dotproduct(p),y.dotproduct(p),z.dotproduct(p));
    }
};

static const char shader[] = R"hlsl(
struct V { float4 p:SV_POSITION; float3 n:NORMAL; float2 uv:TEXCOORD0; };
V vs(float3 p:POSITION,float3 n:NORMAL,float2 uv:TEXCOORD0) {
    V o; o.p=float4(p,1); o.n=n; o.uv=uv; return o;
}
Texture2D diffuse:register(t0);
SamplerState texSampler:register(s0);
float4 ps(V i):SV_TARGET {
    // The hood atlas paints skin into the eye and mouth openings.
    // Sample the cloth normally but shade these cutouts as an empty interior.
    bool hood=i.uv.x>31;
    float3 albedo=diffuse.Sample(texSampler,i.uv-(hood ? float2(32,0) : float2(0,0))).rgb;
    float cutout=hood ? smoothstep(.045,.105,albedo.r-min(albedo.g,albedo.b)) : 0;
    float3 n=normalize(i.n);
    float3 key=normalize(float3(-.52,.73,.59));
    float3 rim=normalize(float3(.6,.5,-.58));
    float l=saturate(dot(n,key));
    float r=saturate(dot(n,rim));
    float3 light=float3(.54,.56,.59)+l*float3(1.24,1.14,1.02)+r*float3(.57,.67,.82);
    float spec=pow(saturate(dot(n,normalize(key+float3(0,0,1)))),28)*.044;
    float3 color=pow(max(albedo,0),2.02)*light+spec+.115*r*r+.022*l*l+.006*saturate(n.z);
    return float4(lerp(pow(saturate(color),1.0/2.2),float3(.048,.044,.042),cutout),1);
}
)hlsl";

struct Studio
{
    bool ddsOnly=false;
    // Bounded hot set for adjacent variants of a weapon or outfit.
    xr_map<xr_string,ComPtr<ID3D11ShaderResourceView>> textures;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    bool init()
    {
        D3D_FEATURE_LEVEL fl=D3D_FEATURE_LEVEL_11_0;
        HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&fl,1,
            D3D11_SDK_VERSION,&dev,nullptr,&ctx);
        if (FAILED(hr) && FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&fl,1,
            D3D11_SDK_VERSION,&dev,nullptr,&ctx))) return false;
        ComPtr<ID3DBlob> vs,ps,err;
        auto compile=[&](const char* entry,const char* profile,ID3DBlob** code)
        {
            HRESULT result=D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,entry,profile,0,0,code,err.ReleaseAndGetAddressOf());
            if (FAILED(result) && err) Msg("! icons: %s",(char*)err->GetBufferPointer());
            return SUCCEEDED(result);
        };
        if (!compile("vs","vs_5_0",&vs) || !compile("ps","ps_5_0",&ps)) return false;
        D3D11_INPUT_ELEMENT_DESC attrs[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
        ComPtr<ID3D11InputLayout> layout;
        ComPtr<ID3D11VertexShader> vertex;
        ComPtr<ID3D11PixelShader> pixel;
        if (FAILED(dev->CreateInputLayout(attrs,3,vs->GetBufferPointer(),vs->GetBufferSize(),&layout)) ||
            FAILED(dev->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertex)) ||
            FAILED(dev->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixel))) return false;
        D3D11_RASTERIZER_DESC raster={};
        raster.FillMode=D3D11_FILL_SOLID;
        raster.CullMode=D3D11_CULL_NONE;
        raster.DepthClipEnable=TRUE;
        ComPtr<ID3D11RasterizerState> rs;
        D3D11_SAMPLER_DESC sample={};
        sample.Filter=D3D11_FILTER_ANISOTROPIC;
        sample.MaxAnisotropy=8;
        sample.AddressU=sample.AddressV=sample.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        sample.MaxLOD=D3D11_FLOAT32_MAX;
        sample.ComparisonFunc=D3D11_COMPARISON_NEVER;
        ComPtr<ID3D11SamplerState> sampler;
        if (FAILED(dev->CreateRasterizerState(&raster,&rs)) || FAILED(dev->CreateSamplerState(&sample,&sampler))) return false;
        ctx->RSSetState(rs.Get());
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vertex.Get(),nullptr,0);
        ctx->PSSetShader(pixel.Get(),nullptr,0);
        ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
        return true;
    }

    bool headgear=false;
    bool poseOutfit=false;
    // Neutral stalker bind pose. Blend the shoulder rotation into the jacket,
    // keeping the chest and belt stationary. Only affects the export vertices.
    bool ecoSleeve=false;
    void lowerSleeve(Vertex& v)
    {
        const float side=v.p.x<0 ? -1.f : 1.f;
        float x=side*v.p.x;
        if (v.p.y<1.10f || x<=.155f || (x<.33f && v.p.y<1.27f)) return;
        float t=x>.33f ? 1.f : _min(1.f,(x-.155f)/.155f)*_min(1.f,(v.p.y-1.27f)/.115f);
        const float a=t*t*(3.f-2.f*t)*deg2rad(79.f);
        const float c=cosf(a),s=sinf(a);
        x-=.223f;
        float y=v.p.y-(ecoSleeve ? 1.42f : 1.51f);
        v.p.x=side*(.223f+x*c+y*s);
        v.p.y=(ecoSleeve ? 1.42f : 1.51f)+y*c-x*s;
        float nx=v.n.x;
        v.n.x=nx*c+side*v.n.y*s;
        v.n.y=v.n.y*c-side*nx*s;
    }

    xr_vector<u32> hiddenBones;
    int headBone=-1;
    void selectAttachments(IReader& model,LPCSTR key)
    {
        hiddenBones.clear();
        Reader bones(model.open_chunk(OGF_S_BONE_NAMES));
        if (!bones.p || bones->length()<4) return;
        const u32 count=bones->r_u32();
        for (u32 i=0;i<count;++i)
        {
            xr_string name,parent;
            bones->r_stringZ(name);
            bones->r_stringZ(parent);
            if (bones->elapsed()<60) return;
            bones->advance(60);
            if (poseOutfit)
            {
                if (name=="bip01_head") headBone=int(i);
                continue;
            }
            LPCSTR status=nullptr;
            if (name=="wpn_scope") status="scope_status";
            if (name=="wpn_silencer") status="silencer_status";
            if (name=="wpn_launcher") status="grenade_launcher_status";
            if (status && READ_IF_EXISTS(pSettings,r_s32,key,status,0)!=1) hiddenBones.push_back(i);
        }
    }

    bool load(IReader& mesh,const View& view,xr_vector<Part>& parts,Fbox& bounds)
    {
        if (mesh.find_chunk(OGF_CHILDREN))
        {
            Reader children(mesh.open_chunk(OGF_CHILDREN));
            if (!children.p) return false;
            for (u32 i=0;;++i)
            {
                Reader child(children->open_chunk(i));
                if (!child.p) return i>0;
                if (!load(*child.p,view,parts,bounds)) return false;
            }
        }
        Reader v(mesh.open_chunk(OGF_VERTICES)), ix(mesh.open_chunk(OGF_INDICES)), tex(mesh.open_chunk(OGF_TEXTURE));
        if (!v.p || !ix.p || !tex.p || v->length()<8 || ix->length()<4) return false;
        const u32 fmt=v->r_u32(),count=v->r_u32();
        u32 stride=0,offset=0,uv=0;
        switch (fmt)
        {
        case 1: case OGF_VERTEXFORMAT_FVF_1L: stride=60; uv=48; break;
        case 2: case OGF_VERTEXFORMAT_FVF_2L: stride=64; offset=4; uv=56; break;
        case 3: case OGF_VERTEXFORMAT_FVF_3L: stride=70; offset=6; uv=62; break;
        case 4: case OGF_VERTEXFORMAT_FVF_4L: stride=76; offset=8; uv=68; break;
        case 0x112: stride=32; uv=24; break;
        default: Msg("! icons: unknown vertex format %x",fmt); return false;
        }
        if (!count || count>65536 || count*stride!=v->length()-8) return false;
        parts.emplace_back();
        Part& part=parts.back();
        xr_string file;
        tex->r_stringZ(file);
        xr_string material;
        if (!tex->eof()) tex->r_stringZ(material);
        // Projected light cones and glow cards are not part of the pickup.
        if (!stricmp(material.c_str(),"models\\lightplanes")) { parts.pop_back(); return true; }
        const bool hood=headgear && file=="act\\act_face_08";
        const u8* data=(const u8*)v->pointer();
        part.vertices.resize(count);
        for (auto& vert:part.vertices)
        {
            memcpy(&vert.p,data+offset,24);
            memcpy(&vert.u,data+uv,8);
            if (hood)
            {
                vert.u+=32.f;
                if (vert.p.y<1.61f) vert.p.y=1.61f+(vert.p.y-1.61f)*.22f;
            }
            if (poseOutfit) lowerSleeve(vert);
            vert.p=view.project(vert.p);
            vert.n=view.project(vert.n);
            data+=stride;
        }
        u32 n=ix->r_u32(),first=0;
        if (!n || n%3 || n>(ix->length()-4)/2) return false;
        if (mesh.find_chunk(OGF_SWIDATA)>=28)
        {
            mesh.advance(16);
            if (mesh.r_u32())
            {
                first=mesh.r_u32();
                u32 used=3u*mesh.r_u16();
                if (!used || first>n || used>n-first) return false;
                n=used;
            }
        }
        part.indices.resize(n);
        ix->advance(first*2);
        ix->r(part.indices.data(),n*2);
        if (headBone>=0 && stride!=32)
        {
            u32 used=0;
            for (u32 i=0;i<n;i+=3)
            {
                bool head=false;
                for (u32 j=0;j<3;++j)
                {
                    u16 idx=part.indices[i+j];
                    if (idx>=count) return false;
                    const u8* src=(const u8*)v->pointer()+idx*stride;
                    if (stride==60)
                    {
                        u32 bone;
                        memcpy(&bone,src+56,4);
                        if (bone==u32(headBone)) head=true;
                        continue;
                    }
                    float rest=1.f;
                    for (u32 b=0;b<offset/2;++b)
                    {
                        u16 bone;
                        memcpy(&bone,src+b*2,2);
                        float weight=rest;
                        if (b+1<offset/2)
                        {
                            memcpy(&weight,src+offset+48+b*4,4);
                            rest-=weight;
                        }
                        if (bone==headBone && weight>.45f) head=true;
                    }
                }
                if (!head) for (u32 j=0;j<3;++j) part.indices[used++]=part.indices[i+j];
            }
            if (!used) { parts.pop_back(); return true; }
            part.indices.resize(used);
        }
        if (!hiddenBones.empty() && stride==60)
        {
            u32 used=0;
            for (u32 i=0;i<n;i+=3)
            {
                if (part.indices[i]>=count) return false;
                u32 bone;
                memcpy(&bone,(const u8*)v->pointer()+60*part.indices[i]+56,4);
                if (std::find(hiddenBones.begin(),hiddenBones.end(),bone)!=hiddenBones.end()) continue;
                for (u32 j=0;j<3;++j) part.indices[used++]=part.indices[i+j];
            }
            if (!used) { parts.pop_back(); return true; }
            part.indices.resize(used);
        }
        for (u16 j:part.indices) if (j>=count) return false;
        if (headgear && (file=="act\\act_face_08" || file.find("\\gp5a")!=xr_string::npos))
        {
            // The wearable meshes also contain face/neck islands. Only retain
            // the fabric shells on cloth, and the primary UV tile on the GP-5.
            xr_vector<u32> island(count),sizes(count,0);
            for (u32 i=0;i<count;++i) island[i]=i;
            auto root=[&](u32 i) { while (island[i]!=i) i=island[i]; return i; };
            for (u32 i=0;i<n;i+=3)
                for (u32 j=1;j<3;++j) island[root(part.indices[i+j])]=root(part.indices[i]);
            for (u32 i=0;i<count;++i) ++sizes[root(i)];
            u32 used=0;
            for (u32 i=0;i<n;i+=3)
            {
                const u16 idx=part.indices[i];
                if (file=="act\\act_face_08" ? sizes[root(idx)]<100 : part.vertices[idx].v>1.f) continue;
                for (u32 j=0;j<3;++j) part.indices[used++]=part.indices[i+j];
            }
            if (!used) { parts.pop_back(); return true; }
            part.indices.resize(used);
        }
        for (u16 j:part.indices) bounds.modify(part.vertices[j].p);
        if (file.empty()) return false;
        if (file.size()<4 || stricmp(file.c_str()+file.size()-4,".dds")) file+=".dds";
        // Cooling fan uses an animated sequence. Freeze its first frame for stills.
        if (file=="act\\az_cooling.dds") file="act\\az_rotor_00.dds";
        if (!stricmp(file.c_str(),"sap\\sap_fire_loop_00.dds")) file="sap\\fire_loop\\sap_fire_loop_00.dds";
        if (!stricmp(file.c_str(),"wpn\\wpn_pkm_trenoga.dds")) file="wpn\\wpn_pkm_mounted.dds";
        if (!stricmp(file.c_str(),"wpn\\wpn_mp5_sk4.dds")) file="wpn\\wpn_mp5\\wpn_mp5_nimble.dds";
        if (!stricmp(file.c_str(),"wpn\\wpn_xm8\\wpn_ar15.dds")) file="wpn\\wpn_ar15\\wpn_ar15.dds";
        if (!stricmp(file.c_str(),"wpn\\wpn_addons\\wpn_addon_scope_acog_new\\wpn_addon_scope_acog_old.dds")) file="wpn\\wpn_addons\\wpn_addon_scope_acog\\wpn_addon_scope_acog_old.dds";
        if (!stricmp(file.c_str(),"wpn\\wpn_addons\\wpn_addon_scope_eotech_new\\wpn_addon_scope_eotech_old.dds")) file="wpn\\wpn_addons\\wpn_addon_scope_eotech\\wpn_addon_scope_eotech_old.dds";
        const auto found=textures.find(file);
        if (found!=textures.end()) { part.albedo=found->second; return true; }
        Reader image(FS.r_open("$game_textures$",file.c_str()));
        if (!image.p) { Msg("! icons: missing %s",file.c_str()); return false; }
        if (FAILED(D3DX11CreateShaderResourceViewFromMemory(dev.Get(),image->pointer(),image->length(),
            nullptr,nullptr,&part.albedo,nullptr))) return false;
        if (textures.size()>=16) textures.clear();
        textures[file]=part.albedo;
        return true;
    }

    bool buffer(UINT bind,const void* src,UINT bytes,ID3D11Buffer** dst)
    {
        D3D11_BUFFER_DESC desc={};
        desc.ByteWidth=bytes;
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        desc.BindFlags=bind;
        D3D11_SUBRESOURCE_DATA data={src,0,0};
        return SUCCEEDED(dev->CreateBuffer(&desc,&data,dst));
    }

    bool render(LPCSTR key,View view,float bottom=0,float top=0,float width=0,bool fitFrame=false,LPCSTR gear=nullptr)
    {
        if (!pSettings->section_exist(key) || !pSettings->line_exist(key,"visual")) return false;
        // Firearms and attachments use the same profile, including scopes without a wpn_ prefix.
        LPCSTR cls=READ_IF_EXISTS(pSettings,r_string,key,"class","");

        const bool portrait=width>0;
        LPCSTR visual=portrait ? READ_IF_EXISTS(pSettings,r_string,key,"actor_visual","") : pSettings->r_string(key,"visual");
        if (!visual || !*visual) return false;
        xr_string file=visual;
        LPCSTR repair=READ_IF_EXISTS(pSettings,r_string,key,"repair_type","");
        const bool weapon=(cls && !strncmp(cls,"WP_",3)) ||
            (!stricmp(READ_IF_EXISTS(pSettings,r_string,key,"kind",""),"i_quest") &&
             file.find("\\weapons\\wpn_")!=xr_string::npos);
        if (weapon || !stricmp(key,"itm_deployable_mgun") || (repair && !stricmp(repair,"scope")) || pSettings->line_exist(key,"scope_texture") ||
            file.find("\\wpn_upgrade\\")!=xr_string::npos || file.find("\\wpn_addons\\")!=xr_string::npos)
        {
            view=View(-90,0,0);
            // Some loose optics are stored lying on a side in the pickup OGF.
            const auto slash=file.find_last_of("\\/");
            const xr_string stem=file.substr(slash==xr_string::npos ? 0 : slash+1);
            if (stem=="wpn_scope_1p29.ogf" || stem=="wpn_scope_kobra.ogf")
                view=View(-90,90,0);
            else if (stem=="wpn_scope.ogf" || stem=="wpn_scope_pso1.ogf" ||
                     stem=="wpn_scope_pso1m2-01.ogf" || stem=="wpn_scope_ac10632.ogf")
                view=View(-90,-90,0);
        }
        if (gear)
        {
            file="actors\\az_player\\";
            file+=gear;
            file+=".part";
        }
        else if (file.size()<4 || stricmp(file.c_str()+file.size()-4,".ogf")) file+=".ogf";
        if (!stricmp(file.c_str(),"dynamics\\equipments\\item_document_1.ogf")) file="equipments\\item_document_1.ogf";
        Reader model(FS.r_open("$game_meshes$",file.c_str()));
        Fbox box;
        box.invalidate();
        xr_vector<Part> parts;
        if (!model.p) return false;
        hiddenBones.clear();
        headgear=gear!=nullptr;
        poseOutfit=portrait;
        ecoSleeve=file.find("stalker_ecolog_")!=xr_string::npos;
        headBone=-1;
        if (weapon || (portrait && top<1.7f)) selectAttachments(*model.p,key);
        if (gear)
        {
            // Modular headgear stores the children of an OGF directly.
            for (u32 i=0;;++i)
            {
                Reader child(model->open_chunk(i));
                if (!child.p) break;
                if (i==0 && !strcmp(gear,"resp")) continue; // underlying balaclava
                if (!load(*child.p,view,parts,box)) return false;
            }
        }
        else if (!load(*model.p,view,parts,box)) return false;
        if (parts.empty()) return false;
        const int cols=READ_IF_EXISTS(pSettings,r_s32,key,"inv_grid_width",1);
        const int rows=READ_IF_EXISTS(pSettings,r_s32,key,"inv_grid_height",1);
        if (cols<1 || rows<1 || cols>16 || rows>16) return false;
        // Per-cell resolution is a multiple of 50 for the inventory downsampler.
        const UINT cell=_min(12,64/_max(cols,rows))*50;
        const UINT w=cols*cell,h=rows*cell;
        Fvector center,size;
        box.getcenter(center);
        box.getsize(size);
        // Actor portrait in model coordinates. Clip below the belt and above the collar.
        if (portrait)
        {
            Msg("[icons] %s bounds %.3f %.3f %.3f %.3f",file.c_str(),box.min.x,box.max.x,box.min.y,box.max.y);
            center.x=0;
            center.y=(bottom+top)*.5f;
            size.x=width;
            size.y=top-bottom;
        }
        // Keep the helmet and chest at the common portrait scale. Fit wide
        // exoskeleton rails into the lateral margins using only visible vertices.
        if (fitFrame)
        {
            const float half=width*.5f, core=half*.50f;
            float edge=half;
            for (const auto& part:parts)
                for (u16 idx:part.indices)
                {
                    const auto& p=part.vertices[idx].p;
                    if (p.y>=bottom && p.y<=top) edge=_max(edge,fabsf(p.x));
                }
            if (edge>half)
                for (auto& part:parts)
                    for (auto& vert:part.vertices)
                    {
                        float& x=vert.p.x;
                        if (fabsf(x)>core)
                            x=copysignf(core+(fabsf(x)-core)*(half-core)/(edge-core),x);
                    }
        }
        float span=_max(size.x/w,size.y/h);
        if (!(span>0)) return false;
        float scale=1.87f/span;
        D3D11_TEXTURE2D_DESC desc={};
        desc.Width=w; desc.Height=h; desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> color,depth,readback;
        ComPtr<ID3D11RenderTargetView> rt;
        ComPtr<ID3D11DepthStencilView> ds;
        if (FAILED(dev->CreateTexture2D(&desc,nullptr,&color)) ||
            FAILED(dev->CreateRenderTargetView(color.Get(),nullptr,&rt))) return false;
        desc.Format=DXGI_FORMAT_D32_FLOAT;
        desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(dev->CreateTexture2D(&desc,nullptr,&depth)) ||
            FAILED(dev->CreateDepthStencilView(depth.Get(),nullptr,&ds))) return false;
        D3D11_VIEWPORT vp={0,0,float(w),float(h),0,1};
        if (portrait)
        {
            vp.Width=_min(float(w),size.x*scale*.5f);
            vp.Height=_min(float(h),size.y*scale*.5f);
            vp.TopLeftX=(w-vp.Width)*.5f;
            vp.TopLeftY=(h-vp.Height)*.5f;
        }
        ctx->RSSetViewports(1,&vp);
        ctx->OMSetRenderTargets(1,rt.GetAddressOf(),ds.Get());
        const float clear[4]={};
        ctx->ClearRenderTargetView(rt.Get(),clear);
        ctx->ClearDepthStencilView(ds.Get(),D3D11_CLEAR_DEPTH,1.f,0);
        for (auto& part:parts)
        {
            for (auto& vert:part.vertices)
            {
                vert.p.sub(center);
                vert.p.x*=scale/vp.Width;
                vert.p.y*=scale/vp.Height;
                vert.p.z=.5f-.96f*vert.p.z/_max(size.z,1e-6f);
            }
            ComPtr<ID3D11Buffer> vb,ib;
            UINT stride=sizeof(Vertex),offset=0;
            if (!buffer(D3D11_BIND_VERTEX_BUFFER,part.vertices.data(),UINT(stride*part.vertices.size()),&vb) ||
                !buffer(D3D11_BIND_INDEX_BUFFER,part.indices.data(),UINT(2*part.indices.size()),&ib)) return false;
            ctx->IASetVertexBuffers(0,1,vb.GetAddressOf(),&stride,&offset);
            ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R16_UINT,0);
            ctx->PSSetShaderResources(0,1,part.albedo.GetAddressOf());
            ctx->DrawIndexed(UINT(part.indices.size()),0,0);
        }
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        color->GetDesc(&desc);
        desc.Usage=D3D11_USAGE_STAGING;
        desc.BindFlags=0;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if (FAILED(dev->CreateTexture2D(&desc,nullptr,&readback))) return false;
        ctx->CopyResource(readback.Get(),color.Get());
        D3D11_MAPPED_SUBRESOURCE map={};
        if (FAILED(ctx->Map(readback.Get(),0,D3D11_MAP_READ,0,&map))) return false;
        UINT tw=1,th=1;
        while (tw<cols*50u) tw*=2;
        while (th<rows*50u) th*=2;
        xr_vector<u32> pixels(tw*th,0);
        const UINT step=cell/50;
        bool visible=false;
        for (UINT y=0;y<h;y+=step) for (UINT x=0;x<w;x+=step)
        {
            UINT r=0,g=0,b=0,n=0;
            for (UINT j=0;j<step;++j)
            {
                const u8* p=(u8*)map.pData+(y+j)*map.RowPitch+x*4;
                for (UINT i=0;i<step;++i,p+=4)
                    if (p[3]) { r+=p[0];g+=p[1];b+=p[2];++n; }
            }
            if (!n) continue;
            visible=true;
            const UINT alpha=(255*n+step*step/2)/(step*step);
            pixels[(y/step)*tw+x/step]=(alpha<<24)|((r/n)<<16)|((g/n)<<8)|(b/n);
        }
        ctx->Unmap(readback.Get(),0);
        if (!visible) return false;
        xr_string path="icon_render\\";
        path+=key;
        if (!ddsOnly)
        {
            ComPtr<ID3DBlob> png;
            if (FAILED(D3DX11SaveTextureToMemory(ctx.Get(),color.Get(),D3DX11_IFF_PNG,&png,0))) return false;
            IWriter* preview=FS.w_open("$app_data_root$",(path+".png").c_str());
            if (!preview) return false;
            preview->w(png->GetBufferPointer(),u32(png->GetBufferSize()));
            FS.w_close(preview);
        }
        IWriter* out=FS.w_open("$app_data_root$",(path+".dds").c_str());
        if (!out) return false;
        const u32 header[32]={0x20534444,124,0x100f,th,tw,tw*4,0,0,0,0,0,0,0,0,0,0,0,0,0,
            32,0x41,0,32,0xff0000,0xff00,255,0xff000000,0x1000};
        out->w(header,sizeof(header));
        out->w(pixels.data(),UINT(pixels.size()*4));
        FS.w_close(out);
        Msg("[icons] %s %ux%u (%d parts)",key,w,h,int(parts.size()));
        return true;
    }
};

static int run()
{
    if (strstr(GetCommandLineA(),"-icons_catalog"))
    {
        IWriter* out=FS.w_open("$app_data_root$","icon_catalog.tsv");
        if (!out) return 2;
        for (const auto& sect:pSettings->sections())
        {
            const char* k=sect.Name.c_str();
            if (!pSettings->line_exist(k,"inv_name") || !pSettings->line_exist(k,"inv_grid_width")) continue;
            xr_string row=k;
            for (const char* field:{"class","kind","inv_name","visual","inv_grid_width","inv_grid_height","inv_grid_x","inv_grid_y","icons_texture","scope_status","silencer_status","grenade_launcher_status","repair_type","actor_visual","$spawn","inv_weight","cost","scope_texture"})
            {
                const char* v=READ_IF_EXISTS(pSettings,r_string,k,field,"-");
                row+="\t"; row+=v?v:"-";
            }
            out->w_string(row.c_str());
        }
        FS.w_close(out);
        return 0;
    }
    Reader list(FS.r_open("$app_data_root$","icon_render.ltx"));
    if (!list.p) { Msg("! icons: missing icon_render.ltx in appdata"); return 2; }
    Studio studio;
    if (!studio.init()) { Msg("! icons: DX11 initialization failed"); return 2; }
    studio.ddsOnly=strstr(GetCommandLineA(),"-icons_dds")!=nullptr;
    int ok=0,failed=0;
    while (!list->eof())
    {
        xr_string line;
        list->r_string(line);
        const auto comment=line.find(';');
        if (comment!=xr_string::npos) line.resize(comment);
        char key[128]={},extra=0;
        float bottom=0,top=0,width=0;
        float facing=0;
        char mode[16]={};
        int fieldsPortrait=sscanf(line.c_str()," %127[a-zA-Z0-9_.-] %15s %f %f %f %f %c",key,mode,&bottom,&top,&width,&facing,&extra);
        const bool framed=!strcmp(mode,"framed");
        if (framed || !strcmp(mode,"portrait"))
            --fieldsPortrait;
        else
            fieldsPortrait=0;
        if (fieldsPortrait==4 || fieldsPortrait==5)
        {
            if (key[0]!='.' && !strstr(key,"..") && bottom>=0 && bottom<top && top<5 && width>0 && width<5 &&
                (facing==0 || facing==180) && studio.render(key,View(facing,0,0),bottom,top,width,framed)) ++ok;
            else { ++failed; Msg("! icons: failed portrait [%s]",line.c_str()); }
            continue;
        }
        float yaw=26,pitch=28,roll=-12;
        char gear[48]={};
        if (sscanf(line.c_str()," %127[a-zA-Z0-9_.-] gear %47[a-zA-Z0-9_] %f %f %f %c",key,gear,&yaw,&pitch,&roll,&extra)==5)
        {
            if (key[0]!='.' && !strstr(key,"..") && _finite(yaw) && _finite(pitch) && _finite(roll) &&
                studio.render(key,View(yaw,pitch,roll),0,0,0,false,gear)) ++ok;
            else { ++failed; Msg("! icons: failed gear [%s]",line.c_str()); }
            continue;
        }
        const int fields=sscanf(line.c_str()," %127[a-zA-Z0-9_.-] %f %f %f %c",key,&yaw,&pitch,&roll,&extra);
        if (fields<0) continue;
        if ((fields==1 || fields==4) && key[0]!='.' && !strstr(key,"..") && _finite(yaw) && _finite(pitch) && _finite(roll) &&
            studio.render(key,View(yaw,pitch,roll))) ++ok;
        else { ++failed; Msg("! icons: failed line [%s]",line.c_str()); }
    }
    Msg("[icons] saved %d, failed %d",ok,failed);
    return failed || !ok ? 1 : 0;
}
}
