#pragma once
#include "include/wrapper/cef_message_router.h"

class Renderer final : public CefApp, public CefRenderProcessHandler {
    CefRefPtr<CefMessageRouterRendererSide> router;
public:

    void OnBeforeCommandLineProcessing(const CefString&, CefRefPtr<CefCommandLine> options) override {
        // Keep the offscreen surface independent of the game's DX11 device.
        options->AppendSwitch("disable-gpu");
        options->AppendSwitch("disable-breakpad");
        options->AppendSwitch("disable-crash-reporter");
        options->AppendSwitch("disable-background-networking");
    }
    CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override { return this; }
    void OnWebKitInitialized() override {
        router=CefMessageRouterRendererSide::Create(CefMessageRouterConfig());
    }
    void OnContextCreated(CefRefPtr<CefBrowser> b,CefRefPtr<CefFrame> f,CefRefPtr<CefV8Context> ctx) override {
        if (f->IsMain()) router->OnContextCreated(b,f,ctx);
    }
    void OnContextReleased(CefRefPtr<CefBrowser> b,CefRefPtr<CefFrame> f,CefRefPtr<CefV8Context> ctx) override {
        if (f->IsMain()) router->OnContextReleased(b,f,ctx);
    }
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> b,CefRefPtr<CefFrame> f,
        CefProcessId from,CefRefPtr<CefProcessMessage> m) override {
        return router->OnProcessMessageReceived(b,f,from,m);
    }
private:
    IMPLEMENT_REFCOUNTING(Renderer);
};

class Bridge final : public CefMessageRouterBrowserSide::Handler {
    using Callback=CefMessageRouterBrowserSide::Callback;
    webui::Channel* data;
    CefRefPtr<Callback> pending, subscriber;
    int64_t subscription=0;
    LONG delivered=0;
    bool inFlight=false;
    int64_t id=0;
public:
    explicit Bridge(webui::Channel* c):data(c) {}
    bool OnQuery(CefRefPtr<CefBrowser>,CefRefPtr<CefFrame> f,int64_t q,
                 const CefString& request,bool persistent,CefRefPtr<Callback> cb) override {
        if (!f->IsMain() || request.length()>=webui::maxRequest) return false;
        const auto text=request.ToString();
        if (persistent) {
            if (!data->live() || text!="layout:subscribe" || subscriber) return false;
            subscriber=cb;
            subscription=q;
            delivered=0;
            inFlight=false;
            return true;
        }
        if (text=="layout:received" && subscriber) {
            inFlight=false;
            cb->Success("");
        } else if (text=="asset:desktop") cb->Success(data->desktop,sizeof(data->desktop));
        else if (text=="asset:browser") cb->Success(data->browserIcon,sizeof(data->browserIcon));
        else if (text=="asset:hunt") cb->Success(data->hunt,sizeof(data->hunt));
        else if (text=="shell:ready") {
            InterlockedExchange(&data->shellReady,1);
            cb->Success("");
        } else if (text=="focus" || text=="blur") {
            InterlockedExchange(&data->focused,text=="focus");
            cb->Success("");
        } else if (text.size()>=webui::maxRequest || text.find('\0')!=std::string::npos) {
            cb->Failure(400,"Invalid request");
        } else if (data->rpc || pending) {
            cb->Failure(409,"Busy");
        } else {
            pending=cb; id=q;
            strcpy_s(data->request,text.c_str());
            InterlockedExchange(&data->rpc,1);
        }
        return true;
    }
    void OnQueryCanceled(CefRefPtr<CefBrowser>,CefRefPtr<CefFrame>,int64_t q) override {
        if (id==q) pending=nullptr;
        if (subscription==q) subscriber=nullptr;
    }
    void poll() {
        // One page at a time. During expensive DOM work the producer can
        // overwrite the shared snapshot instead of queueing stale pages.
        if (subscriber && !inFlight) {
            auto live=data->live();
            if (live && live->revision!=delivered && !InterlockedCompareExchange(&live->writing,1,0)) {
                CefString packet(live->page);
                delivered=live->revision;
                InterlockedExchange(&live->writing,0);
                inFlight=true;
                subscriber->Success(packet);
            }
        }
        if (data->rpc!=2) return;
        if (pending) {
            if (!data->error && (!strcmp(data->request,"terrain") || !strncmp(data->request,"terrain:",8)) && data->mapBytes>0 && data->mapBytes<=sizeof(data->terrain))
                pending->Success(data->terrain,data->mapBytes);
            else if (data->error) pending->Failure(400,data->reply);
            else pending->Success(data->reply);
            pending=nullptr;
        }
        InterlockedExchange(&data->rpc,0);
    }
};
