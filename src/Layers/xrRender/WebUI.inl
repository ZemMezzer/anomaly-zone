// Included by dxUIRender.cpp. The optional helper owns Chromium, not the game.
#include "../../WebUI/Channel.h"
namespace webui {
static Channel* channel;
static HANDLE mapping, process;
static bool attempted, forceCpu;

static void shutdown();
Channel* connection() { return channel; }
#ifdef USE_DX11
static ref_texture view;
static ID3D11Texture2D* gpu;
static LONG uploaded;
static IDXGIKeyedMutex* mutex;
static ID3D11Texture2D* shared;
static ULONGLONG started;
static ULONGLONG sample;
static unsigned samples, frames;
static LONG lastFrame;
static void measure()
{
    if (!channel->benchmark) return;
    const auto now = GetTickCount64();
    if (!sample) { sample = now; lastFrame = uploaded; return; }
    ++frames;
    if (now - sample < 2000) return;
    Msg("* WebUI FPS %s sample=%u fps=%.2f page=%.2f", shared ? "GPU" : "CPU",
        ++samples, frames*1000.0/(now-sample), (uploaded-lastFrame)*1000.0/(now-sample));
    frames=0; sample=now; lastFrame=uploaded;
}

static bool start()
{
    attempted = true;
    wchar_t path[MAX_PATH], name[96], cmd[2 * MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH || !wcsrchr(path, L'\\')) return false;
    wcsrchr(path, L'\\')[1] = 0;
    if (wcslen(path) + 32 >= MAX_PATH) return false;
    wcscat_s(path, L"webui\\NomadsWeb.exe");
    swprintf_s(name, L"Local\\NomadsUI_%lu_%llu", GetCurrentProcessId(), GetTickCount64());
    mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Channel), name);
    if (!mapping || GetLastError() == ERROR_ALREADY_EXISTS) return false;
    channel = (Channel*)MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Channel));
    if (!channel) return false;
    channel->accelerated = !forceCpu && !strstr(Core.Params,"-webui_cpu");
    channel->benchmark = strstr(Core.Params,"-webui_bench") != nullptr;
    string_path file;
    FS.update_path(file,"$game_config$","webui\\index.html");
    if (FS.exist(file))
    {
        IReader* reader = FS.r_open(file);
        if (reader)
        {
            if (reader->length() && reader->length() <= maxPage)
            {
                channel->pageSize = (LONG)reader->length();
                reader->r(channel->html,channel->pageSize);
                Msg("* WebUI: VFS page %ld bytes",channel->pageSize);
            }
            FS.r_close(reader);
        }
    }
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
    if (channel->pageSize)
    {
        readAtlas("ui\\zone_desktop.dds",channel->desktop);
        readAtlas("ui\\zos_web.dds",channel->browserIcon);
        readAtlas("ui\\zonehunt.dds",channel->hunt);
    }
    started=GetTickCount64();
    swprintf_s(cmd, L"\"%s\" %s %lu", path, name, GetCurrentProcessId());
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(path, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    {
        Msg("! WebUI: cannot launch helper (%lu)", GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    process = pi.hProcess;
    Msg("* WebUI: helper pid %lu", pi.dwProcessId);
    return true;
}
#endif
bool render()
{
#ifdef USE_DX11
    if (!attempted && !start()) return false;
    if (!process) return false;
    bool exited = WaitForSingleObject(process,0) != WAIT_TIMEOUT;
    if (channel->accelerated && (exited || channel->failed || (!uploaded && GetTickCount64()-started>8000)))
    {
        Msg("! WebUI: retrying with CPU frames");
        shutdown();
        forceCpu=true;
        return false;
    }
    if (exited) return false;
    InterlockedExchange(&channel->visible, 1);
    if (!channel->frame) return false;
    if (channel->accelerated && !shared)
    {
        if (FAILED(HW.pDevice->OpenSharedResource((HANDLE)(UINT_PTR)channel->texture, IID_PPV_ARGS(&shared))) ||
            FAILED(shared->QueryInterface(IID_PPV_ARGS(&mutex))))
        {
            InterlockedExchange(&channel->failed,1);
            return false;
        }
    }
    if (!gpu)
    {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        if (shared)
        {
            D3D11_TEXTURE2D_DESC source;
            shared->GetDesc(&source);
            desc.Format=source.Format;
        }
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(HW.pDevice->CreateTexture2D(&desc, nullptr, &gpu))) return false;
        view = dxRenderDeviceRender::Instance().Resources->_CreateTexture("$user$nomads_web");
        view->surface_set(gpu);
    }
    if (shared)
    {
        if (mutex->AcquireSync(1,0)==S_OK)
        {
            HW.pContext->CopyResource(gpu,shared);
            if (!uploaded) Msg("* WebUI: DX11 shared texture active");
            ++uploaded;
            if (FAILED(mutex->ReleaseSync(0))) InterlockedExchange(&channel->failed,1);
        }
    }
    else if (uploaded != channel->frame && !InterlockedCompareExchange(&channel->lock, 1, 0))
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
    if (mutex) { mutex->Release(); mutex=nullptr; }
    if (shared) { shared->Release(); shared=nullptr; }
    sample=0; frames=0; samples=0;
    uploaded = 0;
#endif
    if (channel) { InterlockedExchange(&channel->stop, 1); UnmapViewOfFile(channel); channel = nullptr; }
    if (mapping) { CloseHandle(mapping); mapping = nullptr; }
    if (process) { CloseHandle(process); process = nullptr; }
    attempted = false;
}
}
