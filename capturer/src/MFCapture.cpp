#include "MFCapture.h"

#include <mferror.h>

#include "capturer/CreateCapture.h"

namespace capturer {

using Microsoft::WRL::ComPtr;

std::unique_ptr<ICapture> CreateMFCapture() { return std::make_unique<MFCapture>(); }

MFCapture::MFCapture() { flushEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr); }

MFCapture::~MFCapture() {
    Stop();
    if (flushEvent_) CloseHandle(flushEvent_);
}

STDMETHODIMP MFCapture::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IMFSourceReaderCallback) {
        *ppv = static_cast<IMFSourceReaderCallback*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

bool MFCapture::CreateSource(const std::wstring& deviceId, ComPtr<IMFMediaSource>& src) {
    ComPtr<IMFAttributes> attrs;
    if (FAILED(MFCreateAttributes(&attrs, 2))) return false;
    attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                   MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    if (!deviceId.empty()) {
        attrs->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                         deviceId.c_str());
        return SUCCEEDED(MFCreateDeviceSource(attrs.Get(), &src));
    }

    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    if (FAILED(MFEnumDeviceSources(attrs.Get(), &devices, &count))) return false;
    HRESULT hr = E_FAIL;
    if (count > 0) hr = devices[0]->ActivateObject(IID_PPV_ARGS(&src));
    for (UINT32 i = 0; i < count; ++i) devices[i]->Release();
    CoTaskMemFree(devices);
    return SUCCEEDED(hr);
}

bool MFCapture::ConfigureType() {
    // Prefer NV12 (renderer converts on GPU), fall back to RGB32.
    const GUID formats[] = {MFVideoFormat_NV12, MFVideoFormat_RGB32};
    for (const GUID& fmt : formats) {
        ComPtr<IMFMediaType> t;
        if (FAILED(MFCreateMediaType(&t))) return false;
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        t->SetGUID(MF_MT_SUBTYPE, fmt);
        if (SUCCEEDED(reader_->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr,
                                                   t.Get()))) {
            ComPtr<IMFMediaType> actual;
            if (FAILED(reader_->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                                    &actual)))
                return false;
            MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &width_, &height_);
            type_ = actual;
            return true;
        }
    }
    return false;
}

void MFCapture::Teardown() {
    std::lock_guard<std::mutex> lock(mutex_);
    reader_.Reset();
    if (source_) source_->Shutdown();
    source_.Reset();
    type_.Reset();
    callback_ = nullptr;
    MFShutdown();
    mfStarted_ = false;
}

bool MFCapture::Start(const std::wstring& deviceId, FrameCallback callback) {
    if (running_ || mfStarted_) return false;

    if (FAILED(MFStartup(MF_VERSION))) return false;
    mfStarted_ = true;

    if (!CreateSource(deviceId, source_)) {
        Teardown();
        return false;
    }

    ComPtr<IMFAttributes> attrs;
    if (FAILED(MFCreateAttributes(&attrs, 3))) {
        Teardown();
        return false;
    }
    attrs->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, static_cast<IMFSourceReaderCallback*>(this));
    attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callback_ = std::move(callback);
        if (SUCCEEDED(MFCreateSourceReaderFromMediaSource(source_.Get(), attrs.Get(), &reader_)) &&
            ConfigureType()) {
            running_ = true;
            ok = SUCCEEDED(reader_->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr,
                                               nullptr, nullptr, nullptr));
            if (!ok) running_ = false;
        }
    }
    if (!ok) Teardown();
    return ok;
}

void MFCapture::Stop() {
    if (!mfStarted_) return;
    running_ = false;

    ComPtr<IMFSourceReader> reader;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        reader = reader_;
    }
    if (reader) {
        // Flush completes asynchronously via OnFlush; the lock must not be held
        // while waiting because OnReadSample takes it.
        if (SUCCEEDED(reader->Flush(MF_SOURCE_READER_ALL_STREAMS)))
            WaitForSingleObject(flushEvent_, 5000);
    }
    reader.Reset();
    Teardown();
}

STDMETHODIMP MFCapture::OnFlush(DWORD) {
    SetEvent(flushEvent_);
    return S_OK;
}

STDMETHODIMP MFCapture::OnReadSample(HRESULT hrStatus, DWORD, DWORD streamFlags,
                                     LONGLONG timestamp, IMFSample* sample) {
    FrameCallback cb;
    ComPtr<IMFSourceReader> reader;
    Frame frame;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_ || !reader_) return S_OK;
        reader = reader_;
        cb = callback_;
        if (SUCCEEDED(hrStatus) && sample) {
            frame.sample = sample;
            frame.type = type_;
            frame.width = width_;
            frame.height = height_;
            frame.timestamp100ns = timestamp;
        }
    }

    if (frame.sample && cb) cb(frame);

    if (FAILED(hrStatus) || (streamFlags & MF_SOURCE_READERF_ERROR) ||
        (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM)) {
        running_ = false;
        return S_OK;
    }

    // Request the next frame (asynchronous).
    if (running_ &&
        FAILED(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, nullptr,
                                  nullptr, nullptr)))
        running_ = false;
    return S_OK;
}

}  // namespace capturer
