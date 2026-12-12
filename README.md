# capture
Camera capture (Windows, C++17, CMake).

- `capturer/` – `ICapture` interface, `DeviceEnumerator::Enumerate()`, and `MFCapture` (async `IMFSourceReader`).
- `renderer/` – D3D11 + DXGI swap chain renderer; accepts `capturer::Frame` (IMFSample + IMFMediaType; NV12/RGB32).
- `tool/` – Win32 app: pick a camera, Start/Stop, live preview.

```
cmake -S . -B build
cmake --build build --config Release
build\tool\Release\tool.exe
```
