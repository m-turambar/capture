#include <windows.h>
#include <commctrl.h>

#include <atomic>
#include <memory>
#include <mutex>

#include "capturer/CreateCapture.h"
#include "capturer/DeviceEnumerator.h"
#include "renderer/Renderer.h"

namespace {

constexpr UINT WM_FRAME = WM_APP + 1;
enum : int { ID_COMBO = 100, ID_START, ID_STOP, ID_REFRESH };
constexpr int kBarHeight = 36;

struct App {
    HWND hwnd = nullptr, combo = nullptr, start = nullptr, stop = nullptr, refresh = nullptr,
         view = nullptr;
    std::vector<capturer::DeviceInfo> devices;
    std::unique_ptr<capturer::ICapture> capture = capturer::CreateMFCapture();
    renderer::Renderer renderer;

    std::mutex frameMutex;
    capturer::Frame latest;
    std::atomic<bool> pending{false};
} g;

void UpdateButtons() {
    bool running = g.capture->IsRunning();
    EnableWindow(g.start, !running && !g.devices.empty());
    EnableWindow(g.stop, running);
    EnableWindow(g.combo, !running);
}

void RefreshDevices() {
    g.devices = capturer::DeviceEnumerator::Enumerate();
    SendMessageW(g.combo, CB_RESETCONTENT, 0, 0);
    for (auto& d : g.devices) SendMessageW(g.combo, CB_ADDSTRING, 0, (LPARAM)d.name.c_str());
    if (!g.devices.empty()) SendMessageW(g.combo, CB_SETCURSEL, 0, 0);
    UpdateButtons();
}

void StartCapture() {
    int sel = (int)SendMessageW(g.combo, CB_GETCURSEL, 0, 0);
    if (sel < 0 || sel >= (int)g.devices.size()) return;
    bool ok = g.capture->Start(g.devices[sel].symbolicLink, [](const capturer::Frame& f) {
        {
            std::lock_guard<std::mutex> lock(g.frameMutex);
            g.latest = f;
        }
        // Coalesce: at most one WM_FRAME in flight.
        if (!g.pending.exchange(true)) PostMessageW(g.hwnd, WM_FRAME, 0, 0);
    });
    if (!ok) MessageBoxW(g.hwnd, L"Failed to start capture.", L"tool", MB_ICONERROR);
    UpdateButtons();
}

void StopCapture() {
    g.capture->Stop();
    {
        std::lock_guard<std::mutex> lock(g.frameMutex);
        g.latest = {};
    }
    g.renderer.Clear();
    UpdateButtons();
}

void Layout(int w, int h) {
    MoveWindow(g.combo, 8, 6, 260, 200, TRUE);
    MoveWindow(g.refresh, 276, 6, 70, 24, TRUE);
    MoveWindow(g.start, 354, 6, 70, 24, TRUE);
    MoveWindow(g.stop, 432, 6, 70, 24, TRUE);
    MoveWindow(g.view, 0, kBarHeight, w, h - kBarHeight, TRUE);
    g.renderer.Resize(w, h - kBarHeight);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g.hwnd = hwnd;
        HINSTANCE hi = GetModuleHandleW(nullptr);
        auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id) {
            return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd,
                                   (HMENU)(INT_PTR)id, hi, nullptr);
        };
        g.combo = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, ID_COMBO);
        g.refresh = mk(L"BUTTON", L"Refresh", BS_PUSHBUTTON, ID_REFRESH);
        g.start = mk(L"BUTTON", L"Start", BS_PUSHBUTTON, ID_START);
        g.stop = mk(L"BUTTON", L"Stop", BS_PUSHBUTTON, ID_STOP);
        g.view = mk(L"STATIC", L"", SS_BLACKRECT, 0);
        for (HWND c : {g.combo, g.refresh, g.start, g.stop})
            SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        RefreshDevices();
        return 0;
    }
    case WM_SIZE: {
        int w = LOWORD(lp), h = HIWORD(lp);
        if (g.combo && w > 0 && h > kBarHeight) Layout(w, h);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_START: StartCapture(); break;
        case ID_STOP: StopCapture(); break;
        case ID_REFRESH:
            if (!g.capture->IsRunning()) RefreshDevices();
            break;
        }
        return 0;
    case WM_FRAME: {
        capturer::Frame f;
        {
            std::lock_guard<std::mutex> lock(g.frameMutex);
            f = g.latest;
            g.pending = false;
        }
        if (f.sample) g.renderer.Render(f);
        return 0;
    }
    case WM_DESTROY:
        g.capture->Stop();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int show) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"CapturerTool";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Capturer Tool", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 960, 600, nullptr, nullptr, hInst,
                                nullptr);

    RECT rc;
    GetClientRect(g.view, &rc);
    // The renderer draws into the child view window.
    if (!g.renderer.Initialize(g.view, rc.right ? rc.right : 1, rc.bottom ? rc.bottom : 1)) {
        MessageBoxW(hwnd, L"Failed to initialize renderer.", L"tool", MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, show);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return (int)msg.wParam;
}
