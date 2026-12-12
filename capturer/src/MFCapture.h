#pragma once
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <atomic>
#include <mutex>

#include "capturer/ICapture.h"

namespace capturer {

// Media Foundation capture using an asynchronous IMFSourceReader.
class MFCapture final : public ICapture, public IMFSourceReaderCallback {
public:
    MFCapture();
    ~MFCapture() override;

    bool Start(const std::wstring& deviceId, FrameCallback callback) override;
    void Stop() override;
    bool IsRunning() const override { return running_; }

    // IUnknown (lifetime is owned by the creator, not by COM refcounting)
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override { return ++refCount_; }
    STDMETHODIMP_(ULONG) Release() override { return --refCount_; }

    // IMFSourceReaderCallback
    STDMETHODIMP OnReadSample(HRESULT hrStatus, DWORD streamIndex, DWORD streamFlags,
                              LONGLONG timestamp, IMFSample* sample) override;
    STDMETHODIMP OnEvent(DWORD, IMFMediaEvent*) override { return S_OK; }
    STDMETHODIMP OnFlush(DWORD) override;

private:
    bool CreateSource(const std::wstring& deviceId, Microsoft::WRL::ComPtr<IMFMediaSource>& src);
    bool ConfigureType();
    void Teardown();

    std::atomic<ULONG> refCount_{1};
    std::atomic<bool> running_{false};
    bool mfStarted_ = false;

    std::mutex mutex_;  // guards reader_, callback_, type_
    Microsoft::WRL::ComPtr<IMFMediaSource> source_;
    Microsoft::WRL::ComPtr<IMFSourceReader> reader_;
    Microsoft::WRL::ComPtr<IMFMediaType> type_;
    FrameCallback callback_;
    UINT32 width_ = 0, height_ = 0;

    HANDLE flushEvent_ = nullptr;
};

}  // namespace capturer
