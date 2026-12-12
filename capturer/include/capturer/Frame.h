#pragma once
#include <mfapi.h>
#include <mfobjects.h>
#include <wrl/client.h>

#include <cstdint>

namespace capturer {

// A captured video frame. `sample` holds the pixel data, `type` describes it.
struct Frame {
    Microsoft::WRL::ComPtr<IMFSample> sample;
    Microsoft::WRL::ComPtr<IMFMediaType> type;
    uint32_t width = 0;
    uint32_t height = 0;
    int64_t timestamp100ns = 0;
};

}  // namespace capturer
