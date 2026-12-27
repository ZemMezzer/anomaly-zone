// Chromium runs only in the dedicated helper. The game uploads CPU frames.
#include "../../WebUI/Channel.h"
namespace webui {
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
    FS.update_path(root, "$game_config$", "webui\\");
    auto* files = FS.file_list_open(root, FS_ListFiles);
    if (!files) return true; // Built-in demo for the standalone benchmark.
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
    swprintf_s(name,L"Local\\NomadsUI_%lu_%llu",GetCurrentProcessId(),GetTickCount64());
    mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Channel),name);
    if (!mapping || GetLastError()==ERROR_ALREADY_EXISTS) return false;
    channel=static_cast<Channel*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
    if (!channel) return false;
    channel->benchmark = strstr(Core.Params,"-webui_bench") != nullptr;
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
    if (channel->assetBytes)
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
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(HW.pDevice->CreateTexture2D(&desc, nullptr, &gpu))) return false;
        view = dxRenderDeviceRender::Instance().Resources->_CreateTexture("$user$nomads_web");
        view->surface_set(gpu);
    }
    if (uploaded != channel->frame && !InterlockedCompareExchange(&channel->lock, 1, 0))
    {
        HW.pContext->UpdateSubresource(gpu, 0, nullptr, channel->bgra, width * 4, 0);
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
    attempted=false;
}
}
