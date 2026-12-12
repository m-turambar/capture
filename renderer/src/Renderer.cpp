#include "renderer/Renderer.h"

#include <d3dcompiler.h>
#include <mfapi.h>
#include <mfobjects.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace renderer {

using Microsoft::WRL::ComPtr;

static const char kShader[] = R"(
cbuffer Params : register(b0) { uint mode; uint3 pad; };
Texture2D texA : register(t0);
Texture2D texB : register(t1);
SamplerState samp : register(s0);

struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}

float4 PSMain(VSOut i) : SV_Target {
    if (mode == 0) {
        float y = texA.Sample(samp, i.uv).r;
        float2 uv = texB.Sample(samp, i.uv).rg;
        // BT.601 limited range
        float c = 1.164383 * (y - 16.0 / 255.0);
        float d = uv.x - 0.5;
        float e = uv.y - 0.5;
        float3 rgb = float3(c + 1.596027 * e,
                            c - 0.391762 * d - 0.812968 * e,
                            c + 2.017232 * d);
        return float4(saturate(rgb), 1);
    }
    return float4(texA.Sample(samp, i.uv).rgb, 1);
}
)";

bool Renderer::Initialize(HWND hwnd, UINT width, UINT height) {
    width_ = width ? width : 1;
    height_ = height ? height : 1;

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0,
                                 D3D11_SDK_VERSION, &device_, &fl, &context_)))
        return false;

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(device_.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))))
        return false;

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = width_;
    sd.Height = height_;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    if (FAILED(factory->CreateSwapChainForHwnd(device_.Get(), hwnd, &sd, nullptr, nullptr,
                                               &swapChain_)))
        return false;
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

    return CreateBackBufferView() && CreatePipeline();
}

bool Renderer::CreateBackBufferView() {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
    return SUCCEEDED(device_->CreateRenderTargetView(back.Get(), nullptr, &rtv_));
}

bool Renderer::CreatePipeline() {
    ComPtr<ID3DBlob> vsBlob, psBlob, err;
    if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr, "VSMain",
                          "vs_5_0", 0, 0, &vsBlob, &err)))
        return false;
    if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr, "PSMain",
                          "ps_5_0", 0, 0, &psBlob, &err)))
        return false;
    if (FAILED(device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(),
                                           nullptr, &vs_)) ||
        FAILED(device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(),
                                          nullptr, &ps_)))
        return false;

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(device_->CreateSamplerState(&sd, &sampler_))) return false;

    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = 16;
    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return SUCCEEDED(device_->CreateBuffer(&bd, nullptr, &constants_));
}

void Renderer::Resize(UINT width, UINT height) {
    if (!swapChain_ || width == 0 || height == 0) return;
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    rtv_.Reset();
    if (SUCCEEDED(swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)))
        CreateBackBufferView();
}

bool Renderer::EnsureTextures(const GUID& subtype, UINT w, UINT h) {
    if (texA_ && texW_ == w && texH_ == h && texSubtype_ == subtype) return true;

    texA_.Reset(); texB_.Reset(); srvA_.Reset(); srvB_.Reset();

    auto make = [&](DXGI_FORMAT fmt, UINT tw, UINT th, ComPtr<ID3D11Texture2D>& tex,
                    ComPtr<ID3D11ShaderResourceView>& srv) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = tw; d.Height = th; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = fmt; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        return SUCCEEDED(device_->CreateTexture2D(&d, nullptr, &tex)) &&
               SUCCEEDED(device_->CreateShaderResourceView(tex.Get(), nullptr, &srv));
    };

    bool ok;
    if (subtype == MFVideoFormat_NV12)
        ok = make(DXGI_FORMAT_R8_UNORM, w, h, texA_, srvA_) &&
             make(DXGI_FORMAT_R8G8_UNORM, w / 2, h / 2, texB_, srvB_);
    else
        ok = make(DXGI_FORMAT_B8G8R8A8_UNORM, w, h, texA_, srvA_);

    texW_ = w; texH_ = h; texSubtype_ = subtype;
    return ok;
}

bool Renderer::Upload(IMFSample* sample, const GUID& subtype, UINT w, UINT h) {
    ComPtr<IMFMediaBuffer> buf;
    if (FAILED(sample->ConvertToContiguousBuffer(&buf))) return false;

    BYTE* data = nullptr;
    LONG pitch = 0;
    ComPtr<IMF2DBuffer> buf2d;
    bool locked2d = false;
    DWORD len = 0;
    const bool nv12 = subtype == MFVideoFormat_NV12;

    if (SUCCEEDED(buf.As(&buf2d)) && SUCCEEDED(buf2d->Lock2D(&data, &pitch))) {
        locked2d = true;
    } else {
        DWORD maxLen = 0;
        if (FAILED(buf->Lock(&data, &maxLen, &len))) return false;
        pitch = static_cast<LONG>(w) * (nv12 ? 1 : 4);
    }

    // UpdateSubresource needs a positive pitch; flip bottom-up buffers when needed.
    std::vector<BYTE> flipped;
    const BYTE* src = data;
    UINT srcPitch = static_cast<UINT>(pitch);
    if (pitch < 0) {
        srcPitch = static_cast<UINT>(-pitch);
        const UINT rowBytes = w * (nv12 ? 1 : 4);
        const UINT rows = nv12 ? h * 3 / 2 : h;
        flipped.resize(static_cast<size_t>(srcPitch) * rows);
        for (UINT r = 0; r < rows; ++r)
            memcpy(&flipped[static_cast<size_t>(r) * srcPitch], data + static_cast<LONG>(r) * pitch,
                   rowBytes);
        src = flipped.data();
    }

    if (nv12) {
        context_->UpdateSubresource(texA_.Get(), 0, nullptr, src, srcPitch, 0);
        // UV plane follows the Y plane; the Y plane spans `h` rows of the surface.
        context_->UpdateSubresource(texB_.Get(), 0, nullptr, src + static_cast<size_t>(srcPitch) * h,
                                    srcPitch, 0);
    } else {
        context_->UpdateSubresource(texA_.Get(), 0, nullptr, src, srcPitch, 0);
    }

    if (locked2d) buf2d->Unlock2D(); else buf->Unlock();
    return true;
}

void Renderer::Draw(UINT frameW, UINT frameH) {
    const float black[4] = {0, 0, 0, 1};
    ID3D11RenderTargetView* rtv = rtv_.Get();
    context_->OMSetRenderTargets(1, &rtv, nullptr);
    context_->ClearRenderTargetView(rtv, black);

    if (frameW && frameH) {
        // Letterbox to preserve the aspect ratio.
        float scale = (std::min)(static_cast<float>(width_) / frameW,
                                 static_cast<float>(height_) / frameH);
        float vw = frameW * scale, vh = frameH * scale;
        D3D11_VIEWPORT vp{(width_ - vw) / 2, (height_ - vh) / 2, vw, vh, 0.0f, 1.0f};
        context_->RSSetViewports(1, &vp);

        UINT params[4] = {texSubtype_ == MFVideoFormat_NV12 ? 0u : 1u, 0, 0, 0};
        context_->UpdateSubresource(constants_.Get(), 0, nullptr, params, 0, 0);

        ID3D11Buffer* cb = constants_.Get();
        ID3D11ShaderResourceView* srvs[2] = {srvA_.Get(), srvB_.Get()};
        ID3D11SamplerState* smp = sampler_.Get();
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->IASetInputLayout(nullptr);
        context_->VSSetShader(vs_.Get(), nullptr, 0);
        context_->PSSetShader(ps_.Get(), nullptr, 0);
        context_->PSSetConstantBuffers(0, 1, &cb);
        context_->PSSetShaderResources(0, 2, srvs);
        context_->PSSetSamplers(0, 1, &smp);
        context_->Draw(3, 0);

        ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
        context_->PSSetShaderResources(0, 2, none);
    }
    swapChain_->Present(1, 0);
}

bool Renderer::Render(const capturer::Frame& frame) {
    if (!swapChain_ || !rtv_ || !frame.sample || !frame.type) return false;

    GUID subtype{};
    if (FAILED(frame.type->GetGUID(MF_MT_SUBTYPE, &subtype))) return false;
    if (subtype != MFVideoFormat_NV12 && subtype != MFVideoFormat_RGB32) return false;

    UINT w = frame.width, h = frame.height;
    if (!w || !h || (subtype == MFVideoFormat_NV12 && ((w | h) & 1))) return false;

    if (!EnsureTextures(subtype, w, h) || !Upload(frame.sample.Get(), subtype, w, h)) return false;
    Draw(w, h);
    return true;
}

void Renderer::Clear() {
    if (swapChain_ && rtv_) Draw(0, 0);
}

}  // namespace renderer
