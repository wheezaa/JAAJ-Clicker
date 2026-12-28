#include "core/Input.h"

#include <atomic>
#include <bitset>
#include <cstdio>
#include <string>

#include "core/Keys.h"
#include "core/Profiles.h"
#include "core/State.h"
#include "core/Target.h"
#include "platform/Platform.h"

namespace {
    std::bitset<256> g_keyDown;

    std::atomic<int>* KeyFor(BindTarget target) {
        switch (target) {
        case BindTarget::Left:    return &state::leftKey;
        case BindTarget::Right:   return &state::rightKey;
        case BindTarget::Profile: return &state::profileKey;
        default:                  return nullptr;
        }
    }

    void Bind(BindTarget target, int vk) {
        std::atomic<int>* mine = KeyFor(target);
        if (!mine || vk == keys::kEscape) {
            state::binding = BindTarget::None;
            return;
        }
        if (vk == keys::kDelete || vk == keys::kBackspace) {
            *mine          = 0;
            state::binding = BindTarget::None;
            return;
        }

        for (const BindTarget other : {BindTarget::Left, BindTarget::Right, BindTarget::Profile}) {
            if (std::atomic<int>* key = KeyFor(other); key != mine && *key == vk) {
                state::bindRejected = other;
                return;
            }
        }
        *mine          = vk;
        state::binding = BindTarget::None;
    }

    void Play(platform::Tone tone) {
        if (state::sounds) platform::PlayTone(tone);
    }

    void ToggleColumn(bool left) {
        bool on = false;
        state::UpdateSettings([&](Settings& s) {
            bool& column = left ? s.leftEnabled : s.rightEnabled;
            column       = !column;
            on           = column;
        });
        Play(on ? platform::Tone::On : platform::Tone::Off);
    }

    void NextProfile() {
        if (profiles::ActivateNext()) Play(platform::Tone::Profile);
    }

    const char* PunctuationName(int vk) {
        switch (vk) {
        case keys::kSemicolon:     return ";";
        case keys::kEquals:        return "=";
        case keys::kComma:         return ",";
        case keys::kMinus:         return "-";
        case keys::kPeriod:        return ".";
        case keys::kSlash:         return "/";
        case keys::kGrave:         return "`";
        case keys::kLeftBracket:   return "[";
        case keys::kBackslash:     return "\\";
        case keys::kRightBracket:  return "]";
        case keys::kQuote:         return "'";
        case keys::kIntlBackslash: return "<";
        default:                   return nullptr;
        }
    }
}

namespace input {
    bool Start() { return platform::StartInputHooks(); }

    void Stop() { platform::StopInputHooks(); }

    void OnKeyDown(int vk) {
        if (vk <= 0 || vk > 255) return;
        const bool repeat                  = g_keyDown[static_cast<size_t>(vk)];
        g_keyDown[static_cast<size_t>(vk)] = true;
        if (repeat) return;

        const BindTarget target = state::binding;
        if (target != BindTarget::None) {
            Bind(target, vk);
            return;
        }

        if (vk != state::leftKey && vk != state::rightKey && vk != state::profileKey) return;
        const platform::GameWindow game = platform::ForegroundGame();
        if (!game || !ObserveGame(game).inGame) return;

        if (vk == state::leftKey) ToggleColumn(true);
        if (vk == state::rightKey) ToggleColumn(false);
        if (vk == state::profileKey) NextProfile();
    }

    void OnKeyUp(int vk) {
        if (vk > 0 && vk <= 255) g_keyDown[static_cast<size_t>(vk)] = false;
    }

    void OnButton(bool left, bool down) { (left ? state::leftHeld : state::rightHeld) = down; }

    void ResetHeld() {
        state::leftHeld  = false;
        state::rightHeld = false;
        g_keyDown.reset();
    }

    std::string KeyName(int vk) {
        if (vk == 0) return "None";
        if (std::string label = platform::CharacterKeyLabel(vk); !label.empty()) return label;
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return {static_cast<char>(vk)};
        if (vk >= keys::kF1 && vk <= keys::kF24) return "F" + std::to_string(vk - keys::kF1 + 1);
        if (vk >= keys::kNumpad0 && vk <= keys::kNumpad9) return "Num " + std::to_string(vk - keys::kNumpad0);

        switch (vk) {
        case keys::kMiddleButton: return "Middle Mouse";
        case keys::kMouse4:       return "Mouse 4";
        case keys::kMouse5:       return "Mouse 5";
        case keys::kBackspace:    return "Backspace";
        case keys::kTab:          return "Tab";
        case keys::kEnter:        return "Enter";
        case keys::kShift:
        case keys::kLeftShift:    return "Left Shift";
        case keys::kRightShift:   return "Right Shift";
        case keys::kControl:
        case keys::kLeftControl:  return "Left Ctrl";
        case keys::kRightControl: return "Right Ctrl";
#ifdef __APPLE__
        case keys::kAlt:
        case keys::kLeftAlt:  return "Left Option";
        case keys::kRightAlt: return "Right Option";
#else
        case keys::kAlt:
        case keys::kLeftAlt:  return "Left Alt";
        case keys::kRightAlt: return "Right Alt";
#endif
        case keys::kPause:       return "Pause";
        case keys::kCapsLock:    return "Caps Lock";
        case keys::kEscape:      return "Esc";
        case keys::kSpace:       return "Space";
        case keys::kPageUp:      return "Page Up";
        case keys::kPageDown:    return "Page Down";
        case keys::kEnd:         return "End";
        case keys::kHome:        return "Home";
        case keys::kLeft:        return "Left";
        case keys::kUp:          return "Up";
        case keys::kRight:       return "Right";
        case keys::kDown:        return "Down";
        case keys::kPrintScreen: return "Print Screen";
        case keys::kInsert:      return "Insert";
        case keys::kDelete:      return "Delete";
#ifdef __APPLE__
        case keys::kLeftWin:  return "Left Cmd";
        case keys::kRightWin: return "Right Cmd";
#else
        case keys::kLeftWin:  return "Left Win";
        case keys::kRightWin: return "Right Win";
#endif
        case keys::kMenu:       return "Menu";
        case keys::kMultiply:   return "Num *";
        case keys::kAdd:        return "Num +";
        case keys::kSubtract:   return "Num -";
        case keys::kDecimal:    return "Num .";
        case keys::kDivide:     return "Num /";
        case keys::kNumLock:    return "Num Lock";
        case keys::kScrollLock: return "Scroll Lock";
        default:                break;
        }

        if (std::string name = platform::SystemKeyName(vk); !name.empty()) return name;
        if (const char* name = PunctuationName(vk)) return name;

        char fallback[16];
        std::snprintf(fallback, sizeof(fallback), "Key 0x%02X", vk);
        return fallback;
    }
}
