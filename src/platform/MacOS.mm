#include "platform/Platform.h"

#include "core/Input.h"
#include "core/Keys.h"
#include "core/Timer.h"

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>
#include <IOKit/hidsystem/IOLLEvent.h>
#include <crt_externs.h>
#include <libproc.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/proc_info.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stop_token>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace {
    constexpr uint64_t kGameRecheckMs    = 5000;
    constexpr uint64_t kOtherRecheckMs   = 2000;
    constexpr uint64_t kSwapRefreshMs    = 2000;
    constexpr size_t   kGameCacheLimit   = 256;
    constexpr size_t   kMaxRegionScan    = 20000;
    constexpr int64_t  kInjectedMark     = 0x4A41414A;
    constexpr int64_t  kMiddleMacButton  = 2;
    constexpr int64_t  kBackMacButton    = 3;
    constexpr int64_t  kForwardMacButton = 4;
    constexpr double   kTapSliceSeconds  = 0.5;
    constexpr int      kContextMenuKey   = 0x6E;

    struct KeyPosition {
        int code;
        int vk;
    };

    constexpr KeyPosition kKeyPositions[] = {
        {kVK_ANSI_A, 'A'},
        {kVK_ANSI_B, 'B'},
        {kVK_ANSI_C, 'C'},
        {kVK_ANSI_D, 'D'},
        {kVK_ANSI_E, 'E'},
        {kVK_ANSI_F, 'F'},
        {kVK_ANSI_G, 'G'},
        {kVK_ANSI_H, 'H'},
        {kVK_ANSI_I, 'I'},
        {kVK_ANSI_J, 'J'},
        {kVK_ANSI_K, 'K'},
        {kVK_ANSI_L, 'L'},
        {kVK_ANSI_M, 'M'},
        {kVK_ANSI_N, 'N'},
        {kVK_ANSI_O, 'O'},
        {kVK_ANSI_P, 'P'},
        {kVK_ANSI_Q, 'Q'},
        {kVK_ANSI_R, 'R'},
        {kVK_ANSI_S, 'S'},
        {kVK_ANSI_T, 'T'},
        {kVK_ANSI_U, 'U'},
        {kVK_ANSI_V, 'V'},
        {kVK_ANSI_W, 'W'},
        {kVK_ANSI_X, 'X'},
        {kVK_ANSI_Y, 'Y'},
        {kVK_ANSI_Z, 'Z'},
        {kVK_ANSI_0, '0'},
        {kVK_ANSI_1, '1'},
        {kVK_ANSI_2, '2'},
        {kVK_ANSI_3, '3'},
        {kVK_ANSI_4, '4'},
        {kVK_ANSI_5, '5'},
        {kVK_ANSI_6, '6'},
        {kVK_ANSI_7, '7'},
        {kVK_ANSI_8, '8'},
        {kVK_ANSI_9, '9'},
        {kVK_ANSI_Minus, keys::kMinus},
        {kVK_ANSI_Equal, keys::kEquals},
        {kVK_ANSI_LeftBracket, keys::kLeftBracket},
        {kVK_ANSI_RightBracket, keys::kRightBracket},
        {kVK_ANSI_Semicolon, keys::kSemicolon},
        {kVK_ANSI_Quote, keys::kQuote},
        {kVK_ANSI_Grave, keys::kGrave},
        {kVK_ANSI_Backslash, keys::kBackslash},
        {kVK_ANSI_Comma, keys::kComma},
        {kVK_ANSI_Period, keys::kPeriod},
        {kVK_ANSI_Slash, keys::kSlash},
        {kVK_ISO_Section, keys::kIntlBackslash},
        {kVK_Return, keys::kEnter},
        {kVK_ANSI_KeypadEnter, keys::kEnter},
        {kVK_Tab, keys::kTab},
        {kVK_Space, keys::kSpace},
        {kVK_Delete, keys::kBackspace},
        {kVK_ForwardDelete, keys::kDelete},
        {kVK_Escape, keys::kEscape},
        {kVK_Help, keys::kInsert},
        {kVK_Home, keys::kHome},
        {kVK_End, keys::kEnd},
        {kVK_PageUp, keys::kPageUp},
        {kVK_PageDown, keys::kPageDown},
        {kVK_LeftArrow, keys::kLeft},
        {kVK_RightArrow, keys::kRight},
        {kVK_UpArrow, keys::kUp},
        {kVK_DownArrow, keys::kDown},
        {kVK_Shift, keys::kLeftShift},
        {kVK_RightShift, keys::kRightShift},
        {kVK_Control, keys::kLeftControl},
        {kVK_RightControl, keys::kRightControl},
        {kVK_Option, keys::kLeftAlt},
        {kVK_RightOption, keys::kRightAlt},
        {kVK_Command, keys::kLeftWin},
        {kVK_RightCommand, keys::kRightWin},
        {kVK_CapsLock, keys::kCapsLock},
        {kContextMenuKey, keys::kMenu},
        {kVK_ANSI_KeypadClear, keys::kNumLock},
        {kVK_ANSI_Keypad0, keys::kNumpad0},
        {kVK_ANSI_Keypad1, keys::kNumpad0 + 1},
        {kVK_ANSI_Keypad2, keys::kNumpad0 + 2},
        {kVK_ANSI_Keypad3, keys::kNumpad0 + 3},
        {kVK_ANSI_Keypad4, keys::kNumpad0 + 4},
        {kVK_ANSI_Keypad5, keys::kNumpad0 + 5},
        {kVK_ANSI_Keypad6, keys::kNumpad0 + 6},
        {kVK_ANSI_Keypad7, keys::kNumpad0 + 7},
        {kVK_ANSI_Keypad8, keys::kNumpad0 + 8},
        {kVK_ANSI_Keypad9, keys::kNumpad9},
        {kVK_ANSI_KeypadMultiply, keys::kMultiply},
        {kVK_ANSI_KeypadPlus, keys::kAdd},
        {kVK_ANSI_KeypadMinus, keys::kSubtract},
        {kVK_ANSI_KeypadDecimal, keys::kDecimal},
        {kVK_ANSI_KeypadDivide, keys::kDivide},
        {kVK_F1, keys::kF1},
        {kVK_F2, keys::kF1 + 1},
        {kVK_F3, keys::kF1 + 2},
        {kVK_F4, keys::kF1 + 3},
        {kVK_F5, keys::kF1 + 4},
        {kVK_F6, keys::kF1 + 5},
        {kVK_F7, keys::kF1 + 6},
        {kVK_F8, keys::kF1 + 7},
        {kVK_F9, keys::kF1 + 8},
        {kVK_F10, keys::kF1 + 9},
        {kVK_F11, keys::kF1 + 10},
        {kVK_F12, keys::kF1 + 11},
        {kVK_F13, keys::kF1 + 12},
        {kVK_F14, keys::kF1 + 13},
        {kVK_F15, keys::kF1 + 14},
        {kVK_F16, keys::kF1 + 15},
        {kVK_F17, keys::kF1 + 16},
        {kVK_F18, keys::kF1 + 17},
        {kVK_F19, keys::kF1 + 18},
        {kVK_F20, keys::kF1 + 19},
    };

    struct ModifierFlag {
        int      code;
        uint64_t mask;
    };

    constexpr ModifierFlag kModifierFlags[] = {
        {kVK_Shift, NX_DEVICELSHIFTKEYMASK}, {kVK_RightShift, NX_DEVICERSHIFTKEYMASK},
        {kVK_Control, NX_DEVICELCTLKEYMASK}, {kVK_RightControl, NX_DEVICERCTLKEYMASK},
        {kVK_Option, NX_DEVICELALTKEYMASK},  {kVK_RightOption, NX_DEVICERALTKEYMASK},
        {kVK_Command, NX_DEVICELCMDKEYMASK}, {kVK_RightCommand, NX_DEVICERCMDKEYMASK},
    };

    struct GameCheck {
        bool     game      = false;
        uint64_t checkedAt = 0;
    };

    std::atomic<pid_t>                   g_frontPid{0};
    id                                   g_frontObserver = nil;
    id                                   g_activity      = nil;
    std::mutex                           g_gamesMutex;
    std::unordered_map<pid_t, GameCheck> g_games;
    std::atomic<bool>                    g_cursorDetached{false};
    std::atomic<bool>                    g_hooksReady{false};
    std::atomic<bool>                    g_hooksOk{false};
    std::atomic<CFMachPortRef>           g_tap{nullptr};
    std::atomic<CFRunLoopRef>            g_tapLoop{nullptr};
    std::jthread                         g_hookThread;

    CGEventSourceRef PrivateSource() {
        static CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStatePrivate);
        return source;
    }

    CGPoint CursorLocation() {
        CGEventRef probe = CGEventCreate(nullptr);
        if (!probe) return CGPointZero;
        const CGPoint location = CGEventGetLocation(probe);
        CFRelease(probe);
        return location;
    }

    std::string ProcessPath(pid_t pid) {
        char path[PROC_PIDPATHINFO_MAXSIZE] = {};
        if (proc_pidpath(pid, path, sizeof(path)) <= 0) return {};
        return path;
    }

    bool RunsJava(pid_t pid) {
        const std::string      path  = ProcessPath(pid);
        const std::string_view view  = path;
        const size_t           slash = view.find_last_of('/');
        return !path.empty() && view.substr(slash == std::string_view::npos ? 0 : slash + 1).starts_with("java");
    }

    bool OpensLwjgl(pid_t pid) {
        const int bytes = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, nullptr, 0);
        if (bytes <= 0) return false;
        std::vector<proc_fdinfo> fds(static_cast<size_t>(bytes) / sizeof(proc_fdinfo) + 16);
        const int                filled =
            proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fds.data(), static_cast<int>(fds.size() * sizeof(proc_fdinfo)));
        if (filled <= 0) return false;
        const size_t count = static_cast<size_t>(filled) / sizeof(proc_fdinfo);
        for (size_t i = 0; i < count; ++i) {
            if (fds[i].proc_fdtype != PROX_FDTYPE_VNODE) continue;
            vnode_fdinfowithpath info{};
            if (proc_pidfdinfo(pid, fds[i].proc_fd, PROC_PIDFDVNODEPATHINFO, &info, sizeof(info)) !=
                static_cast<int>(sizeof(info)))
                continue;
            if (std::strstr(info.pvip.vip_path, "lwjgl")) return true;
        }
        return false;
    }

    bool MapsLwjgl(pid_t pid) {
        uint64_t address = 0;
        for (size_t i = 0; i < kMaxRegionScan; ++i) {
            proc_regionwithpathinfo region{};
            if (proc_pidinfo(pid, PROC_PIDREGIONPATHINFO, address, &region, sizeof(region)) !=
                static_cast<int>(sizeof(region)))
                return false;
            if (std::strstr(region.prp_vip.vip_path, "lwjgl")) return true;
            const uint64_t next = region.prp_prinfo.pri_address + region.prp_prinfo.pri_size;
            if (next <= address) return false;
            address = next;
        }
        return false;
    }

    bool IsGameProcess(pid_t pid) {
        if (pid <= 0) return false;
        const uint64_t now = TickMs();
        {
            std::lock_guard lock(g_gamesMutex);
            if (const auto it = g_games.find(pid); it != g_games.end()) {
                const uint64_t recheck = it->second.game ? kGameRecheckMs : kOtherRecheckMs;
                if (now - it->second.checkedAt < recheck) return it->second.game;
            }
        }
        const bool      game = RunsJava(pid) && (OpensLwjgl(pid) || MapsLwjgl(pid));
        std::lock_guard lock(g_gamesMutex);
        if (g_games.size() > kGameCacheLimit) g_games.clear();
        g_games[pid] = {game, now};
        return game;
    }

    bool ButtonsSwapped() {
        static std::atomic<bool>     swapped{false};
        static std::atomic<uint64_t> checkedAt{0};
        const uint64_t               now = TickMs();
        if (checkedAt != 0 && now - checkedAt < kSwapRefreshMs) return swapped;
        Boolean       valid = false;
        const Boolean value = CFPreferencesGetAppBooleanValue(CFSTR("com.apple.mouse.swapLeftRightButton"),
                                                              kCFPreferencesAnyApplication, &valid);
        swapped             = valid && value;
        checkedAt           = now;
        return swapped;
    }

    bool IsWindowServer(pid_t pid) {
        static std::atomic<pid_t> known{0};
        if (pid == known) return true;
        char name[64] = {};
        if (proc_name(pid, name, sizeof(name)) <= 0 || std::strcmp(name, "WindowServer") != 0) return false;
        known = pid;
        return true;
    }

    bool IsSynthetic(CGEventRef event) {
        if (CGEventGetIntegerValueField(event, kCGEventSourceUserData) == kInjectedMark) return true;
        const auto source = static_cast<pid_t>(CGEventGetIntegerValueField(event, kCGEventSourceUnixProcessID));
        return source != 0 && !IsWindowServer(source);
    }

    int VkFromCode(int64_t code) {
        for (const KeyPosition& key : kKeyPositions)
            if (key.code == code) return key.vk;
        return 0;
    }

    int CodeFromVk(int vk) {
        for (const KeyPosition& key : kKeyPositions)
            if (key.vk == vk) return key.code;
        return -1;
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

    void PressKey(int vk, bool down) {
        if (vk == 0) return;
        if (down)
            input::OnKeyDown(vk);
        else
            input::OnKeyUp(vk);
    }

    void OnFlagsChanged(CGEventRef event) {
        const int64_t  code  = CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode);
        const uint64_t flags = CGEventGetFlags(event);
        if (code == kVK_CapsLock) {
            PressKey(keys::kCapsLock, true);
            PressKey(keys::kCapsLock, false);
            return;
        }
        for (const ModifierFlag& modifier : kModifierFlags)
            if (modifier.code == code) PressKey(VkFromCode(code), (flags & modifier.mask) != 0);
    }

    void OnOtherButton(CGEventRef event, bool down) {
        switch (CGEventGetIntegerValueField(event, kCGMouseEventButtonNumber)) {
        case kMiddleMacButton:  PressKey(keys::kMiddleButton, down); break;
        case kBackMacButton:    PressKey(keys::kMouse4, down); break;
        case kForwardMacButton: PressKey(keys::kMouse5, down); break;
        default:                break;
        }
    }

    bool OnDisplayEdge(CGPoint location) {
        CGDirectDisplayID display = 0;
        uint32_t          count   = 0;
        if (CGGetDisplaysWithPoint(location, 1, &display, &count) != kCGErrorSuccess || count == 0) return true;
        const CGRect bounds = CGDisplayBounds(display);
        return location.x <= CGRectGetMinX(bounds) || location.y <= CGRectGetMinY(bounds) ||
               location.x >= CGRectGetMaxX(bounds) - 1.0 || location.y >= CGRectGetMaxY(bounds) - 1.0;
    }

    void OnMouseMoved(CGEventRef event) {
        static CGPoint last     = CGPointZero;
        const CGPoint  location = CGEventGetLocation(event);
        const int64_t  dx       = CGEventGetIntegerValueField(event, kCGMouseEventDeltaX);
        const int64_t  dy       = CGEventGetIntegerValueField(event, kCGMouseEventDeltaY);
        if ((dx != 0 || dy != 0) && !OnDisplayEdge(location)) g_cursorDetached = CGPointEqualToPoint(location, last);
        last = location;
    }

    CGEventRef TapCallback(CGEventTapProxy, CGEventType type, CGEventRef event, void*) {
        if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
            if (CFMachPortRef tap = g_tap.load()) CGEventTapEnable(tap, true);
            input::ResetHeld();
            return event;
        }
        if (IsSynthetic(event)) return event;

        switch (type) {
        case kCGEventLeftMouseDown:  input::OnButton(true, true); break;
        case kCGEventLeftMouseUp:    input::OnButton(true, false); break;
        case kCGEventRightMouseDown: input::OnButton(false, true); break;
        case kCGEventRightMouseUp:   input::OnButton(false, false); break;
        case kCGEventOtherMouseDown: OnOtherButton(event, true); break;
        case kCGEventOtherMouseUp:   OnOtherButton(event, false); break;
        case kCGEventKeyDown:
            PressKey(VkFromCode(CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode)), true);
            break;
        case kCGEventKeyUp:
            PressKey(VkFromCode(CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode)), false);
            break;
        case kCGEventFlagsChanged:      OnFlagsChanged(event); break;
        case kCGEventMouseMoved:
        case kCGEventLeftMouseDragged:
        case kCGEventRightMouseDragged:
        case kCGEventOtherMouseDragged: OnMouseMoved(event); break;
        default:                        break;
        }
        return event;
    }

    CGEventMask TapMask() {
        CGEventMask mask = 0;
        for (CGEventType type :
             {kCGEventLeftMouseDown, kCGEventLeftMouseUp, kCGEventRightMouseDown, kCGEventRightMouseUp,
              kCGEventOtherMouseDown, kCGEventOtherMouseUp, kCGEventKeyDown, kCGEventKeyUp, kCGEventFlagsChanged,
              kCGEventMouseMoved, kCGEventLeftMouseDragged, kCGEventRightMouseDragged, kCGEventOtherMouseDragged})
            mask |= CGEventMaskBit(type);
        return mask;
    }

    void HookThread(std::stop_token stop) {
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
        CFMachPortRef tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionListenOnly,
                                             TapMask(), TapCallback, nullptr);
        CFRunLoopSourceRef source = tap ? CFMachPortCreateRunLoopSource(kCFAllocatorDefault, tap, 0) : nullptr;
        const bool         ok     = tap && source;
        if (ok) {
            g_tap     = tap;
            g_tapLoop = CFRunLoopGetCurrent();
            CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopCommonModes);
            CGEventTapEnable(tap, true);
        }
        g_hooksOk    = ok;
        g_hooksReady = true;
        g_hooksReady.notify_one();

        while (ok && !stop.stop_requested()) CFRunLoopRunInMode(kCFRunLoopDefaultMode, kTapSliceSeconds, false);

        g_tapLoop = nullptr;
        g_tap     = nullptr;
        if (source) {
            CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopCommonModes);
            CFRelease(source);
        }
        if (tap) {
            CGEventTapEnable(tap, false);
            CFMachPortInvalidate(tap);
            CFRelease(tap);
        }
        input::ResetHeld();
    }

    std::filesystem::path UserDirectory(NSSearchPathDirectory directory) {
        @autoreleasepool {
            NSArray<NSString*>* paths = NSSearchPathForDirectoriesInDomains(directory, NSUserDomainMask, YES);
            if (paths.count == 0) return {};
            return std::filesystem::path(paths.firstObject.fileSystemRepresentation) / "JAAJ Clicker";
        }
    }

    std::string g_relaunchPath;

    std::filesystem::path WithSuffix(const std::filesystem::path& path, const char* suffix) {
        std::filesystem::path result = path;
        result += suffix;
        return result;
    }

    bool Unzip(const std::filesystem::path& archive, const std::filesystem::path& folder) {
        std::string          program = "/usr/bin/ditto";
        std::string          extract = "-x";
        std::string          keep    = "-k";
        std::string          source  = archive.string();
        std::string          target  = folder.string();
        std::array<char*, 6> argv{program.data(), extract.data(), keep.data(), source.data(), target.data(), nullptr};
        pid_t                child = 0;
        if (posix_spawn(&child, program.c_str(), nullptr, nullptr, argv.data(), *_NSGetEnviron()) != 0) return false;
        int status = 0;
        while (waitpid(child, &status, 0) < 0)
            if (errno != EINTR) return false;
        return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }

    bool SwapBundle(const std::filesystem::path& bundle, const std::filesystem::path& fresh) {
        const std::filesystem::path old = WithSuffix(bundle, ".old");
        std::error_code             error;
        std::filesystem::remove_all(old, error);
        std::filesystem::rename(bundle, old, error);
        if (error) return false;
        std::filesystem::rename(fresh, bundle, error);
        if (error) {
            std::filesystem::rename(old, bundle, error);
            return false;
        }
        std::filesystem::remove_all(old, error);
        return true;
    }
}

namespace platform {
    void Initialize() {
        @autoreleasepool {
            g_activity             = [[NSProcessInfo processInfo]
                beginActivityWithOptions:(NSActivityUserInitiated | NSActivityLatencyCritical)
                                  reason:@"Clicks need precise timers"];
            NSWorkspace* workspace = [NSWorkspace sharedWorkspace];
            g_frontPid             = workspace.frontmostApplication.processIdentifier;
            g_frontObserver        = [workspace.notificationCenter
                addObserverForName:NSWorkspaceDidActivateApplicationNotification
                            object:nil
                             queue:nil
                        usingBlock:^(NSNotification* note) {
                          NSRunningApplication* app = note.userInfo[NSWorkspaceApplicationKey];
                          g_frontPid                = app ? app.processIdentifier : 0;
                        }];
        }
    }

    GameWindow ForegroundGame() {
        const pid_t pid = g_frontPid;
        if (pid <= 0 || pid == getpid() || !IsGameProcess(pid)) return {};
        return {static_cast<uint64_t>(pid), static_cast<uint32_t>(pid)};
    }

    bool CursorLooksInGame(const GameWindow&) { return g_cursorDetached; }

    void PostClick(const GameWindow& game, bool left, bool down) {
        if (!game) return;
        const CGEventType type  = left ? (down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp)
                                       : (down ? kCGEventRightMouseDown : kCGEventRightMouseUp);
        CGEventRef        event = CGEventCreateMouseEvent(PrivateSource(), type, CursorLocation(),
                                                   left ? kCGMouseButtonLeft : kCGMouseButtonRight);
        if (!event) return;
        CGEventSetIntegerValueField(event, kCGMouseEventClickState, 1);
        CGEventSetIntegerValueField(event, kCGEventSourceUserData, kInjectedMark);
        CGEventPostToPid(static_cast<pid_t>(game.pid), event);
        CFRelease(event);
    }

    bool PhysicalButtonDown(bool left) {
        if (ButtonsSwapped()) return true;
        return CGEventSourceButtonState(kCGEventSourceStateHIDSystemState,
                                        left ? kCGMouseButtonLeft : kCGMouseButtonRight);
    }

    bool ShiftDown() {
        return (CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState) & kCGEventFlagMaskShift) != 0;
    }

    void MoveCursorBy(int dx, int dy) {
        const CGPoint from = CursorLocation();
        const CGPoint to   = CGPointMake(from.x + dx, from.y + dy);

        CGEventType   type   = kCGEventMouseMoved;
        CGMouseButton button = kCGMouseButtonLeft;
        if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonLeft)) {
            type = kCGEventLeftMouseDragged;
        } else if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonRight)) {
            type   = kCGEventRightMouseDragged;
            button = kCGMouseButtonRight;
        }

        CGEventRef event = CGEventCreateMouseEvent(PrivateSource(), type, to, button);
        if (!event) return;
        CGEventSetIntegerValueField(event, kCGMouseEventDeltaX, dx);
        CGEventSetIntegerValueField(event, kCGMouseEventDeltaY, dy);
        CGEventSetIntegerValueField(event, kCGEventSourceUserData, kInjectedMark);
        CGEventPost(kCGHIDEventTap, event);
        CFRelease(event);
    }

    void PrioritizeCurrentThread() { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); }

    std::vector<uint32_t> GameProcesses() {
        std::vector<uint32_t> found;
        const int             capacity = proc_listallpids(nullptr, 0);
        if (capacity <= 0) return found;
        std::vector<pid_t> pids(static_cast<size_t>(capacity) + 64);
        const int          count = proc_listallpids(pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
        const pid_t        self  = getpid();
        for (int i = 0; i < count && i < static_cast<int>(pids.size()); ++i)
            if (pids[i] > 0 && pids[i] != self && IsGameProcess(pids[i]))
                found.push_back(static_cast<uint32_t>(pids[i]));
        return found;
    }

    bool StartInputHooks() {
        if (!CGPreflightListenEventAccess()) CGRequestListenEventAccess();
        if (!CGPreflightPostEventAccess()) CGRequestPostEventAccess();
        g_hooksReady = false;
        g_hookThread = std::jthread(HookThread);
        g_hooksReady.wait(false);
        return g_hooksOk;
    }

    void StopInputHooks() {
        if (!g_hookThread.joinable()) return;
        g_hookThread.request_stop();
        if (CFRunLoopRef loop = g_tapLoop.load()) CFRunLoopStop(loop);
        g_hookThread.join();
    }

    bool MissingPermissions() { return !CGPreflightListenEventAccess() || !CGPreflightPostEventAccess(); }

    std::string CharacterKeyLabel(int vk) {
        if (!IsCharacterKey(vk) || ![NSThread isMainThread]) return {};
        const int code = CodeFromVk(vk);
        if (code < 0) return {};

        TISInputSourceRef source = TISCopyCurrentKeyboardLayoutInputSource();
        if (!source) return {};
        std::string label;
        const auto  data = static_cast<CFDataRef>(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData));
        if (data) {
            const auto*    layout   = reinterpret_cast<const UCKeyboardLayout*>(CFDataGetBytePtr(data));
            UInt32         dead     = 0;
            UniChar        chars[4] = {};
            UniCharCount   length   = 0;
            const OSStatus status =
                UCKeyTranslate(layout, static_cast<UInt16>(code), kUCKeyActionDisplay, 0, LMGetKbdType(),
                               kUCKeyTranslateNoDeadKeysMask, &dead, 4, &length, chars);
            if (status == noErr && length > 0 && chars[0] > 0x20 && chars[0] != 0x7F) {
                @autoreleasepool {
                    NSString* text = [[NSString stringWithCharacters:chars length:length] uppercaseString];
                    if (const char* utf8 = text.UTF8String) label = utf8;
                }
            }
        }
        CFRelease(source);
        return label;
    }

    std::string SystemKeyName(int) { return {}; }

    std::filesystem::path ConfigPath() {
        const std::filesystem::path base = UserDirectory(NSApplicationSupportDirectory);
        return base.empty() ? std::filesystem::path("config.ini") : base / "config.ini";
    }

    std::filesystem::path LegacyConfigPath() { return {}; }

    std::filesystem::path CacheDirectory() { return UserDirectory(NSCachesDirectory); }

    void OpenFolder(const std::filesystem::path& folder) {
        @autoreleasepool {
            NSString* text = [NSString stringWithUTF8String:folder.c_str()];
            if (text) [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:text isDirectory:YES]];
        }
    }

    bool PrefersFrench() {
        @autoreleasepool {
            NSArray<NSString*>* languages = [NSLocale preferredLanguages];
            return languages.count > 0 && [languages.firstObject hasPrefix:@"fr"];
        }
    }

    std::optional<std::string> HttpGet(const std::string& url, uint64_t maxBytes, const Progress& progress) {
        @autoreleasepool {
            NSString* text   = [NSString stringWithUTF8String:url.c_str()];
            NSURL*    target = text ? [NSURL URLWithString:text] : nil;
            if (!target || ![target.scheme isEqualToString:@"https"]) return std::nullopt;
            NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:target
                                                                   cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                               timeoutInterval:30];
            [request setValue:@"JAAJ-Clicker" forHTTPHeaderField:@"User-Agent"];

            __block NSData*       body   = nil;
            __block NSInteger     status = 0;
            dispatch_semaphore_t  done   = dispatch_semaphore_create(0);
            NSURLSessionDataTask* task   = [[NSURLSession sharedSession]
                dataTaskWithRequest:request
                  completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
                    if (!error && [response isKindOfClass:[NSHTTPURLResponse class]]) {
                        status = ((NSHTTPURLResponse*)response).statusCode;
                        body   = data;
                    }
                    dispatch_semaphore_signal(done);
                  }];
            [task resume];
            while (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) != 0) {
                const auto received = static_cast<uint64_t>(std::max<int64_t>(task.countOfBytesReceived, 0));
                if (received > maxBytes || (progress && !progress(received))) [task cancel];
            }
            if (status != 200 || !body || body.length > maxBytes) return std::nullopt;
            return std::string(static_cast<const char*>(body.bytes), body.length);
        }
    }

    const char* UpdateAssetName() { return "JAAJ-Clicker-macOS.zip"; }

    bool InstallUpdate(const std::string& bytes) {
        @autoreleasepool {
            const std::filesystem::path bundle = [[NSBundle mainBundle] bundlePath].UTF8String;
            const std::string           exe    = [[NSBundle mainBundle] executablePath].UTF8String;
            if (bundle.extension() != ".app" || exe.empty()) return false;

            const std::filesystem::path staging = bundle.parent_path() / ".JAAJ Clicker update";
            const std::filesystem::path archive = staging / "update.zip";
            std::error_code             error;
            std::filesystem::remove_all(staging, error);
            std::filesystem::create_directories(staging, error);
            {
                std::ofstream file(archive, std::ios::binary | std::ios::trunc);
                if (!file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())) || !file.flush())
                    return false;
            }
            const std::filesystem::path fresh = staging / bundle.filename();
            const bool                  installed =
                Unzip(archive, staging) && std::filesystem::exists(fresh, error) && SwapBundle(bundle, fresh);
            std::filesystem::remove_all(staging, error);
            if (installed) g_relaunchPath = exe;
            return installed;
        }
    }

    bool RemoveUpdateLeftovers() {
        @autoreleasepool {
            const std::filesystem::path bundle = [[NSBundle mainBundle] bundlePath].UTF8String;
            std::error_code             error;
            if (bundle.extension() == ".app") {
                std::filesystem::remove_all(bundle.parent_path() / ".JAAJ Clicker update", error);
                std::filesystem::remove_all(WithSuffix(bundle, ".old"), error);
            }
            return true;
        }
    }

    void Relaunch() {
        if (g_relaunchPath.empty()) return;
        std::string          program = g_relaunchPath;
        std::array<char*, 2> argv{program.data(), nullptr};
        execv(program.c_str(), argv.data());
    }
}
