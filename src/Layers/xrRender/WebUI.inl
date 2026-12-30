// Chromium runs only in the dedicated helper. The game uploads CPU frames.
#include "../../WebUI/Channel.h"
#ifdef AMBER_GAME_SURFACE
#ifdef AMBER_EDITOR_SURFACE
namespace editorui {
#else
namespace gameui {
#endif
using webui::Channel;
using webui::capacity;
static webui::Extent targetSize()
{
    if (webui::validExtent(int(Device.dwWidth),int(Device.dwHeight)+1))
        return {int(Device.dwWidth),int(Device.dwHeight)+1};
    return {webui::overlayWidth,webui::overlayHeight+1};
}
constexpr bool overlay=true;
#ifdef AMBER_EDITOR_SURFACE
constexpr auto textureName="$user$editor_ui";
constexpr auto assetRoot="editor\\";
#else
constexpr auto textureName="$user$amber_ui";
constexpr auto assetRoot="amber\\";
#endif
static unsigned presented;
static LARGE_INTEGER clickTime;
static unsigned clickFrame;
unsigned revision() { return presented; }
#else
namespace webui {
constexpr DWORD mappingSize=sizeof(Channel);
constexpr bool overlay=false;
constexpr auto textureName="$user$nomads_web";
constexpr auto assetRoot="webui\\";
#endif
static Channel* channel;
static HANDLE mapping, process;
static bool attempted, retried;

static void shutdown();
Channel* connection() { return channel; }
#ifdef USE_DX11
static ref_texture view;
static ID3D11Texture2D* gpu;
static LONG uploaded;
static ULONGLONG started, sample;
static unsigned samples, frames;
static LONG lastFrame;
static void measure()
{
    if (!channel->benchmark) return;
    const auto now = GetTickCount64();
    if (!sample) { sample = now; lastFrame = uploaded; return; }
    ++frames;
    if (now - sample < 2000) return;
    Msg("* WebUI FPS %s sample=%u fps=%.2f page=%.2f", "CPU",
        ++samples, frames*1000.0/(now-sample), (uploaded-lastFrame)*1000.0/(now-sample));
    frames=0; sample=now; lastFrame=uploaded;
}

// Snapshot the virtual directory once. Chromium never opens arbitrary game files.
// Each entry is a little-endian byte count, NUL-terminated relative path and bytes.
static HANDLE resources;
static bool loadResources(const wchar_t* name)
{
    string_path root;
    FS.update_path(root, "$game_config$", assetRoot);
    auto* files = FS.file_list_open(root, FS_ListFiles);
    if (!files) return !overlay; // Built-in demo for the standalone benchmark.
    struct Asset { const char* path; u32 size; };
    xr_vector<Asset> assets;
    unsigned long long total = 0;
    bool index = false;
    for (auto path : *files)
    {
        if (!*path || strstr(path, "..") || strpbrk(path, ":/") || *path == '\\' ||
            strlen(root) + strlen(path) >= sizeof(string_path)) continue;
        string_path file;
        strconcat(sizeof(file), file, root, path);
        int size = FS.file_length(file);
        if (size <= 0) continue;
        assets.push_back({path, u32(size)});
        total += sizeof(u32) + strlen(path) + 1 + size;
        if (!strcmp(path, "index.html")) index = true;
    }
    bool ok = false;
    if (index && total <= MAXDWORD)
    {
        wchar_t key[128];
        swprintf_s(key,L"%s.assets",name);
        resources = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(total),key);
        if (resources && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            auto* base = static_cast<char*>(MapViewOfFile(resources,FILE_MAP_WRITE,0,0,SIZE_T(total)));
            if (base)
            {
                char* out = base;
                for (const auto& asset : assets)
                {
                    string_path file;
                    strconcat(sizeof(file), file, root, asset.path);
                    IReader* reader = FS.r_open(file);
                    if (!reader) break;
                    if (reader->length() != asset.size) { FS.r_close(reader); break; }
                    memcpy(out, &asset.size, sizeof(asset.size));
                    out += sizeof(asset.size);
                    for (const char* p=asset.path; *p; ++p) *out++ = *p=='\\' ? '/' : *p;
                    *out++ = 0;
                    reader->r(out, asset.size);
                    FS.r_close(reader);
                    out += asset.size;
                }
                ok = SIZE_T(out-base) == total;
                UnmapViewOfFile(base);
            }
        }
    }
    FS.file_list_close(files);
    if (ok) channel->assetBytes = DWORD(total);
    Msg("* AmberUI: %u files, %lu bytes", unsigned(assets.size()), channel->assetBytes);
    return ok;
}

static bool start()
{
    attempted = true;
    wchar_t path[MAX_PATH], name[96], cmd[2 * MAX_PATH];
    const DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if (!n || n>=MAX_PATH || !wcsrchr(path,L'\\')) return false;
    wcsrchr(path,L'\\')[1]=0;
    if (wcslen(path)+_countof(L"webui\\NomadsWeb.exe")>MAX_PATH) return false;
    wchar_t directory[MAX_PATH];
    wcscpy_s(directory,path);
    swprintf_s(path,L"%swebui\\NomadsWeb.exe",directory);
    swprintf_s(name,L"Local\\NomadsUI_%lu_%llu",GetCurrentProcessId(),GetTickCount64()*2+(overlay?1:0));
#ifdef AMBER_GAME_SURFACE
    const auto extent=targetSize();
    const DWORD mappingSize=DWORD(sizeof(Channel)+extent.w*extent.h*4+sizeof(webui::Live));
#endif
    mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,mappingSize,name);
    if (!mapping || GetLastError()==ERROR_ALREADY_EXISTS) return false;
    channel=static_cast<Channel*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,mappingSize));
    if (!channel) return false;
    channel->overlay=overlay;
#ifdef AMBER_GAME_SURFACE
    channel->extent=extent;
    channel->mapBytes=webui::nativeVersion;
    Msg("* AmberUI: native surface %dx%d",extent.w,extent.h-1);
#endif
    channel->benchmark = !overlay && strstr(Core.Params,"-webui_bench") != nullptr;
    if (!loadResources(name)) return false;
    auto readAtlas=[](const char* name, auto& bytes)
    {
        string_path path;
        FS.update_path(path,"$game_textures$",name);
        if (!FS.exist(path)) return;
        IReader* source=FS.r_open(path);
        if (!source) return;
        if (source->length()==sizeof(bytes)) source->r(bytes,sizeof(bytes));
        FS.r_close(source);
    };
    if (!overlay && channel->assetBytes)
    {
        readAtlas("ui\\zone_desktop.dds",channel->desktop);
        readAtlas("ui\\zos_web.dds",channel->browserIcon);
        readAtlas("ui\\zonehunt.dds",channel->hunt);
    }
    started=GetTickCount64();
    swprintf_s(cmd,L"\"%s\" --amber-host-v2 %s %lu",path,name,GetCurrentProcessId());
    STARTUPINFOW si={};
    si.cb=sizeof(si);
    PROCESS_INFORMATION pi={};
    if (!CreateProcessW(path,cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))
    {
        Msg("! WebUI: cannot launch NomadsWeb.exe (%lu)",GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    process=pi.hProcess;
    Msg("* WebUI: NomadsWeb.exe pid %lu",pi.dwProcessId);
    return true;
}
#endif
bool render()
{
#ifdef USE_DX11
#ifdef AMBER_GAME_SURFACE
    const auto target=targetSize();
    if (channel && (channel->pixelWidth()!=target.w || channel->pixelHeight()!=target.h))
        shutdown();
#endif
    if (!attempted && !start())
    {
        shutdown();
        attempted=true;
        return false;
    }
    if (!process) return false;
    const bool exited = WaitForSingleObject(process,0)!=WAIT_TIMEOUT;
    if (exited || channel->failed || (!uploaded && GetTickCount64()-started>15000))
    {
        DWORD code=0;
        GetExitCodeProcess(process,&code);
        Msg("! WebUI: helper exit=%lu failed=%ld ready=%ld frame=%ld retry=%d",
            code,channel->failed,channel->ready,channel->frame,!retried);
        shutdown();
        attempted=retried;
        retried=true;
        return false;
    }
    InterlockedExchange(&channel->visible, 1);
    if (!channel->frame) return false;
    if (!gpu)
    {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = channel->pixelWidth();
        desc.Height = channel->pixelHeight();
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(HW.pDevice->CreateTexture2D(&desc, nullptr, &gpu))) return false;
        view = dxRenderDeviceRender::Instance().Resources->_CreateTexture(textureName);
        view->surface_set(gpu);
    }
    if (uploaded != channel->frame && !InterlockedCompareExchange(&channel->lock, 1, 0))
    {
        auto live=channel->live();
        const UINT pitch=channel->pixelWidth()*4;
        if (live && uploaded && live->right>live->left && live->bottom>live->top &&
            live->left>=0 && live->top>=0 && live->right<=channel->pixelWidth() && live->bottom<=channel->pixelHeight()) {
            const D3D11_BOX box={UINT(live->left),UINT(live->top),0,UINT(live->right),UINT(live->bottom),1};
            HW.pContext->UpdateSubresource(gpu,0,&box,channel->pixels()+box.top*pitch+box.left*4,pitch,0);
        } else HW.pContext->UpdateSubresource(gpu,0,nullptr,channel->pixels(),pitch,0);
        if (live) live->left=live->top=live->right=live->bottom=0;
#ifdef AMBER_GAME_SURFACE
        // The DOM stamps a revision outside the sampled area, in its first pixel.
        memcpy(&presented,channel->pixels(),sizeof(presented));
        presented &= 0xffffff;
#endif
        if (!uploaded) Msg("* WebUI: first HTML frame uploaded");
        uploaded = channel->frame;
        InterlockedExchange(&channel->lock, 0);
    }
    if (uploaded) measure();
    return uploaded != 0;
#else
    return false;
#endif
}
void hide()
{
    if (channel) InterlockedExchange(&channel->visible, 0);
}
void send(int x, int y, int action, int delta)
{
    if (!channel || !channel->visible) return;
    LONG i = channel->head;
    LONG next = (i+1)%capacity;
    if (next == channel->tail) return;
#ifdef AMBER_GAME_SURFACE
    if (action==webui::Up && strstr(Core.Params,"-amber_trace")) {
        QueryPerformanceCounter(&clickTime);
        clickFrame=presented;
    }
#endif
    channel->input[i] = { x,y,action,delta };
    InterlockedExchange(&channel->head, next);
}
static void shutdown()
{
#ifdef USE_DX11
    if (view) { view->surface_set(nullptr); view = nullptr; }
    if (gpu) { gpu->Release(); gpu = nullptr; }
    sample=0; frames=0; samples=0;
    uploaded = 0;
#endif
    if (channel) { InterlockedExchange(&channel->stop,1); UnmapViewOfFile(channel); channel=nullptr; }
    if (resources) { CloseHandle(resources); resources=nullptr; }
    if (mapping) { CloseHandle(mapping); mapping=nullptr; }
    if (process) { CloseHandle(process); process=nullptr; }
#ifdef AMBER_GAME_SURFACE
    presented=0;
#endif
    attempted=false;
}
}

#if defined(AMBER_GAME_SURFACE) && !defined(AMBER_EDITOR_SURFACE)
namespace gameui {
void command(unsigned,int,const char*);
static unsigned serial=0;
static xr_string prior;
static unsigned dispatchAction(const char* payload)
{
    char* end=nullptr;
    unsigned seen=strtoul(payload,&end,10);
    if (seen==serial && *end==':' && !strncmp(prior.c_str(),"page\t",5)) {
        unsigned token=strtoul(end+1,&end,10);
        if (*end==':' && token==strtoul(prior.c_str()+5,nullptr,10)) {
            unsigned action=strtoul(end+1,&end,10);
            if (action<=65535 && (!*end || *end==':'))
                command(token,int(action),*end?end+1:nullptr);
        }
    }
    return seen;
}
// Consume a click before the dialog update, without waiting for the next draw pass.
void pumpAction()
{
    auto c=connection();
    if (!c || c->rpc!=1 || strncmp(c->request,"action:",7)) return;
    c->request[webui::maxRequest-1]=0;
    dispatchAction(c->request+7);
    c->reply[0]=0;
    c->error=0;
    InterlockedExchange(&c->rpc,2);
}
bool present(const char* key,const xr_string& rows,bool resume)
{
    // A precache frame may render the level before the full-screen loading page.
    // Keep the HUD from replacing the pending page between these two passes.
    static u32 loadingFrame = u32(-10);
    if (!strcmp(key,"loading")) loadingFrame = Device.dwFrame;
    else if (!strcmp(key,"hud") && Device.dwFrame-loadingFrame <= 1) return false;
    const bool painted=render();
    auto c=connection();
    if (!c || rows.size()+strlen(key)+32>=webui::maxReply) return false;
    static xr_string screen;
    static unsigned opening=0,continuity=0;
    static bool dialog=false;
    static ULONGLONG changed=0,opened=0;
    const auto now=GetTickCount64();
    if (resume || screen!=key || rows!=prior) {
        if (screen!=key || resume) {
            Msg("* AmberUI: layout %s",key);
            const bool nextDialog=strcmp(key,"loading") && strcmp(key,"hud");
            // Keep painting the last complete dialog until its replacement arrives.
            // Do not carry gameplay, loading or a closed menu across a new session.
            const bool keep=dialog && nextDialog && !resume && painted && revision()>=continuity;
            screen=key;
            opening=serial%0xfffffe+1;
            if (!keep || opening<=serial) continuity=opening;
            dialog=nextDialog;
            opened=now;
        }
        prior=rows;
        serial=serial%0xfffffe+1;
        changed=now;
    }
    auto live=c->live();
    if (live && unsigned(live->revision)!=serial && !InterlockedCompareExchange(&live->writing,1,0)) {
        sprintf_s(live->page,"%u\t%s\n%s",serial,key,prior.c_str());
        InterlockedExchange(&live->revision,serial);
        InterlockedExchange(&live->writing,0);
    }
    if (c->rpc==1) {
        c->request[webui::maxRequest-1]=0;
        c->error=0;
        c->reply[0]=0;
        if (!strncmp(c->request,"action:",7)) {
            dispatchAction(c->request+7);
        } else if (!strncmp(c->request,"layout:",7)) {
            // Older helpers poll and may piggyback a command.
            if (dispatchAction(c->request+7)!=serial)
                sprintf_s(c->reply,"%u\t%s\n%s",serial,key,prior.c_str());
        } else c->error=1;
        InterlockedExchange(&c->rpc,2);
    }
    // Keep the previous HTML frame of this dialog during asynchronous updates.
    const unsigned displayed=revision();
    if (!painted || !c->shellReady || !displayed || displayed>serial) return false;
    if (displayed<opening) {
        const bool keep=displayed>=continuity;
        if (strstr(Core.Params,"-amber_trace"))
            Msg("* AmberUI: transition %s #%u -> #%u keep=%d",key,displayed,opening,int(keep));
        return keep;
    }
    static unsigned held=0;
    if (displayed!=serial) ++held;
    static unsigned logged=0;
    if (logged!=displayed && strstr(Core.Params,"-amber_trace")) {
        Msg("* AmberUI: presented %s #%u in %llu ms held=%u",key,displayed,now-(opened?opened:changed),held);
        if (clickTime.QuadPart && clickFrame!=displayed) {
            LARGE_INTEGER stamp,freq;
            QueryPerformanceCounter(&stamp);
            QueryPerformanceFrequency(&freq);
            const double ms=(stamp.QuadPart-clickTime.QuadPart)*1000.0/freq.QuadPart;
            if (ms<500) Msg("* AmberUI: mouse-up to revision %s %.2f ms",key,ms);
            clickTime.QuadPart=0;
        }
        held=0;
        opened=0;
        logged=displayed;
    }
    return true;
}
}
#endif
