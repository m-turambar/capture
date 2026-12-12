#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include "capturer/Frame.h"

namespace renderer {

// GPU renderer: D3D11 + DXGI flip-model swap chain. Accepts capturer::Frame
// (IMFSample + IMFMediaType). Supports NV12 and RGB32 frames.
// Not thread safe: call all methods from a single (e.g. UI) thread.
class Renderer {
public:
    bool Initialize(HWND hwnd, UINT width, UINT height);
    void Resize(UINT width, UINT height);
    bool Render(const capturer::Frame& frame);
    void Clear();  // presents a black frame

private:
    bool CreatePipeline();
    bool CreateBackBufferView();
    bool EnsureTextures(const GUID& subtype, UINT w, UINT h);
    bool Upload(IMFSample* sample, const GUID& subtype, UINT w, UINT h);
    void Draw(UINT frameW, UINT frameH);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texA_, texB_;  // Y/UV (NV12) or BGRA
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srvA_, srvB_;
    GUID texSubtype_{};
    UINT texW_ = 0, texH_ = 0;

    UINT width_ = 0, height_ = 0;
};

}  // namespace renderer
