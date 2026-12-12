#include "capturer/DeviceEnumerator.h"

#include <mfapi.h>
#include <mfidl.h>
#include <wrl/client.h>

namespace capturer {

std::vector<DeviceInfo> DeviceEnumerator::Enumerate() {
    std::vector<DeviceInfo> result;

    if (FAILED(MFStartup(MF_VERSION))) return result;

    Microsoft::WRL::ComPtr<IMFAttributes> attrs;
    IMFActivate** devices = nullptr;
    UINT32 count = 0;

    if (SUCCEEDED(MFCreateAttributes(&attrs, 1)) &&
        SUCCEEDED(attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                                 MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) &&
        SUCCEEDED(MFEnumDeviceSources(attrs.Get(), &devices, &count))) {
        for (UINT32 i = 0; i < count; ++i) {
            DeviceInfo info;
            WCHAR* str = nullptr;
            UINT32 len = 0;
            if (SUCCEEDED(devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME,
                                                         &str, &len))) {
                info.name.assign(str, len);
                CoTaskMemFree(str);
            }
            if (SUCCEEDED(devices[i]->GetAllocatedString(
                    MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, &str, &len))) {
                info.symbolicLink.assign(str, len);
                CoTaskMemFree(str);
            }
            result.push_back(std::move(info));
            devices[i]->Release();
        }
        CoTaskMemFree(devices);
    }

    MFShutdown();
    return result;
}

}  // namespace capturer
