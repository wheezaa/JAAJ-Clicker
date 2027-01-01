#include "platform/Platform.h"

#include "core/Input.h"
#include "core/Keys.h"
#include "platform/Tones.h"

#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <memory>
#include <stop_token>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {
    constexpr UINT    kWatchdogPeriodMs  = 1000;
    constexpr DWORD   kHookStaleMs       = 2000;
    constexpr wchar_t kLegacyGameClass[] = L"LWJGL";
    constexpr wchar_t kModernGameClass[] = L"GLFW30";

    std::atomic<bool>  g_hooksReady{false};
    std::atomic<bool>  g_hooksOk{false};
    HHOOK              g_mouseHook    = nullptr;
    HHOOK              g_keyboardHook = nullptr;
    std::atomic<DWORD> g_lastHookTick{0};
    std::jthread       g_hookThread;

    struct WavHeader {
        char     riff[4]    = {'R', 'I', 'F', 'F'};
        uint32_t riffBytes  = 0;
        char     wave[4]    = {'W', 'A', 'V', 'E'};
        char     format[4]  = {'f', 'm', 't', ' '};
        uint32_t formatSize = 16;
        uint16_t pcm        = WAVE_FORMAT_PCM;
        uint16_t channels   = 1;
        uint32_t rate       = platform::kToneRate;
        uint32_t byteRate   = platform::kToneRate * sizeof(int16_t);
        uint16_t blockBytes = sizeof(int16_t);
        uint16_t bits       = 16;
        char     data[4]    = {'d', 'a', 't', 'a'};
        uint32_t dataBytes  = 0;
    };
    static_assert(sizeof(WavHeader) == 44);

    std::vector<char> ToneWav(platform::Tone tone) {
        const std::vector<int16_t> samples = platform::ToneSamples(tone);
        WavHeader                  header;
        header.dataBytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
        header.riffBytes = static_cast<uint32_t>(sizeof(header)) - 8 + header.dataBytes;
        std::vector<char> wav(sizeof(header) + header.dataBytes);
        std::memcpy(wav.data(), &header, sizeof(header));
        std::memcpy(wav.data() + sizeof(header), samples.data(), header.dataBytes);
        return wav;
    }

    void CALLBACK PlayToneTask(PTP_CALLBACK_INSTANCE, void* tone) {
        static const std::array kWavs = {ToneWav(platform::Tone::On), ToneWav(platform::Tone::Off),
                                         ToneWav(platform::Tone::Profile)};
        PlaySoundW(reinterpret_cast<const wchar_t*>(kWavs[reinterpret_cast<uintptr_t>(tone)].data()), nullptr,
                   SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }

    HWND ToWindow(const platform::GameWindow& game) {
        return reinterpret_cast<HWND>(static_cast<uintptr_t>(game.handle));
    }

    bool ReadBitmap(HDC dc, HBITMAP bmp, std::vector<uint32_t>& px, int& w, int& h) {
        BITMAP bm{};
        if (!GetObjectW(bmp, sizeof(bm), &bm)) return false;
        w = bm.bmWidth;
        h = bm.bmHeight;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth       = w;
        bi.bmiHeader.biHeight      = -h;
        bi.bmiHeader.biPlanes      = 1;
        bi.bmiHeader.biBitCount    = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        px.assign(static_cast<size_t>(w) * h, 0);
        return GetDIBits(dc, bmp, 0, static_cast<UINT>(h), px.data(), &bi, DIB_RGB_COLORS) == h;
    }

    bool MonochromeIsBlank(const std::vector<uint32_t>& mask, int width, int height) {
        const size_t half = static_cast<size_t>(width) * (height / 2);
        for (size_t i = 0; i < half; ++i)
            if ((mask[i] & 0xFFFFFF) == 0 || (mask[half + i] & 0xFFFFFF) != 0) return false;
        return true;
    }

    bool ColorIsBlank(const std::vector<uint32_t>& mask, const std::vector<uint32_t>& color) {
        const bool hasAlpha = std::ranges::any_of(color, [](uint32_t pixel) { return (pixel >> 24) != 0; });
        for (size_t i = 0; i < color.size(); ++i) {
            const bool visible =
                hasAlpha ? (color[i] >> 24) != 0 : (mask[i] & 0xFFFFFF) == 0 || (color[i] & 0xFFFFFF) != 0;
            if (visible) return false;
        }
        return true;
    }

    bool ComputeBlank(HCURSOR cursor) {
        ICONINFO ii{};
        if (!GetIconInfo(cursor, &ii)) return false;

        bool                  blank = false;
        HDC                   dc    = GetDC(nullptr);
        std::vector<uint32_t> mask;
        std::vector<uint32_t> color;
        int                   mw = 0;
        int                   mh = 0;
        int                   cw = 0;
        int                   ch = 0;

        if (ReadBitmap(dc, ii.hbmMask, mask, mw, mh)) {
            if (!ii.hbmColor)
                blank = MonochromeIsBlank(mask, mw, mh);
            else if (ReadBitmap(dc, ii.hbmColor, color, cw, ch) && cw == mw && ch == mh)
                blank = ColorIsBlank(mask, color);
        }

        ReleaseDC(nullptr, dc);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        return blank;
    }

    bool IsBlankCursor(HCURSOR cursor) {
        thread_local std::unordered_map<HCURSOR, bool> cache;
        if (auto it = cache.find(cursor); it != cache.end()) return it->second;
        if (cache.size() > 64) cache.clear();
        return cache[cursor] = ComputeBlank(cursor);
    }

    bool IsCursorClippedTo(HWND hwnd) {
        RECT clip{};
        RECT win{};
        if (!GetClipCursor(&clip) || !GetWindowRect(hwnd, &win)) return false;
        const RECT screen{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                          GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                          GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
        if (EqualRect(&clip, &screen)) return false;
        return clip.left >= win.left && clip.top >= win.top && clip.right <= win.right && clip.bottom <= win.bottom;
    }

    void PressKey(int vk, bool down) {
        if (down)
            input::OnKeyDown(vk);
        else
            input::OnKeyUp(vk);
    }

    LRESULT CALLBACK MouseProc(int code, WPARAM wp, LPARAM lp) {
        if (code == HC_ACTION) {
            g_lastHookTick = GetTickCount();
            const auto* m  = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
            if (!(m->flags & LLMHF_INJECTED)) {
                const int extra = HIWORD(m->mouseData) == XBUTTON1 ? keys::kMouse4 : keys::kMouse5;
                switch (wp) {
                case WM_LBUTTONDOWN: input::OnButton(true, true); break;
                case WM_LBUTTONUP:   input::OnButton(true, false); break;
                case WM_RBUTTONDOWN: input::OnButton(false, true); break;
                case WM_RBUTTONUP:   input::OnButton(false, false); break;
                case WM_MBUTTONDOWN: PressKey(keys::kMiddleButton, true); break;
                case WM_MBUTTONUP:   PressKey(keys::kMiddleButton, false); break;
                case WM_XBUTTONDOWN: PressKey(extra, true); break;
                case WM_XBUTTONUP:   PressKey(extra, false); break;
                default:             break;
                }
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    LRESULT CALLBACK KeyboardProc(int code, WPARAM wp, LPARAM lp) {
        if (code == HC_ACTION) {
            g_lastHookTick = GetTickCount();
            const auto* k  = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
            if (!(k->flags & LLKHF_INJECTED)) {
                const int vk = static_cast<int>(k->vkCode);
                if (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)
                    PressKey(vk, true);
                else if (wp == WM_KEYUP || wp == WM_SYSKEYUP)
                    PressKey(vk, false);
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    void RemoveHooks() {
        if (g_mouseHook) {
            UnhookWindowsHookEx(g_mouseHook);
            g_mouseHook = nullptr;
        }
        if (g_keyboardHook) {
            UnhookWindowsHookEx(g_keyboardHook);
            g_keyboardHook = nullptr;
        }
    }

    bool InstallHooks() {
        RemoveHooks();
        HINSTANCE inst = GetModuleHandleW(nullptr);
        g_mouseHook    = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, inst, 0);
        g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, inst, 0);
        g_lastHookTick = GetTickCount();
        return g_mouseHook && g_keyboardHook;
    }

    void CALLBACK Watchdog(HWND, UINT, UINT_PTR, DWORD) {
        LASTINPUTINFO li{};
        li.cbSize = sizeof(li);
        if (!GetLastInputInfo(&li)) return;
        const LONG behind = static_cast<LONG>(li.dwTime - g_lastHookTick.load());
        if (behind > static_cast<LONG>(kHookStaleMs)) {
            InstallHooks();
            input::ResetHeld();
        }
    }

    void HookThread(const std::stop_token& stop) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        MSG msg;
        PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

        g_hooksOk                      = InstallHooks();
        const UINT_PTR           timer = SetTimer(nullptr, 0, kWatchdogPeriodMs, Watchdog);
        const std::stop_callback quit(stop, [id = GetCurrentThreadId()] { PostThreadMessageW(id, WM_QUIT, 0, 0); });
        g_hooksReady = true;
        g_hooksReady.notify_one();

        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        KillTimer(nullptr, timer);
        RemoveHooks();
        input::ResetHeld();
    }

    std::string Utf8(const wchar_t* text) {
        char buffer[128] = {};
        WideCharToMultiByte(CP_UTF8, 0, text, -1, buffer, sizeof(buffer), nullptr, nullptr);
        return buffer;
    }

    std::filesystem::path ExePath() {
        std::wstring path(MAX_PATH, L'\0');
        for (;;) {
            const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (length == 0) return {};
            if (length < path.size()) {
                path.resize(length);
                return path;
            }
            path.resize(path.size() * 2);
        }
    }

    std::filesystem::path WithSuffix(const std::filesystem::path& path, const wchar_t* suffix) {
        std::filesystem::path result = path;
        result += suffix;
        return result;
    }

    struct InternetCloser {
        void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
    };
    using Internet = std::unique_ptr<void, InternetCloser>;

    std::filesystem::path g_relaunchPath;

    std::wstring Wide(const std::string& text) {
        const int    length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring wide(static_cast<size_t>(std::max(length, 0)), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
        return wide;
    }

    Internet OpenRequest(const Internet& session, const std::wstring& url, Internet& connection) {
        URL_COMPONENTS parts{};
        parts.dwStructSize      = sizeof(parts);
        parts.dwHostNameLength  = static_cast<DWORD>(-1);
        parts.dwUrlPathLength   = static_cast<DWORD>(-1);
        parts.dwExtraInfoLength = static_cast<DWORD>(-1);
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return {};
        const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        const std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength + parts.dwExtraInfoLength);
        connection.reset(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
        if (!connection) return {};
        return Internet(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    }

    bool ReadBody(HINTERNET request, uint64_t maxBytes, const platform::Progress& progress, std::string& body) {
        std::string chunk(size_t{64} << 10, '\0');
        for (;;) {
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk.data(), static_cast<DWORD>(chunk.size()), &read)) return false;
            if (read == 0) return true;
            if (body.size() + read > maxBytes) return false;
            body.append(chunk.data(), read);
            if (progress && !progress(body.size())) return false;
        }
    }
}

namespace platform {
    void Initialize() {}

    GameWindow ForegroundGame() {
        HWND hwnd = GetForegroundWindow();
        if (!hwnd) return {};

        wchar_t cls[64] = {};
        if (!GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls)))) return {};
        if (wcscmp(cls, kLegacyGameClass) != 0 && wcscmp(cls, kModernGameClass) != 0) return {};

        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        return {static_cast<uint64_t>(reinterpret_cast<uintptr_t>(hwnd)), static_cast<uint32_t>(pid)};
    }

    bool CursorLooksInGame(const GameWindow& game) {
        CURSORINFO ci{};
        ci.cbSize = sizeof(ci);
        if (GetCursorInfo(&ci)) {
            if (!(ci.flags & CURSOR_SHOWING) || !ci.hCursor) return true;
            if (IsBlankCursor(ci.hCursor)) return true;
        }
        return IsCursorClippedTo(ToWindow(game));
    }

    void PostClick(const GameWindow& game, bool left, bool down) {
        HWND  hwnd = ToWindow(game);
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        const LPARAM pos = MAKELPARAM(pt.x, pt.y);

        if (left)
            PostMessageW(hwnd, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, pos);
        else
            PostMessageW(hwnd, down ? WM_RBUTTONDOWN : WM_RBUTTONUP, down ? MK_RBUTTON : 0, pos);
    }

    bool PhysicalButtonDown(bool left) {
        if (GetSystemMetrics(SM_SWAPBUTTON)) return true;
        return (GetAsyncKeyState(left ? VK_LBUTTON : VK_RBUTTON) & 0x8000) != 0;
    }

    bool ShiftDown() { return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0; }

    void MoveCursorBy(int dx, int dy) {
        INPUT in{};
        in.type       = INPUT_MOUSE;
        in.mi.dx      = dx;
        in.mi.dy      = dy;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &in, sizeof(in));
    }

    void PrioritizeCurrentThread() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); }

    std::vector<uint32_t> GameProcesses() {
        std::vector<uint32_t> pids;
        EnumWindows(
            [](HWND hwnd, LPARAM param) -> BOOL {
                wchar_t cls[16] = {};
                if (!GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) || wcscmp(cls, kLegacyGameClass) != 0)
                    return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                auto& found = *reinterpret_cast<std::vector<uint32_t>*>(param);
                if (pid && std::ranges::find(found, static_cast<uint32_t>(pid)) == found.end())
                    found.push_back(static_cast<uint32_t>(pid));
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&pids));
        return pids;
    }

    bool StartInputHooks() {
        g_hooksReady = false;
        g_hookThread = std::jthread(HookThread);
        g_hooksReady.wait(false);
        return g_hooksOk;
    }

    void StopInputHooks() {
        if (!g_hookThread.joinable()) return;
        g_hookThread.request_stop();
        g_hookThread.join();
        PlaySoundW(nullptr, nullptr, 0);
    }

    void PlayTone(Tone tone) {
        TrySubmitThreadpoolCallback(PlayToneTask, reinterpret_cast<void*>(static_cast<uintptr_t>(tone)), nullptr);
    }

    bool MissingPermissions() { return false; }

    std::string CharacterKeyLabel(int) { return {}; }

    std::string SystemKeyName(int vk) {
        const UINT scan     = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
        wchar_t    name[64] = {};
        if (scan == 0 ||
            GetKeyNameTextW(static_cast<LONG>(scan & 0xFF) << 16, name, static_cast<int>(std::size(name))) <= 0)
            return {};
        return Utf8(name);
    }

    std::filesystem::path ConfigPath() {
        wchar_t     appData[MAX_PATH + 1] = {};
        const DWORD length = GetEnvironmentVariableW(L"APPDATA", appData, static_cast<DWORD>(std::size(appData)));
        if (length == 0 || length >= std::size(appData)) return LegacyConfigPath();
        return std::filesystem::path(appData) / L"JAAJ Clicker" / L"config.ini";
    }

    std::filesystem::path LegacyConfigPath() { return ExePath().parent_path() / L"config.ini"; }

    void OpenFolder(const std::filesystem::path& folder) {
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    std::filesystem::path CacheDirectory() {
        wchar_t temp[MAX_PATH + 1] = {};
        if (!GetTempPathW(static_cast<DWORD>(std::size(temp)), temp)) return {};
        return std::filesystem::path(temp) / L"JAAJ Clicker";
    }

    bool PrefersFrench() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH; }

    std::optional<std::string> HttpGet(const std::string& url, uint64_t maxBytes, const Progress& progress) {
        const Internet session(WinHttpOpen(L"JAAJ-Clicker", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                           WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session) return std::nullopt;
        WinHttpSetTimeouts(session.get(), 15000, 15000, 30000, 30000);
        Internet       connection;
        const Internet request = OpenRequest(session, Wide(url), connection);
        if (!request ||
            !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr))
            return std::nullopt;

        DWORD status = 0;
        DWORD size   = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
            status != HTTP_STATUS_OK)
            return std::nullopt;

        std::string body;
        if (!ReadBody(request.get(), maxBytes, progress, body)) return std::nullopt;
        return body;
    }

    const char* UpdateAssetName() { return "JAAJ-Clicker.exe"; }

    bool InstallUpdate(const std::string& bytes) {
        const std::filesystem::path exe   = ExePath();
        const std::filesystem::path fresh = WithSuffix(exe, L".new");
        const std::filesystem::path old   = WithSuffix(exe, L".old");
        if (exe.empty()) return false;
        {
            std::ofstream file(fresh, std::ios::binary | std::ios::trunc);
            if (!file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())) || !file.flush()) return false;
        }
        std::error_code error;
        std::filesystem::remove(old, error);
        if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            std::filesystem::remove(fresh, error);
            return false;
        }
        if (!MoveFileExW(fresh.c_str(), exe.c_str(), 0)) {
            MoveFileExW(old.c_str(), exe.c_str(), 0);
            std::filesystem::remove(fresh, error);
            return false;
        }
        g_relaunchPath = exe;
        return true;
    }

    bool RemoveUpdateLeftovers() {
        const std::filesystem::path exe = ExePath();
        if (exe.empty()) return true;
        std::error_code error;
        std::filesystem::remove(WithSuffix(exe, L".new"), error);
        std::filesystem::remove(WithSuffix(exe, L".old"), error);
        return !std::filesystem::exists(WithSuffix(exe, L".old"), error);
    }

    void Relaunch() {
        if (g_relaunchPath.empty()) return;
        STARTUPINFOW        startup{};
        PROCESS_INFORMATION process{};
        startup.cb           = sizeof(startup);
        std::wstring command = L"\"" + g_relaunchPath.wstring() + L"\"";
        if (CreateProcessW(g_relaunchPath.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                           &startup, &process)) {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
    }
}
