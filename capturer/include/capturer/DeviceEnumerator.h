#pragma once
#include <string>
#include <vector>

namespace capturer {

struct DeviceInfo {
    std::wstring name;
    std::wstring symbolicLink;  // Pass to ICapture::Start
};

class DeviceEnumerator {
public:
    // Enumerates available video capture devices.
    static std::vector<DeviceInfo> Enumerate();
};

}  // namespace capturer
