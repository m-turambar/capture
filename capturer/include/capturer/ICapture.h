#pragma once
#include <functional>
#include <string>

#include "capturer/Frame.h"

namespace capturer {

// Invoked on a capture worker thread for every delivered frame.
using FrameCallback = std::function<void(const Frame&)>;

class ICapture {
public:
    virtual ~ICapture() = default;

    // Starts capturing from the device identified by its symbolic link
    // (see DeviceInfo). An empty link selects the first available device.
    // Frames are delivered asynchronously through `callback`.
    virtual bool Start(const std::wstring& deviceId, FrameCallback callback) = 0;
    virtual void Stop() = 0;
    virtual bool IsRunning() const = 0;
};

}  // namespace capturer
