#if defined(USE_DX11)
#pragma push_macro("NTDDI_VERSION")
#undef NTDDI_VERSION
#define NTDDI_VERSION NTDDI_WIN8
#include <dcomp.h>
#pragma pop_macro("NTDDI_VERSION")
#include <wrl/client.h>


namespace
{
using Microsoft::WRL::ComPtr;

// DWM evaluates the animation even while level loading holds the game thread.
// Only this thread touches the VFS and the immediate D3D context.
class LoadingComposition
{
    ComPtr<IDCompositionDevice> device;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> root;
    bool attempted = false;
    UINT width = 0, height = 0;
    LONG clientWidth = 0, clientHeight = 0;

    bool layer(LPCSTR name, float x, float y, float w, float h, float travel)
    {
        string_path path;
        xr_sprintf(path, "ui\\nomads_load\\%s.dds", name);
        IReader* file = FS.r_open("$game_textures$", path);
        if (!file) return false;
        const auto data = static_cast<const u8*>(file->pointer());
        auto field=[&](int pos){ u32 value; memcpy(&value,data+pos,4); return value; };
        if (file->length() < 128 || memcmp(data, "DDS ", 4) ||
            field(4)!=124 || field(84)!=0 || field(88)!=32 ||
            field(92)!=0xff0000 || field(96)!=0xff00 || field(100)!=255 || field(104)!=0xff000000)
        {
            FS.r_close(file);
            return false;
        }
        const UINT cols=field(16), rows=field(12);
        if (!cols || !rows || cols>4096 || rows>4096 || file->length()<128+cols*rows*4)
        {
            FS.r_close(file);
            return false;
        }
        // Premultiply BGRA and fade into the original render above the tip.
        xr_vector<u8> pixels(cols*rows*4);
        for (UINT row=0; row<rows; ++row)
        {
            const float screenY=(y+h*row/rows)/height;
            // Keep the image opaque until it has faded to black. Otherwise the
            // game and compositor show two different phases of the same artwork.
            float fade=(0.80f-screenY)*50.f;
            float light=(0.775f-screenY)*9.f;
            clamp(light,0.f,1.f);
            clamp(fade,0.f,1.f);
            const u8* src=data+128+row*cols*4;
            u8* dst=pixels.data()+row*cols*4;
            for (UINT i=0; i<cols; ++i,src+=4,dst+=4)
            {
                const unsigned a=unsigned(src[3]*fade+0.5f);
                dst[3]=u8(a);
                for (int c=0; c<3; ++c) dst[c]=u8(src[c]*a*(light/255.f)+0.5f);
            }
        }
        FS.r_close(file);
        ComPtr<IDCompositionSurface> surface;
        if (FAILED(device->CreateSurface(cols,rows,DXGI_FORMAT_B8G8R8A8_UNORM,
            DXGI_ALPHA_MODE_PREMULTIPLIED,&surface))) return false;
        ComPtr<IDXGISurface> dxgi;
        POINT offset{};
        if (FAILED(surface->BeginDraw(nullptr,IID_PPV_ARGS(&dxgi),&offset))) return false;
        ComPtr<ID3D11Texture2D> tex;
        const HRESULT hr=dxgi.As(&tex);
        if (SUCCEEDED(hr))
        {
            D3D11_BOX box={UINT(offset.x),UINT(offset.y),0,UINT(offset.x)+cols,UINT(offset.y)+rows,1};
            HW.pContext->UpdateSubresource(tex.Get(),0,&box,pixels.data(),cols*4,0);
        }
        tex.Reset();
        dxgi.Reset();
        if (FAILED(surface->EndDraw()) || FAILED(hr)) return false;
        ComPtr<IDCompositionVisual> visual;
        D2D_MATRIX_3X2_F scale={w/cols,0,0,h/rows,0,0};
        if (FAILED(device->CreateVisual(&visual)) || FAILED(visual->SetContent(surface.Get())) ||
            FAILED(visual->SetTransform(scale)) || FAILED(visual->SetOffsetY(y))) return false;
        if (travel)
        {
            ComPtr<IDCompositionAnimation> motion;
            if (FAILED(device->CreateAnimation(&motion))) return false;
            // Two smooth half-periods, in seconds.
            const double half=18.0;
            const float a=6.f*travel/float(half*half), b=4.f*travel/float(half*half*half);
            if (FAILED(motion->AddCubic(0,x+travel,0,-a,b)) ||
                FAILED(motion->AddCubic(half,x-travel,0,a,-b)) ||
                FAILED(motion->AddRepeat(2*half,2*half)) ||
                FAILED(visual->SetOffsetX(motion.Get()))) return false;
        }
        else if (FAILED(visual->SetOffsetX(x))) return false;
        return SUCCEEDED(root->AddVisual(visual.Get(),FALSE,nullptr));
    }

public:
    void stop()
    {
        if (target && device)
        {
            // Commit is asynchronous. Keep the target alive until DWM consumes the detach.
            HRESULT hr = target->SetRoot(nullptr);
            if (SUCCEEDED(hr)) hr = device->Commit();
            if (SUCCEEDED(hr)) hr = device->WaitForCommitCompletion();
            if (FAILED(hr)) Msg("! [Nomads] loading composition detach failed: 0x%08X", unsigned(hr));
            else Msg("* [Nomads] loading composition detached");
        }
        root.Reset();
        target.Reset();
        device.Reset();
        attempted=false;
    }

    void begin(float w,float h,float sw,float sh,float x,float y,float scale)
    {
        RECT client{};
        if (!Device.m_hWnd || !GetClientRect(Device.m_hWnd,&client) || !client.right || !client.bottom)
            return;
        if (attempted)
        {
            if (width!=Device.dwWidth || height!=Device.dwHeight ||
                clientWidth!=client.right || clientHeight!=client.bottom) stop();
            else return;
        }
        attempted=true;
        width=Device.dwWidth;
        height=Device.dwHeight;
        clientWidth=client.right;
        clientHeight=client.bottom;
        BOOL exclusive=FALSE;
        if (!width || !height || !Device.m_hWnd || ps_r4_hdr10_on ||
            FAILED(HW.m_pSwapChain->GetFullscreenState(&exclusive,nullptr)) || exclusive) return;
        static HMODULE dll=LoadLibraryExW(L"dcomp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        static auto create=dll ? reinterpret_cast<decltype(&DCompositionCreateDevice)>(
            GetProcAddress(dll,"DCompositionCreateDevice")) : nullptr;
        if (!create) return;
        ComPtr<IDXGIDevice> gpu;
        // The swap chain stretches to the window in borderless mode. DWM uses physical pixels.
        const D2D_MATRIX_3X2_F toClient={float(clientWidth)/w,0,0,float(clientHeight)/h,0,0};
        const float gh=h*0.7f;
        if (FAILED(HW.pDevice->QueryInterface(IID_PPV_ARGS(&gpu))) ||
            FAILED(create(gpu.Get(),IID_PPV_ARGS(&device))) ||
            FAILED(device->CreateTargetForHwnd(Device.m_hWnd,TRUE,&target)) ||
            FAILED(device->CreateVisual(&root)) ||
            FAILED(root->SetTransform(toClient)) ||
            !layer("sky",x-sw*.01f,y-sh*.01f,sw*1.02f,sh*1.02f,w*.0055f) ||
            !layer("scouts",w*.65f-gh*.75f,h*.24f,gh*1.5f,gh,w*.0143f) ||
            !layer("grass",-w*.125f,h*.4444f,w*1.25f,h*.5556f,w*.030f) ||
            !layer("near",-w*.125f,0,w*1.25f,h,w*.052f) ||
            !layer("shade",0,0,w,h,0) ||
            !layer("logo",w*.05f,h*.07f,304*scale,139*scale,0) ||
            FAILED(target->SetRoot(root.Get())) || FAILED(device->Commit()))
        {
            stop();
            attempted=true;
            Msg("! [Nomads] loading composition unavailable, using game renderer");
            return;
        }
        Msg("* [Nomads] loading composition active");
    }
};
LoadingComposition loadingComposition;
}
#endif
