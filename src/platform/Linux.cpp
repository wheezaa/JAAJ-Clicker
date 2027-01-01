#include "platform/Platform.h"

#include <dirent.h>
#include <dlfcn.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <pwd.h>
#include <spawn.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "core/Handle.h"
#include "core/Input.h"
#include "core/Keys.h"
#include "core/Timer.h"

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xfixes.h>

namespace {
    constexpr uint64_t     kGameRecheckMs    = 5000;
    constexpr uint64_t     kOtherRecheckMs   = 2000;
    constexpr uint64_t     kPidRetryMs       = 1000;
    constexpr uint64_t     kMappingRefreshMs = 2000;
    constexpr size_t       kGameCacheLimit   = 256;
    constexpr int          kEvdevOffset      = 8;
    constexpr unsigned int kPidMask          = 1u << 1;
    constexpr unsigned int kLeftX11Button    = 1;
    constexpr unsigned int kMiddleX11Button  = 2;
    constexpr unsigned int kRightX11Button   = 3;
    constexpr unsigned int kBackX11Button    = 8;
    constexpr unsigned int kForwardX11Button = 9;

    struct KeyPosition {
        int code;
        int vk;
    };

    constexpr KeyPosition kKeyPositions[] = {
        {KEY_ESC, keys::kEscape},
        {KEY_1, '1'},
        {KEY_2, '2'},
        {KEY_3, '3'},
        {KEY_4, '4'},
        {KEY_5, '5'},
        {KEY_6, '6'},
        {KEY_7, '7'},
        {KEY_8, '8'},
        {KEY_9, '9'},
        {KEY_0, '0'},
        {KEY_MINUS, keys::kMinus},
        {KEY_EQUAL, keys::kEquals},
        {KEY_BACKSPACE, keys::kBackspace},
        {KEY_TAB, keys::kTab},
        {KEY_Q, 'Q'},
        {KEY_W, 'W'},
        {KEY_E, 'E'},
        {KEY_R, 'R'},
        {KEY_T, 'T'},
        {KEY_Y, 'Y'},
        {KEY_U, 'U'},
        {KEY_I, 'I'},
        {KEY_O, 'O'},
        {KEY_P, 'P'},
        {KEY_LEFTBRACE, keys::kLeftBracket},
        {KEY_RIGHTBRACE, keys::kRightBracket},
        {KEY_ENTER, keys::kEnter},
        {KEY_LEFTCTRL, keys::kLeftControl},
        {KEY_A, 'A'},
        {KEY_S, 'S'},
        {KEY_D, 'D'},
        {KEY_F, 'F'},
        {KEY_G, 'G'},
        {KEY_H, 'H'},
        {KEY_J, 'J'},
        {KEY_K, 'K'},
        {KEY_L, 'L'},
        {KEY_SEMICOLON, keys::kSemicolon},
        {KEY_APOSTROPHE, keys::kQuote},
        {KEY_GRAVE, keys::kGrave},
        {KEY_LEFTSHIFT, keys::kLeftShift},
        {KEY_BACKSLASH, keys::kBackslash},
        {KEY_Z, 'Z'},
        {KEY_X, 'X'},
        {KEY_C, 'C'},
        {KEY_V, 'V'},
        {KEY_B, 'B'},
        {KEY_N, 'N'},
        {KEY_M, 'M'},
        {KEY_COMMA, keys::kComma},
        {KEY_DOT, keys::kPeriod},
        {KEY_SLASH, keys::kSlash},
        {KEY_RIGHTSHIFT, keys::kRightShift},
        {KEY_KPASTERISK, keys::kMultiply},
        {KEY_LEFTALT, keys::kLeftAlt},
        {KEY_SPACE, keys::kSpace},
        {KEY_CAPSLOCK, keys::kCapsLock},
        {KEY_F1, keys::kF1},
        {KEY_F2, keys::kF1 + 1},
        {KEY_F3, keys::kF1 + 2},
        {KEY_F4, keys::kF1 + 3},
        {KEY_F5, keys::kF1 + 4},
        {KEY_F6, keys::kF1 + 5},
        {KEY_F7, keys::kF1 + 6},
        {KEY_F8, keys::kF1 + 7},
        {KEY_F9, keys::kF1 + 8},
        {KEY_F10, keys::kF1 + 9},
        {KEY_NUMLOCK, keys::kNumLock},
        {KEY_SCROLLLOCK, keys::kScrollLock},
        {KEY_KP7, keys::kNumpad0 + 7},
        {KEY_KP8, keys::kNumpad0 + 8},
        {KEY_KP9, keys::kNumpad0 + 9},
        {KEY_KPMINUS, keys::kSubtract},
        {KEY_KP4, keys::kNumpad0 + 4},
        {KEY_KP5, keys::kNumpad0 + 5},
        {KEY_KP6, keys::kNumpad0 + 6},
        {KEY_KPPLUS, keys::kAdd},
        {KEY_KP1, keys::kNumpad0 + 1},
        {KEY_KP2, keys::kNumpad0 + 2},
        {KEY_KP3, keys::kNumpad0 + 3},
        {KEY_KP0, keys::kNumpad0},
        {KEY_KPDOT, keys::kDecimal},
        {KEY_102ND, keys::kIntlBackslash},
        {KEY_F11, keys::kF1 + 10},
        {KEY_F12, keys::kF1 + 11},
        {KEY_KPENTER, keys::kEnter},
        {KEY_RIGHTCTRL, keys::kRightControl},
        {KEY_KPSLASH, keys::kDivide},
        {KEY_SYSRQ, keys::kPrintScreen},
        {KEY_RIGHTALT, keys::kRightAlt},
        {KEY_HOME, keys::kHome},
        {KEY_UP, keys::kUp},
        {KEY_PAGEUP, keys::kPageUp},
        {KEY_LEFT, keys::kLeft},
        {KEY_RIGHT, keys::kRight},
        {KEY_END, keys::kEnd},
        {KEY_DOWN, keys::kDown},
        {KEY_PAGEDOWN, keys::kPageDown},
        {KEY_INSERT, keys::kInsert},
        {KEY_DELETE, keys::kDelete},
        {KEY_PAUSE, keys::kPause},
        {KEY_LEFTMETA, keys::kLeftWin},
        {KEY_RIGHTMETA, keys::kRightWin},
        {KEY_COMPOSE, keys::kMenu},
        {KEY_F13, keys::kF1 + 12},
        {KEY_F14, keys::kF1 + 13},
        {KEY_F15, keys::kF1 + 14},
        {KEY_F16, keys::kF1 + 15},
        {KEY_F17, keys::kF1 + 16},
        {KEY_F18, keys::kF1 + 17},
        {KEY_F19, keys::kF1 + 18},
        {KEY_F20, keys::kF1 + 19},
        {KEY_F21, keys::kF1 + 20},
        {KEY_F22, keys::kF1 + 21},
        {KEY_F23, keys::kF1 + 22},
        {KEY_F24, keys::kF1 + 23},
    };

    struct ResourceClientSpec {
        XID          client;
        unsigned int mask;
    };

    struct ResourceClientValue {
        ResourceClientSpec spec;
        long               length;
        void*              value;
    };

    struct ResourceApi {
        Status (*queryClientIds)(Display*, long, ResourceClientSpec*, long*, ResourceClientValue**);
        pid_t (*clientPid)(ResourceClientValue*);
        void (*destroyClientIds)(long, ResourceClientValue*);
    };

    std::mutex            g_displaysMutex;
    std::vector<Display*> g_displays;
    XErrorHandler         g_previousErrorHandler = nullptr;

    std::mutex g_gamesMutex;
    struct GameCheck {
        bool     game;
        uint64_t checkedAt;
    };
    std::unordered_map<uint32_t, GameCheck> g_games;

    std::jthread      g_hookThread;
    UniqueFd          g_wakeRead;
    UniqueFd          g_wakeWrite;
    std::atomic<bool> g_hooksReady{false};
    std::atomic<bool> g_hooksOk{false};
    std::atomic<bool> g_cursorBlank{false};

    bool IsOwnDisplay(Display* display) {
        std::lock_guard lock(g_displaysMutex);
        return std::find(g_displays.begin(), g_displays.end(), display) != g_displays.end();
    }

    int OnXError(Display* display, XErrorEvent* error) {
        if (IsOwnDisplay(display)) return 0;
        return g_previousErrorHandler ? g_previousErrorHandler(display, error) : 0;
    }

    struct DisplayCloser {
        void operator()(Display* display) const {
            {
                std::lock_guard lock(g_displaysMutex);
                std::erase(g_displays, display);
            }
            XCloseDisplay(display);
        }
    };

    Display* OpenDisplay() {
        static std::once_flag handlerInstalled;
        std::call_once(handlerInstalled, [] { g_previousErrorHandler = XSetErrorHandler(OnXError); });
        Display* display = XOpenDisplay(nullptr);
        if (display) {
            std::lock_guard lock(g_displaysMutex);
            g_displays.push_back(display);
        }
        return display;
    }

    Display* ThreadDisplay() {
        thread_local const std::unique_ptr<Display, DisplayCloser> display(OpenDisplay());
        return display.get();
    }

    Window Root(Display* display) { return DefaultRootWindow(display); }

    std::optional<unsigned long> ReadCardinal(Display* display, Window window, Atom property, Atom type) {
        Atom           actualType = None;
        int            format     = 0;
        unsigned long  count      = 0;
        unsigned long  remaining  = 0;
        unsigned char* data       = nullptr;
        if (XGetWindowProperty(display, window, property, 0, 1, False, type, &actualType, &format, &count, &remaining,
                               &data) != Success)
            return std::nullopt;
        std::optional<unsigned long> value;
        if (actualType == type && format == 32 && count == 1 && data) value = *reinterpret_cast<unsigned long*>(data);
        if (data) XFree(data);
        return value;
    }

    Window ActiveWindow(Display* display) {
        thread_local const Atom activeAtom = XInternAtom(display, "_NET_ACTIVE_WINDOW", False);
        if (const auto active = ReadCardinal(display, Root(display), activeAtom, XA_WINDOW))
            return static_cast<Window>(*active);

        Window focus  = None;
        int    revert = 0;
        XGetInputFocus(display, &focus, &revert);
        if (focus != None && focus != PointerRoot) return focus;

        Window       root  = None;
        Window       child = None;
        int          rootX = 0, rootY = 0, x = 0, y = 0;
        unsigned int mask = 0;
        if (XQueryPointer(display, Root(display), &root, &child, &rootX, &rootY, &x, &y, &mask)) return child;
        return None;
    }

    const ResourceApi* LoadResourceApi() {
        static const std::optional<ResourceApi> api = []() -> std::optional<ResourceApi> {
            void* library = dlopen("libXRes.so.1", RTLD_NOW | RTLD_LOCAL);
            if (!library) return std::nullopt;
            ResourceApi loaded{};
            loaded.queryClientIds =
                reinterpret_cast<decltype(loaded.queryClientIds)>(dlsym(library, "XResQueryClientIds"));
            loaded.clientPid = reinterpret_cast<decltype(loaded.clientPid)>(dlsym(library, "XResGetClientPid"));
            loaded.destroyClientIds =
                reinterpret_cast<decltype(loaded.destroyClientIds)>(dlsym(library, "XResClientIdsDestroy"));
            if (!loaded.queryClientIds || !loaded.clientPid || !loaded.destroyClientIds) return std::nullopt;
            return loaded;
        }();
        return api ? &*api : nullptr;
    }

    uint32_t ResourcePid(Display* display, Window window) {
        const ResourceApi* api = LoadResourceApi();
        if (!api) return 0;
        ResourceClientSpec   spec{window, kPidMask};
        long                 count  = 0;
        ResourceClientValue* values = nullptr;
        if (api->queryClientIds(display, 1, &spec, &count, &values) != Success) return 0;
        uint32_t pid = 0;
        for (long i = 0; i < count && pid == 0; ++i) {
            const pid_t found = api->clientPid(&values[i]);
            if (found > 0) pid = static_cast<uint32_t>(found);
        }
        api->destroyClientIds(count, values);
        return pid;
    }

    uint32_t WindowPid(Display* display, Window window) {
        struct Cached {
            Window   window    = None;
            uint32_t pid       = 0;
            uint64_t checkedAt = 0;
        };
        thread_local Cached cache;
        const uint64_t      now = TickMs();
        if (cache.window == window && (cache.pid != 0 || now - cache.checkedAt < kPidRetryMs)) return cache.pid;

        thread_local const Atom pidAtom = XInternAtom(display, "_NET_WM_PID", False);
        uint32_t                pid     = 0;
        if (const auto property = ReadCardinal(display, window, pidAtom, XA_CARDINAL))
            pid = static_cast<uint32_t>(*property);
        if (pid == 0) pid = ResourcePid(display, window);
        cache = {window, pid, now};
        return pid;
    }

    std::string ProcPath(uint32_t pid, const char* entry) { return "/proc/" + std::to_string(pid) + "/" + entry; }

    bool RunsJava(uint32_t pid) {
        char          target[PATH_MAX];
        const ssize_t size = readlink(ProcPath(pid, "exe").c_str(), target, sizeof(target) - 1);
        if (size <= 0) return false;
        const std::string_view path(target, static_cast<size_t>(size));
        const size_t           slash = path.find_last_of('/');
        return path.substr(slash == std::string_view::npos ? 0 : slash + 1).starts_with("java");
    }

    bool LoadsLwjgl(uint32_t pid) {
        std::ifstream maps(ProcPath(pid, "maps"));
        for (std::string line; std::getline(maps, line);)
            if (line.find("lwjgl") != std::string::npos) return true;
        return false;
    }

    bool IsGameProcess(uint32_t pid) {
        if (!RunsJava(pid)) return false;
        const uint64_t now = TickMs();
        {
            std::lock_guard lock(g_gamesMutex);
            if (const auto it = g_games.find(pid); it != g_games.end()) {
                const uint64_t recheck = it->second.game ? kGameRecheckMs : kOtherRecheckMs;
                if (now - it->second.checkedAt < recheck) return it->second.game;
            }
        }
        const bool      game = LoadsLwjgl(pid);
        std::lock_guard lock(g_gamesMutex);
        if (g_games.size() > kGameCacheLimit) g_games.clear();
        g_games[pid] = {game, now};
        return game;
    }

    std::optional<unsigned int> PointerMask(Display* display) {
        Window       root  = None;
        Window       child = None;
        int          rootX = 0, rootY = 0, x = 0, y = 0;
        unsigned int mask = 0;
        if (!XQueryPointer(display, Root(display), &root, &child, &rootX, &rootY, &x, &y, &mask)) return std::nullopt;
        return mask;
    }

    bool ButtonsSwapped(Display* display) {
        thread_local bool     swapped   = false;
        thread_local uint64_t checkedAt = 0;
        const uint64_t        now       = TickMs();
        if (checkedAt != 0 && now - checkedAt < kMappingRefreshMs) return swapped;
        std::array<unsigned char, 16> map{};
        const int                     count = XGetPointerMapping(display, map.data(), static_cast<int>(map.size()));
        swapped                             = count >= 3 && (map[0] != kLeftX11Button || map[2] != kRightX11Button);
        checkedAt                           = now;
        return swapped;
    }

    int VkFromKeycode(int keycode) {
        const int code = keycode - kEvdevOffset;
        for (const KeyPosition& key : kKeyPositions)
            if (key.code == code) return key.vk;
        return 0;
    }

    bool IsCharacterKey(int vk) {
        if (vk >= 'A' && vk <= 'Z') return true;
        switch (vk) {
        case keys::kMinus:
        case keys::kEquals:
        case keys::kLeftBracket:
        case keys::kRightBracket:
        case keys::kSemicolon:
        case keys::kQuote:
        case keys::kGrave:
        case keys::kBackslash:
        case keys::kComma:
        case keys::kPeriod:
        case keys::kSlash:
        case keys::kIntlBackslash: return true;
        default:                   return false;
        }
    }

    int KeycodeFromVk(int vk) {
        for (const KeyPosition& key : kKeyPositions)
            if (key.vk == vk) return key.code + kEvdevOffset;
        return 0;
    }

    std::string Latin1ToUpperUtf8(unsigned long symbol) {
        unsigned int c = static_cast<unsigned int>(symbol);
        if (c >= 'a' && c <= 'z')
            c -= 0x20;
        else if (c >= 0xE0 && c <= 0xFE && c != 0xF7)
            c -= 0x20;
        std::string text;
        if (c < 0x80) {
            text += static_cast<char>(c);
        } else {
            text += static_cast<char>(0xC0 | (c >> 6));
            text += static_cast<char>(0x80 | (c & 0x3F));
        }
        return text;
    }

    std::vector<int> InjectedDevices(Display* display) {
        std::vector<int> devices;
        int              count = 0;
        XIDeviceInfo*    info  = XIQueryDevice(display, XIAllDevices, &count);
        for (int i = 0; info && i < count; ++i) {
            const bool slave = info[i].use == XISlavePointer || info[i].use == XISlaveKeyboard;
            if (slave && info[i].name && std::strstr(info[i].name, "XTEST")) devices.push_back(info[i].deviceid);
        }
        if (info) XIFreeDeviceInfo(info);
        return devices;
    }

    void UpdateCursorBlank(Display* display) {
        XFixesCursorImage* image = XFixesGetCursorImage(display);
        if (!image) return;
        const size_t pixels = static_cast<size_t>(image->width) * image->height;
        bool         blank  = true;
        for (size_t i = 0; i < pixels && blank; ++i) blank = ((image->pixels[i] >> 24) & 0xFF) == 0;
        g_cursorBlank = blank;
        XFree(image);
    }

    void OnMouseButton(unsigned int button, bool down) {
        switch (button) {
        case kLeftX11Button:  input::OnButton(true, down); break;
        case kRightX11Button: input::OnButton(false, down); break;
        case kMiddleX11Button:
            down ? input::OnKeyDown(keys::kMiddleButton) : input::OnKeyUp(keys::kMiddleButton);
            break;
        case kBackX11Button:    down ? input::OnKeyDown(keys::kMouse4) : input::OnKeyUp(keys::kMouse4); break;
        case kForwardX11Button: down ? input::OnKeyDown(keys::kMouse5) : input::OnKeyUp(keys::kMouse5); break;
        default:                break;
        }
    }

    void OnRawEvent(int type, const XIRawEvent& event, const std::vector<int>& injected) {
        if (std::find(injected.begin(), injected.end(), event.sourceid) != injected.end()) return;
        switch (type) {
        case XI_RawButtonPress:   OnMouseButton(static_cast<unsigned int>(event.detail), true); break;
        case XI_RawButtonRelease: OnMouseButton(static_cast<unsigned int>(event.detail), false); break;
        case XI_RawKeyPress:
            if (const int vk = VkFromKeycode(event.detail)) input::OnKeyDown(vk);
            break;
        case XI_RawKeyRelease:
            if (const int vk = VkFromKeycode(event.detail)) input::OnKeyUp(vk);
            break;
        default: break;
        }
    }

    bool SelectRawInput(Display* display, int& opcode) {
        int event = 0, error = 0;
        if (!XQueryExtension(display, "XInputExtension", &opcode, &event, &error)) return false;
        int major = 2, minor = 2;
        if (XIQueryVersion(display, &major, &minor) != Success) return false;

        std::array<unsigned char, XIMaskLen(XI_LASTEVENT)> bits{};
        XISetMask(bits.data(), XI_RawKeyPress);
        XISetMask(bits.data(), XI_RawKeyRelease);
        XISetMask(bits.data(), XI_RawButtonPress);
        XISetMask(bits.data(), XI_RawButtonRelease);
        XIEventMask mask{XIAllMasterDevices, static_cast<int>(bits.size()), bits.data()};
        return XISelectEvents(display, Root(display), &mask, 1) == Success;
    }

    void HookThread(std::stop_token stop) {
        Display*   display = ThreadDisplay();
        int        opcode  = 0;
        const bool ok      = display && SelectRawInput(display, opcode);

        int        fixesEvent = 0, fixesError = 0;
        int        fixesMajor = 0, fixesMinor = 0;
        const bool fixes = ok && XFixesQueryExtension(display, &fixesEvent, &fixesError) &&
                           XFixesQueryVersion(display, &fixesMajor, &fixesMinor);
        if (fixes) {
            XFixesSelectCursorInput(display, Root(display), XFixesDisplayCursorNotifyMask);
            UpdateCursorBlank(display);
        }
        const std::vector<int> injected = ok ? InjectedDevices(display) : std::vector<int>{};
        if (display) XFlush(display);

        g_hooksOk    = ok;
        g_hooksReady = true;
        g_hooksReady.notify_one();
        if (!ok) return;

        pollfd watched[2] = {{ConnectionNumber(display), POLLIN, 0}, {g_wakeRead.Get(), POLLIN, 0}};
        while (!stop.stop_requested()) {
            while (XPending(display) > 0) {
                XEvent event;
                XNextEvent(display, &event);
                if (fixes && event.type == fixesEvent + XFixesCursorNotify) {
                    UpdateCursorBlank(display);
                    continue;
                }
                XGenericEventCookie& cookie = event.xcookie;
                if (cookie.type != GenericEvent || cookie.extension != opcode || !XGetEventData(display, &cookie))
                    continue;
                OnRawEvent(cookie.evtype, *static_cast<const XIRawEvent*>(cookie.data), injected);
                XFreeEventData(display, &cookie);
            }
            if (poll(watched, 2, -1) < 0 && errno != EINTR) break;
            if (watched[1].revents) break;
        }
        input::ResetHeld();
    }

    std::filesystem::path HomeDirectory() {
        if (const char* home = std::getenv("HOME"); home && *home) return home;
        if (const passwd* user = getpwuid(getuid()); user && user->pw_dir) return user->pw_dir;
        return {};
    }

    std::filesystem::path XdgDirectory(const char* variable, const char* fallback) {
        if (const char* value = std::getenv(variable); value && *value == '/') return value;
        const std::filesystem::path home = HomeDirectory();
        return home.empty() ? std::filesystem::path{} : home / fallback;
    }

    class Curl {
    public:
        Curl() {
            for (const char* name : {"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.so"})
                if ((library_ = dlopen(name, RTLD_NOW | RTLD_LOCAL))) break;
            if (!library_) return;
            init_    = reinterpret_cast<Init>(dlsym(library_, "curl_easy_init"));
            setopt_  = reinterpret_cast<Setopt>(dlsym(library_, "curl_easy_setopt"));
            perform_ = reinterpret_cast<Perform>(dlsym(library_, "curl_easy_perform"));
            getinfo_ = reinterpret_cast<Getinfo>(dlsym(library_, "curl_easy_getinfo"));
            cleanup_ = reinterpret_cast<Cleanup>(dlsym(library_, "curl_easy_cleanup"));
        }
        ~Curl() {
            if (library_) dlclose(library_);
        }
        Curl(const Curl&)            = delete;
        Curl& operator=(const Curl&) = delete;

        std::optional<std::string> Get(const std::string& url, uint64_t maxBytes, const platform::Progress& progress) {
            if (!init_ || !setopt_ || !perform_ || !getinfo_ || !cleanup_) return std::nullopt;
            void* easy = init_();
            if (!easy) return std::nullopt;
            Transfer transfer{maxBytes, &progress, {}};
            setopt_(easy, kUrl, url.c_str());
            setopt_(easy, kUserAgent, "JAAJ-Clicker");
            setopt_(easy, kFollowLocation, 1L);
            setopt_(easy, kMaxRedirects, 5L);
            setopt_(easy, kProtocols, kHttps);
            setopt_(easy, kRedirectProtocols, kHttps);
            setopt_(easy, kFailOnError, 1L);
            setopt_(easy, kConnectTimeout, 15L);
            setopt_(easy, kLowSpeedLimit, 1L);
            setopt_(easy, kLowSpeedTime, 30L);
            setopt_(easy, kWriteFunction, &Curl::Write);
            setopt_(easy, kWriteData, &transfer);
            const int result = perform_(easy);
            long      status = 0;
            getinfo_(easy, kResponseCode, &status);
            cleanup_(easy);
            if (result != 0 || status != 200) return std::nullopt;
            return std::move(transfer.body);
        }

    private:
        using Init    = void* (*)();
        using Setopt  = int (*)(void*, int, ...);
        using Perform = int (*)(void*);
        using Getinfo = int (*)(void*, int, ...);
        using Cleanup = void (*)(void*);

        struct Transfer {
            uint64_t                  maxBytes;
            const platform::Progress* progress;
            std::string               body;
        };

        static constexpr int  kWriteData         = 10001;
        static constexpr int  kUrl               = 10002;
        static constexpr int  kUserAgent         = 10018;
        static constexpr int  kLowSpeedLimit     = 19;
        static constexpr int  kLowSpeedTime      = 20;
        static constexpr int  kFailOnError       = 45;
        static constexpr int  kFollowLocation    = 52;
        static constexpr int  kMaxRedirects      = 68;
        static constexpr int  kConnectTimeout    = 78;
        static constexpr int  kProtocols         = 181;
        static constexpr int  kRedirectProtocols = 182;
        static constexpr int  kWriteFunction     = 20011;
        static constexpr int  kResponseCode      = 0x200002;
        static constexpr long kHttps             = 2;

        static size_t Write(const char* data, size_t size, size_t count, void* user) {
            auto&        transfer = *static_cast<Transfer*>(user);
            const size_t bytes    = size * count;
            if (transfer.body.size() + bytes > transfer.maxBytes) return 0;
            transfer.body.append(data, bytes);
            if (*transfer.progress && !(*transfer.progress)(transfer.body.size())) return 0;
            return bytes;
        }

        void*   library_ = nullptr;
        Init    init_    = nullptr;
        Setopt  setopt_  = nullptr;
        Perform perform_ = nullptr;
        Getinfo getinfo_ = nullptr;
        Cleanup cleanup_ = nullptr;
    };

    std::filesystem::path ExePath() {
        std::error_code             error;
        const std::filesystem::path path = std::filesystem::read_symlink("/proc/self/exe", error);
        return error ? std::filesystem::path{} : path;
    }

    std::filesystem::path WithSuffix(const std::filesystem::path& path, const char* suffix) {
        std::filesystem::path result = path;
        result += suffix;
        return result;
    }

    std::filesystem::path g_relaunchPath;
}

namespace platform {
    void Initialize() { XInitThreads(); }

    GameWindow ForegroundGame() {
        Display* display = ThreadDisplay();
        if (!display) return {};
        const Window window = ActiveWindow(display);
        if (window == None) return {};
        const uint32_t pid = WindowPid(display, window);
        if (pid == 0 || !IsGameProcess(pid)) return {};
        return {static_cast<uint64_t>(window), pid};
    }

    bool CursorLooksInGame(const GameWindow&) { return g_cursorBlank; }

    void PostClick(const GameWindow& game, bool left, bool down) {
        Display* display = ThreadDisplay();
        if (!display || !game) return;
        const auto window = static_cast<Window>(game.handle);

        Window       root  = None;
        Window       child = None;
        int          rootX = 0, rootY = 0, x = 0, y = 0;
        unsigned int mask = 0;
        XQueryPointer(display, window, &root, &child, &rootX, &rootY, &x, &y, &mask);

        const unsigned int buttonMask = left ? Button1Mask : Button3Mask;
        XEvent             event;
        std::memset(&event, 0, sizeof(event));
        XButtonEvent& button = event.xbutton;
        button.type          = down ? ButtonPress : ButtonRelease;
        button.display       = display;
        button.window        = window;
        button.root          = root;
        button.subwindow     = None;
        button.time          = CurrentTime;
        button.x             = x;
        button.y             = y;
        button.x_root        = rootX;
        button.y_root        = rootY;
        button.state         = down ? (mask & ~buttonMask) : (mask | buttonMask);
        button.button        = left ? Button1 : Button3;
        button.same_screen   = True;
        XSendEvent(display, window, False, down ? ButtonPressMask : ButtonReleaseMask, &event);
        XFlush(display);
    }

    bool PhysicalButtonDown(bool left) {
        Display* display = ThreadDisplay();
        if (!display || ButtonsSwapped(display)) return true;
        const std::optional<unsigned int> mask = PointerMask(display);
        return !mask || (*mask & (left ? Button1Mask : Button3Mask)) != 0;
    }

    bool ShiftDown() {
        Display* display = ThreadDisplay();
        return display && (PointerMask(display).value_or(0) & ShiftMask) != 0;
    }

    void MoveCursorBy(int dx, int dy) {
        Display* display = ThreadDisplay();
        if (!display) return;
        XTestFakeRelativeMotionEvent(display, dx, dy, CurrentTime);
        XFlush(display);
    }

    void PrioritizeCurrentThread() { prctl(PR_SET_TIMERSLACK, 1UL, 0UL, 0UL, 0UL); }

    std::vector<uint32_t> GameProcesses() {
        std::vector<uint32_t> pids;
        DIR*                  proc = opendir("/proc");
        if (!proc) return pids;
        const auto self = static_cast<uint32_t>(getpid());
        while (const dirent* entry = readdir(proc)) {
            char*               end = nullptr;
            const unsigned long pid = std::strtoul(entry->d_name, &end, 10);
            if (pid == 0 || *end != '\0' || pid == self || pid > UINT32_MAX) continue;
            if (IsGameProcess(static_cast<uint32_t>(pid))) pids.push_back(static_cast<uint32_t>(pid));
        }
        closedir(proc);
        return pids;
    }

    bool StartInputHooks() {
        int ends[2] = {-1, -1};
        if (pipe(ends) != 0) return false;
        g_wakeRead   = UniqueFd(ends[0]);
        g_wakeWrite  = UniqueFd(ends[1]);
        g_hooksReady = false;
        g_hookThread = std::jthread(HookThread);
        g_hooksReady.wait(false);
        return g_hooksOk;
    }

    void StopInputHooks() {
        if (!g_hookThread.joinable()) return;
        g_hookThread.request_stop();
        const char                     wake    = 1;
        [[maybe_unused]] const ssize_t written = write(g_wakeWrite.Get(), &wake, 1);
        g_hookThread.join();
        g_wakeRead.Reset();
        g_wakeWrite.Reset();
    }

    bool MissingPermissions() { return false; }

    std::string CharacterKeyLabel(int vk) {
        if (!IsCharacterKey(vk)) return {};
        Display*  display = ThreadDisplay();
        const int keycode = KeycodeFromVk(vk);
        if (!display || keycode == 0) return {};
        const KeySym symbol = XkbKeycodeToKeysym(display, static_cast<KeyCode>(keycode), 0, 0);
        if (symbol <= 0x20 || symbol > 0xFF || (symbol >= 0x7F && symbol <= 0xA0)) return {};
        return Latin1ToUpperUtf8(symbol);
    }

    std::string SystemKeyName(int) { return {}; }

    std::filesystem::path ConfigPath() {
        const std::filesystem::path base = XdgDirectory("XDG_CONFIG_HOME", ".config");
        return base.empty() ? std::filesystem::path("config.ini") : base / "jaaj-clicker" / "config.ini";
    }

    std::filesystem::path LegacyConfigPath() { return {}; }

    std::filesystem::path CacheDirectory() {
        const std::filesystem::path base = XdgDirectory("XDG_CACHE_HOME", ".cache");
        return base.empty() ? std::filesystem::path{} : base / "jaaj-clicker";
    }

    void OpenFolder(const std::filesystem::path& folder) {
        std::string          program = "xdg-open";
        std::string          target  = folder.string();
        std::array<char*, 3> argv{program.data(), target.data(), nullptr};
        pid_t                child = 0;
        if (posix_spawnp(&child, program.c_str(), nullptr, nullptr, argv.data(), environ) != 0) return;
        std::thread([child] {
            int status = 0;
            waitpid(child, &status, 0);
        }).detach();
    }

    bool PrefersFrench() {
        for (const char* variable : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
            const char* value = std::getenv(variable);
            if (value && *value) return std::string_view(value).starts_with("fr");
        }
        return false;
    }

    std::optional<std::string> HttpGet(const std::string& url, uint64_t maxBytes, const Progress& progress) {
        Curl curl;
        return curl.Get(url, maxBytes, progress);
    }

    const char* UpdateAssetName() { return "jaaj-clicker"; }

    bool InstallUpdate(const std::string& bytes) {
        const std::filesystem::path exe   = ExePath();
        const std::filesystem::path fresh = WithSuffix(exe, ".new");
        if (exe.empty()) return false;
        {
            std::ofstream file(fresh, std::ios::binary | std::ios::trunc);
            if (!file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())) || !file.flush()) return false;
        }
        std::error_code error;
        std::filesystem::permissions(fresh,
                                     std::filesystem::perms::owner_all | std::filesystem::perms::group_read |
                                         std::filesystem::perms::group_exec | std::filesystem::perms::others_read |
                                         std::filesystem::perms::others_exec,
                                     error);
        if (!error) std::filesystem::rename(fresh, exe, error);
        if (error) {
            std::filesystem::remove(fresh, error);
            return false;
        }
        g_relaunchPath = exe;
        return true;
    }

    bool RemoveUpdateLeftovers() {
        const std::filesystem::path exe = ExePath();
        std::error_code             error;
        if (!exe.empty()) std::filesystem::remove(WithSuffix(exe, ".new"), error);
        return true;
    }

    void Relaunch() {
        if (g_relaunchPath.empty()) return;
        std::string          program = g_relaunchPath.string();
        std::array<char*, 2> argv{program.data(), nullptr};
        execv(program.c_str(), argv.data());
    }
}
