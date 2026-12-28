#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <timeapi.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "config/Config.h"
#include "core/Clicker.h"
#include "core/GameLink.h"
#include "core/Handle.h"
#include "core/Input.h"
#include "core/State.h"
#include "core/Updater.h"
#include "platform/Platform.h"
#include "resource.h"
#include "ui/Gui.h"
#include "ui/Theme.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
    constexpr wchar_t kWindowClass[] = L"JAAJClickerWindow";
    constexpr wchar_t kWindowTitle[] = L"JAAJ Clicker";
    constexpr DWORD   kWindowStyle   = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    constexpr int     kClientWidth   = 760;
    constexpr int     kClientHeight  = 620;

    using Microsoft::WRL::ComPtr;

    ComPtr<ID3D11Device>           g_device;
    ComPtr<ID3D11DeviceContext>    g_context;
    ComPtr<IDXGISwapChain>         g_swapChain;
    ComPtr<ID3D11RenderTargetView> g_rtv;
    HWND                           g_window   = nullptr;
    UINT                           g_resizeW  = 0;
    UINT                           g_resizeH  = 0;
    bool                           g_occluded = false;

    bool CreateRenderTarget() {
        ComPtr<ID3D11Texture2D> back;
        return SUCCEEDED(g_swapChain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) &&
               SUCCEEDED(g_device->CreateRenderTargetView(back.Get(), nullptr, g_rtv.ReleaseAndGetAddressOf()));
    }

    void CleanupRenderTarget() { g_rtv.Reset(); }

    bool CreateDevice(HWND hwnd) {
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount       = 2;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage       = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow      = hwnd;
        sd.SampleDesc.Count  = 1;
        sd.Windowed          = TRUE;
        sd.SwapEffect        = DXGI_SWAP_EFFECT_DISCARD;
        sd.Flags             = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
        D3D_FEATURE_LEVEL       got{};
        const auto              create = [&](D3D_DRIVER_TYPE driver) {
            return D3D11CreateDeviceAndSwapChain(
                nullptr, driver, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, g_swapChain.ReleaseAndGetAddressOf(),
                g_device.ReleaseAndGetAddressOf(), &got, g_context.ReleaseAndGetAddressOf());
        };
        HRESULT hr = create(D3D_DRIVER_TYPE_HARDWARE);
        if (hr == DXGI_ERROR_UNSUPPORTED) hr = create(D3D_DRIVER_TYPE_WARP);
        if (FAILED(hr)) return false;
        return CreateRenderTarget();
    }

    void RequestClose() { PostMessageW(g_window, WM_CLOSE, 0, 0); }

    void MinimizeWindow() { ShowWindow(g_window, SW_MINIMIZE); }

    void CleanupDevice() {
        CleanupRenderTarget();
        g_swapChain.Reset();
        g_context.Reset();
        g_device.Reset();
    }

    void DropDevice() {
        ImGui_ImplDX11_Shutdown();
        CleanupDevice();
        g_occluded = false;
    }

    void RestoreDevice() {
        if (CreateDevice(g_window))
            ImGui_ImplDX11_Init(g_device.Get(), g_context.Get());
        else
            CleanupDevice();
    }

    LRESULT WINAPI WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return TRUE;

        switch (msg) {
        case WM_NCCALCSIZE:
            if (wp) return 0;
            break;
        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            return gui::IsDragArea(static_cast<float>(pt.x), static_cast<float>(pt.y)) ? HTCAPTION : HTCLIENT;
        }
        case WM_NCLBUTTONDBLCLK: return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                g_resizeW = LOWORD(lp);
                g_resizeH = HIWORD(lp);
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
            break;
        case WM_ENDSESSION:
            if (wp) config::Save();
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default:         break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void SetClientSize(HWND hwnd, int w, int h) {
        SetWindowPos(hwnd, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void StyleFrame(HWND hwnd) {
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        const ImU32    edge   = ImGui::ColorConvertFloat4ToU32(theme::kRaised);
        const COLORREF border = edge & 0xFFFFFF;
        DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));
        const MARGINS shadow{0, 0, 1, 0};
        DwmExtendFrameIntoClientArea(hwnd, &shadow);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

namespace {
    void FocusRunningInstance() {
        if (HWND existing = FindWindowW(kWindowClass, nullptr)) {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
    }

    float FittingScale(HMONITOR monitor) {
        const float dpiScale = ImGui_ImplWin32_GetDpiScaleForMonitor(monitor);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, &info)) return dpiScale;
        const RECT& work = info.rcWork;
        const float fit  = std::min(static_cast<float>(work.right - work.left) / kClientWidth,
                                    static_cast<float>(work.bottom - work.top) / kClientHeight);
        return fit < dpiScale ? std::floor(fit * 4.0f) / 4.0f : dpiScale;
    }

    void MoveIntoWorkArea(HWND hwnd) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        RECT window{};
        if (!GetWindowRect(hwnd, &window) || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info))
            return;
        const RECT& work = info.rcWork;
        const LONG  x    = std::max(work.left, std::min(window.left, work.right - (window.right - window.left)));
        const LONG  y    = std::max(work.top, std::min(window.top, work.bottom - (window.bottom - window.top)));
        SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    HWND CreateMainWindow(HINSTANCE inst, float scale) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_CLASSDC;
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = inst;
        wc.hIcon         = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.hIconSm       = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                         GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kWindowClass;
        RegisterClassExW(&wc);

        const int clientW = static_cast<int>(std::lround(kClientWidth * scale));
        const int clientH = static_cast<int>(std::lround(kClientHeight * scale));
        HWND hwnd = CreateWindowExW(0, kWindowClass, kWindowTitle, kWindowStyle, CW_USEDEFAULT, CW_USEDEFAULT, clientW,
                                    clientH, nullptr, nullptr, inst, nullptr);
        g_window  = hwnd;
        StyleFrame(hwnd);
        SetClientSize(hwnd, clientW, clientH);
        MoveIntoWorkArea(hwnd);
        return hwnd;
    }

    void InitInterface(HWND hwnd, float scale) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        const theme::Fonts fonts   = theme::Apply(scale);
        ImGui_ImplWin32_Init(hwnd);
        ImGui_ImplDX11_Init(g_device.Get(), g_context.Get());
        gui::Host host;
        host.close    = RequestClose;
        host.minimize = MinimizeWindow;
        gui::Init(host, scale, fonts);
    }

    void ShutdownInterface() {
        if (g_device) DropDevice();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }

    bool PumpMessages() {
        MSG  msg;
        bool quit = false;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) quit = true;
        }
        return !quit;
    }

    bool ResizeIfRequested() {
        if (!g_resizeW || !g_resizeH) return true;
        CleanupRenderTarget();
        const HRESULT hr = g_swapChain->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0);
        g_resizeW        = 0;
        g_resizeH        = 0;
        return SUCCEEDED(hr) && CreateRenderTarget();
    }

    bool RenderFrame() {
        const ImVec4 bg       = theme::kPage;
        const float  clear[4] = {bg.x, bg.y, bg.z, bg.w};

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        gui::Render();
        ImGui::Render();

        g_context->OMSetRenderTargets(1, g_rtv.GetAddressOf(), nullptr);
        g_context->ClearRenderTargetView(g_rtv.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        const HRESULT hr = g_swapChain->Present(1, 0);
        g_occluded       = (hr == DXGI_STATUS_OCCLUDED);
        return SUCCEEDED(hr);
    }

    void RunMessageLoop() {
        while (PumpMessages()) {
            if (!g_device) {
                Sleep(500);
                RestoreDevice();
                continue;
            }
            if (g_occluded && g_swapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
                Sleep(50);
                continue;
            }
            g_occluded = false;
            if (!ResizeIfRequested() || !RenderFrame()) DropDevice();
        }
    }

    int RunApp(HINSTANCE inst) {
        timeBeginPeriod(1);
        platform::Initialize();
        config::Load();

        ImGui_ImplWin32_EnableDpiAwareness();
        const float scale = FittingScale(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
        HWND        hwnd  = CreateMainWindow(inst, scale);
        if (!CreateDevice(hwnd)) {
            MessageBoxW(hwnd, L"Failed to initialize Direct3D 11.", kWindowTitle, MB_ICONERROR);
            CleanupDevice();
            return 1;
        }
        InitInterface(hwnd, scale);

        if (!input::Start())
            MessageBoxW(hwnd, L"Failed to install the keyboard/mouse hooks.", kWindowTitle, MB_ICONWARNING);
        gamelink::Start();
        updater::Start();
        Clicker leftClicker(MouseButton::Left);
        Clicker rightClicker(MouseButton::Right);
        leftClicker.Start();
        rightClicker.Start();

        ShowWindow(hwnd, SW_SHOWDEFAULT);
        UpdateWindow(hwnd);
        RunMessageLoop();

        state::running = false;
        input::Stop();
        leftClicker.Stop();
        rightClicker.Stop();
        gamelink::Stop();
        updater::Stop();
        config::Save();

        ShutdownInterface();
        UnregisterClassW(kWindowClass, inst);
        timeEndPeriod(1);
        return 0;
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    int code = 0;
    {
        const UniqueHandle mutex(CreateMutexW(nullptr, TRUE, L"JAAJClicker_SingleInstance"));
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            FocusRunningInstance();
            return 0;
        }
        code = RunApp(inst);
        ReleaseMutex(mutex.Get());
    }
    if (updater::RestartRequested()) platform::Relaunch();
    return code;
}
