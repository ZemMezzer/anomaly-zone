#include <windows.h>
#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_parser.h"
#include "Channel.h"
#include "Page.h"

#include "Bridge.h"
#include "AmberAssets.h"

using namespace webui;
class Surface final : public CefClient, public CefRenderHandler, public CefLifeSpanHandler,
                      public CefDisplayHandler, public CefLoadHandler, public CefRequestHandler {
    Bridge bridge;
    CefRefPtr<CefMessageRouterBrowserSide> router;
    std::string allowed;
public:
    Surface(Channel* data,const std::string& url) : bridge(data),allowed(url),data_(data) {
        router=CefMessageRouterBrowserSide::Create(CefMessageRouterConfig());
        router->AddHandler(&bridge,false);
    }
    void poll() { bridge.poll(); }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    bool OnBeforeBrowse(CefRefPtr<CefBrowser> b,CefRefPtr<CefFrame> f,CefRefPtr<CefRequest> req,
                        bool,bool) override {
        if (!f->IsMain() || req->GetURL()!=allowed) return true;
        router->OnBeforeBrowse(b,f);
        return false;
    }
    void OnLoadEnd(CefRefPtr<CefBrowser>,CefRefPtr<CefFrame> f,int) override {
        if (!f->IsMain()) return;
        f->ExecuteJavaScript(R"JS(
            const focusState = () => cefQuery({request:
                document.activeElement.matches('input,textarea,[contenteditable=true]')?'focus':'blur'});
            document.addEventListener('focusin',focusState);
            document.addEventListener('focusout',focusState);
            focusState();
        )JS","",0);
        if (data_->benchmark) f->ExecuteJavaScript(
            "let v=0;setInterval(()=>document.body.style.backgroundPosition=(++v%250)+'px 0',33);"
            "document.body.style.backgroundImage='linear-gradient(95deg,#fff,#bdcfdd,#fff)'","",0);
        InterlockedExchange(&data_->ready,1);
    }
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> b,CefRefPtr<CefFrame> f,
        CefProcessId from,CefRefPtr<CefProcessMessage> m) override {
        return router->OnProcessMessageReceived(b,f,from,m);
    }
    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    void GetViewRect(CefRefPtr<CefBrowser>, CefRect& rect) override {
        rect = CefRect(0,0,width,height);
    }
    void OnPaint(CefRefPtr<CefBrowser>, PaintElementType type, const RectList&,
                 const void* pixels, int w, int h) override {
        if (type != PET_VIEW || w!=width || h!=height) return;
        if (InterlockedCompareExchange(&data_->lock,1,0)) { retry=true; return; }
        memcpy(data_->bgra,pixels,sizeof(data_->bgra));
        InterlockedIncrement(&data_->frame);
        InterlockedExchange(&data_->lock,0);
    }
    void OnTitleChange(CefRefPtr<CefBrowser>, const CefString& title) override {
        if (title=="nomads-click") InterlockedIncrement(&data_->clicks);
    }
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser> b,TerminationStatus status,
                                   int,const CefString&) override {
        router->OnRenderProcessTerminated(b);
        InterlockedExchange(&data_->failed,1);
    }
    void OnBeforeClose(CefRefPtr<CefBrowser> b) override {
        router->OnBeforeClose(b);
        router->RemoveHandler(&bridge);
        closed=true;
    }
    bool closed=false, retry=false;
private:
    Channel* data_;
    IMPLEMENT_REFCOUNTING(Surface);
};

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int) {
    CefMainArgs mainArgs(instance);
    const int result=CefExecuteProcess(mainArgs,new Renderer(),nullptr);
    if (result>=0) return result;
    if (__argc!=4 || wcscmp(__wargv[1],L"--amber-host-v2")) return 2;
    DWORD pid=0;
    unsigned long long stamp=0;
    if (swscanf_s(__wargv[2],L"Local\\NomadsUI_%lu_%llu",&pid,&stamp)!=2 ||
        !pid || pid!=wcstoul(__wargv[3],nullptr,10)) return 2;
    wchar_t name[96], dir[MAX_PATH];
    swprintf_s(name,L"Local\\NomadsUI_%lu_%llu",pid,stamp);
    const DWORD n=GetModuleFileNameW(nullptr,dir,MAX_PATH);
    if (!n || n>=MAX_PATH || !wcsrchr(dir,L'\\')) return 3;
    *wcsrchr(dir,L'\\')=0;
    HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,pid);
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    if (!parent || !mapping) return 3;
    auto data=static_cast<Channel*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
    CloseHandle(mapping);
    if (!data) return 4;
    CefSettings settings;
    CefString(&settings.resources_dir_path)=dir;
    CefString(&settings.locales_dir_path)=std::wstring(dir)+L"\\locales";
    // Only trusted, CSP-restricted game content. No external navigation.
    settings.no_sandbox=true;
    settings.windowless_rendering_enabled=true;
    settings.command_line_args_disabled=true;
    wchar_t temp[MAX_PATH];
    auto len=GetTempPathW(MAX_PATH,temp);
    if (!len || len>=MAX_PATH) return 5;
    std::wstring root=std::wstring(temp)+L"NomadsWebUI-"+std::to_wstring(pid);
    // A recycled PID must not reuse a crashed browser's profile.
    const auto profile=root+L"-"+std::to_wstring(GetTickCount64());
    CefString(&settings.root_cache_path)=profile;
    // Chromium's own log can be empty on startup failure. Keep a separate
    // tiny trace without page content, account IDs or command lines.
    auto stage=[&](const char* event,DWORD code=0) {
        FILE* out=nullptr;
        if (!_wfopen_s(&out,(root+L".startup.log").c_str(),L"a")) {
            fprintf(out,"%llu %s %lu\n",GetTickCount64(),event,code);
            fclose(out);
        }
    };
    stage("helper",GetCurrentProcessId());
    for (auto file : {L"icudtl.dat",L"v8_context_snapshot.bin",L"resources.pak",
                      L"chrome_100_percent.pak",L"chrome_200_percent.pak",L"locales\\en-US.pak"}) {
        WIN32_FILE_ATTRIBUTE_DATA attr{};
        if (!GetFileAttributesExW((std::wstring(dir)+L"\\"+file).c_str(),GetFileExInfoStandard,&attr)
            || (attr.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !(attr.nFileSizeLow || attr.nFileSizeHigh)) {
            stage(CefString(file).ToString().c_str(),ERROR_FILE_NOT_FOUND);
            return ERROR_FILE_NOT_FOUND;
        }
    }
    stage("initializing");
    CefString(&settings.log_file)=root+L".log";
    if (!CefInitialize(mainArgs,settings,new Renderer(),nullptr)) {
        const auto code=CefGetExitCode();
        stage("init-failed",code);
        return code;
    }
    stage("initialized");
    CefWindowInfo window;
    window.SetAsWindowless(nullptr);
    window.shared_texture_enabled=false;
    CefBrowserSettings config;
    config.windowless_frame_rate=30;
    std::string url="https://amber.invalid/index.html";
    if (data->assetBytes) {
        CefRefPtr<AmberAssets> assets=new AmberAssets();
        if (!assets->open(name,data->assetBytes) ||
            !CefRegisterSchemeHandlerFactory("https","amber.invalid",assets)) {
            stage("assets-failed");
            assets=nullptr;
            CefShutdown();
            return 7;
        }
        stage("assets",data->assetBytes);
    } else {
        url="data:text/html;base64,"+CefURIEncode(CefBase64Encode(page,sizeof(page)-1),false).ToString();
    }
    CefRefPtr<Surface> client=new Surface(data,url);
    auto browser=CefBrowserHost::CreateBrowserSync(window,client,url,config,nullptr,nullptr);
    if (!browser) { stage("browser-failed"); CefShutdown(); return 6; }
    stage("browser-created");
    bool painted=false, ready=false;
    auto host=browser->GetHost();
    bool visible=false, down=false;
    DWORD lastClick=0; int lastX=0,lastY=0,clickCount=1;
    while (!client->closed && !data->stop && !data->failed && WaitForSingleObject(parent,0)==WAIT_TIMEOUT) {
        CefDoMessageLoopWork();
        if (client->closed) break;
        client->poll();
        if (!painted && data->frame) { painted=true; stage("paint",data->frame); }
        if (!ready && data->shellReady) { ready=true; stage("desktop-ready"); }
        if (visible!=bool(data->visible)) {
            visible=!visible;
            host->WasHidden(!visible);
            host->SetFocus(visible);
            if (!visible) { host->SendCaptureLostEvent(); down=false; }
        }
        if (client->retry) { client->retry=false; host->Invalidate(PET_VIEW); }
        while (data->tail!=data->head) {
            LONG index=data->tail;
            Input e=data->input[index];
            InterlockedExchange(&data->tail,(index+1)%capacity);
            if (!visible) continue;
            if (e.action==Focus) {
                host->SetFocus(e.x!=0);
                continue;
            }
            if (e.action==KeyDown || e.action==KeyUp || e.action==Character) {
                CefKeyEvent k;
                k.type=e.action==Character ? KEYEVENT_CHAR : e.action==KeyUp ? KEYEVENT_KEYUP : KEYEVENT_RAWKEYDOWN;
                k.windows_key_code=e.x;
                k.native_key_code=e.y;
                k.modifiers=e.delta;
                if (e.action==Character) k.character=k.unmodified_character=(char16_t)e.x;
                host->SendKeyEvent(k);
                continue;
            }
            CefMouseEvent m;
            m.x=e.x; m.y=e.y;
            if (e.action==Down || e.action==Up) down=e.action==Down;
            m.modifiers=down?EVENTFLAG_LEFT_MOUSE_BUTTON:0;
            if (e.action==RightDown || e.action==RightUp)
                host->SendMouseClickEvent(m,MBT_RIGHT,e.action==RightUp,1);
            else if (e.action==Scroll) host->SendMouseWheelEvent(m,0,e.delta);
            else if (e.action==Down || e.action==Up) {
                if (e.action==Down) {
                    DWORD now=GetTickCount();
                    clickCount=lastClick && now-lastClick<=GetDoubleClickTime() && abs(lastX-e.x)<5 && abs(lastY-e.y)<5 ? 2:1;
                    lastClick=clickCount==2?0:now; lastX=e.x; lastY=e.y;
                }
                host->SendMouseClickEvent(m,MBT_LEFT,e.action==Up,clickCount);
            }
            else host->SendMouseMoveEvent(m,e.action==Leave);
        }
        Sleep(visible?5:30);
    }
    if (!client->closed) host->CloseBrowser(true);
    while (!client->closed) { CefDoMessageLoopWork(); Sleep(5); }
    host=nullptr; browser=nullptr; client=nullptr;
    CefShutdown();
    stage("shutdown");
    UnmapViewOfFile(data);
    CloseHandle(parent);
    return 0;
}
