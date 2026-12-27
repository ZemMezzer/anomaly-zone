#pragma once
#include <d3d11_1.h>
#include <wrl/client.h>

// Only the intermediary belongs to both processes. CEF recycles the source
// handle immediately after OnAcceleratedPaint.
class GpuFrames {
    Microsoft::WRL::ComPtr<ID3D11Device1> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> output;
    Microsoft::WRL::ComPtr<IDXGIKeyedMutex> mutex;
public:
    HRESULT paint(webui::Channel* data, HANDLE handle) {
        if (!device) {
            Microsoft::WRL::ComPtr<ID3D11Device> base;
            HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&base,nullptr,&context);
            if (FAILED(hr) || FAILED(base.As(&device))) return E_FAIL;
        }
        Microsoft::WRL::ComPtr<ID3D11Texture2D> input;
        HRESULT hr=device->OpenSharedResource1(handle,IID_PPV_ARGS(input.GetAddressOf()));
        if (FAILED(hr)) return hr;
        D3D11_TEXTURE2D_DESC desc;
        input->GetDesc(&desc);
        if (desc.Width!=webui::width || desc.Height!=webui::height || desc.ArraySize!=1 ||
            desc.MipLevels!=1 || desc.SampleDesc.Count!=1) return E_FAIL;
        if (!output) {
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            desc.MiscFlags=D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            desc.Usage=D3D11_USAGE_DEFAULT;
            desc.CPUAccessFlags=0;
            Microsoft::WRL::ComPtr<IDXGIResource> resource;
            HANDLE shared=nullptr;
            if (FAILED(device->CreateTexture2D(&desc,nullptr,&output)) ||
                FAILED(output.As(&resource)) || FAILED(output.As(&mutex)) ||
                FAILED(resource->GetSharedHandle(&shared))) return E_FAIL;
            data->texture=(UINT_PTR)shared;
        }
        hr=mutex->AcquireSync(0,0);
        if (hr==WAIT_TIMEOUT) return S_FALSE;
        if (hr!=S_OK) return E_FAIL;
        context->CopyResource(output.Get(),input.Get());
        context->Flush();
        if (FAILED(mutex->ReleaseSync(1))) return E_FAIL;
        InterlockedIncrement(&data->frame);
        return S_OK;
    }
};
