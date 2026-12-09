#define IMGUI_DEFINE_MATH_OPERATORS
#include "ui/Gui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "config/Config.h"
#include "core/GameLink.h"
#include "core/Input.h"
#include "core/Items.h"
#include "core/ProfileCode.h"
#include "core/Profiles.h"
#include "core/Rhythm.h"
#include "core/Simulation.h"
#include "core/State.h"
#include "core/Updater.h"
#include "platform/Platform.h"
#include "ui/Strings.h"
#include "ui/Theme.h"

namespace {
    using strings::T;

    constexpr float    kPi           = std::numbers::pi_v<float>;
    constexpr float    kHeaderHeight = 56.0f;
    constexpr float    kPageTop      = 112.0f;
    constexpr float    kPageX        = 20.0f;
    constexpr float    kPageWidth    = 720.0f;
    constexpr float    kGap          = 16.0f;
    constexpr float    kPad          = 20.0f;
    constexpr float    kLabelWidth   = 64.0f;
    constexpr float    kAnimSpeed    = 14.0f;
    constexpr float    kCpsAnimSpeed = 8.0f;
    constexpr double   kSavedShow    = 1.6;
    constexpr double   kSavedFade    = 0.4;
    constexpr double   kToastSeconds = 2.6;
    constexpr double   kRaysPeriod   = 0.45;
    constexpr double   kPopIn        = 0.18;
    constexpr double   kBurstGapMs   = 600.0;
    constexpr size_t   kGraphSamples = 80;
    constexpr double   kPreviewMs    = 5000.0;
    constexpr uint32_t kPreviewSeed  = 7;

    enum class Page { Clicker, Combat, Arena, Settings };

    struct Rect {
        ImVec2 min;
        ImVec2 max;
        bool   Contains(float x, float y) const { return x >= min.x && x < max.x && y >= min.y && y < max.y; }
    };

    struct SavedState {
        Settings settings;
        int      leftKey    = 0;
        int      rightKey   = 0;
        int      profileKey = 0;
        Language language   = Language::English;
        uint32_t revision   = 0;
        bool     autoSave   = true;

        bool operator==(const SavedState&) const = default;

        static SavedState Current() {
            return {state::GetSettings(), state::leftKey,       state::rightKey, state::profileKey,
                    state::language,      profiles::Revision(), state::autoSave};
        }
    };

    gui::Host    g_host;
    float        g_scale = 1.0f;
    theme::Fonts g_fonts;

    float             g_alpha        = 1.0f;
    bool              g_inHeader     = false;
    float             g_headerBottom = 0.0f;
    bool              g_popupOpen    = false;
    std::vector<Rect> g_clickable;

    Page       g_page          = Page::Clicker;
    bool       g_moreOpen      = false;
    bool       g_fineTuneOpen  = false;
    float      g_leftCpsShown  = 0.0f;
    float      g_rightCpsShown = 0.0f;
    bool       g_keyCapHovered = false;
    TestTarget g_testShown     = TestTarget::Left;

    SavedState  g_saved;
    double      g_savedAt        = -100.0;
    bool        g_closePrompt    = false;
    bool        g_closeConfirmed = false;
    bool        g_updateOpen     = false;
    bool        g_restartAsked   = false;
    std::string g_toast;
    double      g_toastAt = -100.0;

    float S(float v) { return v * g_scale; }

    ImVec2 V(float x, float y) { return {S(x), S(y)}; }

    float FontPx(float size) { return S(size * theme::kFontEm); }

    ImU32 Col(const ImVec4& c, float alpha = 1.0f) {
        return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alpha * g_alpha));
    }

    ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    }

    class AlphaScope {
    public:
        explicit AlphaScope(float alpha) : saved_(g_alpha) { g_alpha *= alpha; }
        ~AlphaScope() { g_alpha = saved_; }
        AlphaScope(const AlphaScope&)            = delete;
        AlphaScope& operator=(const AlphaScope&) = delete;

    private:
        float saved_;
    };

    class Layers {
    public:
        Layers() : dl_(ImGui::GetWindowDrawList()) {
            dl_->ChannelsSplit(3);
            dl_->ChannelsSetCurrent(2);
        }
        ~Layers() { dl_->ChannelsMerge(); }
        Layers(const Layers&)            = delete;
        Layers& operator=(const Layers&) = delete;

        template <typename Draw>
        void Behind(int layer, Draw draw) {
            dl_->ChannelsSetCurrent(layer);
            draw(dl_);
            dl_->ChannelsSetCurrent(2);
        }

    private:
        ImDrawList* dl_;
    };

    Layers* g_layers = nullptr;

    ImGuiID AnimKey(ImGuiID id, ImGuiID salt) { return id * 31u + salt; }

    float Animate(ImGuiID key, float target, float speed = kAnimSpeed) {
        ImGuiStorage* store = ImGui::GetStateStorage();
        float         value = store->GetFloat(key, target);
        value += (target - value) * std::min(1.0f, ImGui::GetIO().DeltaTime * speed);
        if (std::fabs(target - value) < 0.002f) value = target;
        store->SetFloat(key, value);
        return value;
    }

    float Animate(const char* id, float target) { return Animate(AnimKey(ImGui::GetID(id), 0), target); }

    enum class Weight { Medium, Semibold };

    ImFont* FontOf(Weight weight) { return weight == Weight::Semibold ? g_fonts.semibold : g_fonts.medium; }

    float TextWidth(const char* text, float size, Weight weight = Weight::Medium) {
        return FontOf(weight)->CalcTextSizeA(FontPx(size), FLT_MAX, 0.0f, text).x;
    }

    float TextWidth(const std::string& text, float size, Weight weight = Weight::Medium) {
        return TextWidth(text.c_str(), size, weight);
    }

    std::string FitText(std::string text, float width, float size, Weight weight = Weight::Medium) {
        if (TextWidth(text, size, weight) <= width) return text;
        static constexpr const char* kEllipsis = "…";
        while (!text.empty() && TextWidth(text + kEllipsis, size, weight) > width) {
            text.pop_back();
            while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0u) == 0x80u) text.pop_back();
        }
        for (bool trimmed = true; trimmed;) {
            trimmed = false;
            for (const std::string_view tail : {" ", "·"}) {
                if (text.ends_with(tail)) {
                    text.resize(text.size() - tail.size());
                    trimmed = true;
                }
            }
        }
        return text + kEllipsis;
    }

    float Ascent(float size, Weight weight = Weight::Medium) {
        return FontOf(weight)->GetFontBaked(FontPx(size))->Ascent;
    }

    float TextTop(float boxTop, float boxHeight, float size) { return boxTop + (boxHeight - FontPx(size)) * 0.5f; }

    void PutText(ImDrawList* dl, ImVec2 pos, const char* text, float size, const ImVec4& color,
                 Weight weight = Weight::Medium) {
        dl->AddText(FontOf(weight), FontPx(size), ImVec2(std::round(pos.x), std::round(pos.y)), Col(color), text);
    }

    void PutLine(ImDrawList* dl, float x, float lineTop, const char* text, float size, float lineHeight,
                 const ImVec4& color, Weight weight = Weight::Medium) {
        PutText(dl, ImVec2(x, TextTop(lineTop, S(lineHeight), size)), text, size, color, weight);
    }

    void PutCentered(ImDrawList* dl, ImVec2 a, ImVec2 b, const char* text, float size, const ImVec4& color,
                     Weight weight = Weight::Medium) {
        const float width = TextWidth(text, size, weight);
        PutText(dl, ImVec2((a.x + b.x - width) * 0.5f, TextTop(a.y, b.y - a.y, size)), text, size, color, weight);
    }

    float WrapText(ImDrawList* dl, ImVec2 pos, float width, const char* text, float size, float lineHeight,
                   const ImVec4& color, Weight weight = Weight::Medium, bool center = false) {
        ImFont*     font = FontOf(weight);
        const float px   = FontPx(size);
        const float line = S(lineHeight);
        const char* cur  = text;
        const char* end  = text + std::strlen(text);
        float       y    = pos.y;
        while (cur < end) {
            const char* stop = font->CalcWordWrapPosition(px, cur, end, std::max(width, 1.0f));
            if (stop <= cur) stop = end;
            if (dl) {
                float x = pos.x;
                if (center) x += (width - font->CalcTextSizeA(px, FLT_MAX, 0.0f, cur, stop).x) * 0.5f;
                dl->AddText(font, px, ImVec2(std::round(x), std::round(y + (line - px) * 0.5f)), Col(color), cur, stop);
            }
            y += line;
            cur = stop;
            while (cur < end && (*cur == ' ' || *cur == '\n')) ++cur;
        }
        return y - pos.y;
    }

    float WrapHeight(float width, const char* text, float size, float lineHeight, Weight weight = Weight::Medium) {
        return WrapText(nullptr, ImVec2(0.0f, 0.0f), width, text, size, lineHeight, theme::kText, weight);
    }

    void Fill(ImDrawList* dl, ImVec2 a, ImVec2 b, const ImVec4& color, float radius) {
        dl->AddRectFilled(a, b, Col(color), radius);
    }

    void Outline(ImDrawList* dl, ImVec2 a, ImVec2 b, const ImVec4& color, float radius) {
        dl->AddRect(a + ImVec2(0.5f, 0.5f), b - ImVec2(0.5f, 0.5f), Col(color), radius, 0, 1.0f);
    }

    void Raised(ImDrawList* dl, ImVec2 a, ImVec2 b, float radius, float hover, float line = theme::kLine) {
        Fill(dl, a, b, Mix(theme::kRaised, theme::kRaisedHover, hover), radius);
        Outline(dl, a, b, theme::Line(line), radius);
        dl->AddLine(ImVec2(a.x + radius, a.y + 1.5f), ImVec2(b.x - radius, a.y + 1.5f), Col(theme::kWhite, 0.06f),
                    1.0f);
    }

    void Card(ImVec2 a, ImVec2 b) {
        g_layers->Behind(0, [&](ImDrawList* dl) {
            Fill(dl, a, b, theme::kCard, S(16.0f));
            Outline(dl, a, b, theme::Line(theme::kCardLine), S(16.0f));
        });
    }

    void Inset(ImVec2 a, ImVec2 b) {
        g_layers->Behind(1, [&](ImDrawList* dl) {
            Fill(dl, a, b, theme::kPage, S(10.0f));
            Outline(dl, a, b, theme::Line(theme::kCardLine), S(10.0f));
        });
    }

    void Tip(const char* text) {
        if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", text);
    }

    enum class Icon {
        ChevronDown,
        ChevronRight,
        ChevronLeft,
        Check,
        Plus,
        Minimize,
        Close,
        Share,
        Pencil,
        Trash,
        Warning,
        Info,
        Pointer,
        List,
    };

    void DrawIcon(ImDrawList* dl, Icon icon, ImVec2 pos, const ImVec4& color, float rotation = 0.0f) {
        const float cs  = std::cos(rotation);
        const float sn  = std::sin(rotation);
        const ImU32 col = Col(color);
        auto        at  = [&](float x, float y) {
            const float dx = x - 8.0f;
            const float dy = y - 8.0f;
            return ImVec2(pos.x + S(8.0f + dx * cs - dy * sn), pos.y + S(8.0f + dx * sn + dy * cs));
        };
        auto stroke = [&](std::initializer_list<ImVec2> points, bool closed) {
            for (const ImVec2& p : points) dl->PathLineTo(p);
            dl->PathStroke(col, S(1.5f), closed ? ImDrawFlags_Closed : ImDrawFlags_None);
        };
        auto line = [&](std::initializer_list<ImVec2> points) { stroke(points, false); };
        auto dot  = [&](float x, float y) { dl->AddCircleFilled(at(x, y), S(1.0f), col); };

        switch (icon) {
        case Icon::ChevronDown:  line({at(4, 6), at(8, 10), at(12, 6)}); break;
        case Icon::ChevronRight: line({at(6, 4), at(10, 8), at(6, 12)}); break;
        case Icon::ChevronLeft:  line({at(10, 4), at(6, 8), at(10, 12)}); break;
        case Icon::Check:        line({at(3.5f, 8.5f), at(6.5f, 11.5f), at(12.5f, 4.5f)}); break;
        case Icon::Plus:
            line({at(8, 3.5f), at(8, 12.5f)});
            line({at(3.5f, 8), at(12.5f, 8)});
            break;
        case Icon::Minimize: line({at(3.5f, 8), at(12.5f, 8)}); break;
        case Icon::Close:
            line({at(4, 4), at(12, 12)});
            line({at(12, 4), at(4, 12)});
            break;
        case Icon::Share:
            line({at(5.5f, 6.5f), at(4, 6.5f), at(4, 13), at(12, 13), at(12, 6.5f), at(10.5f, 6.5f)});
            line({at(8, 2.5f), at(8, 9.5f)});
            line({at(5.5f, 5), at(8, 2.5f), at(10.5f, 5)});
            break;
        case Icon::Pencil:
            stroke({at(3, 13), at(3.5f, 10.5f), at(10.5f, 3.5f), at(12.5f, 5.5f), at(5.5f, 12.5f)}, true);
            line({at(9, 5), at(11, 7)});
            break;
        case Icon::Trash:
            line({at(3, 4.5f), at(13, 4.5f)});
            line({at(6, 4.5f), at(6, 3), at(10, 3), at(10, 4.5f)});
            line({at(4.5f, 4.5f), at(5.2f, 13), at(10.8f, 13), at(11.5f, 4.5f)});
            break;
        case Icon::Warning:
            stroke({at(8, 2.5f), at(14, 13), at(2, 13)}, true);
            line({at(8, 6.5f), at(8, 9)});
            dot(8, 11);
            break;
        case Icon::Info:
            dl->AddCircle(at(8, 8), S(6.0f), col, 0, S(1.5f));
            line({at(8, 7.5f), at(8, 11)});
            dot(8, 5);
            break;
        case Icon::Pointer:
            stroke(
                {at(4, 2.5f), at(4, 13), at(7, 10.5f), at(9, 14.5f), at(10.8f, 13.6f), at(8.8f, 9.8f), at(12.5f, 9.5f)},
                true);
            break;
        case Icon::List:
            for (const float y : {4.5f, 8.0f, 11.5f}) {
                line({at(6, y), at(13, y)});
                dot(3, y);
            }
            break;
        }
    }

    void DrawRays(ImDrawList* dl, ImVec2 pos) {
        const double phase = std::fmod(ImGui::GetTime(), kRaysPeriod) / kRaysPeriod;
        const auto   wave  = static_cast<float>(0.5 - 0.5 * std::cos(phase * 2.0 * std::numbers::pi));
        const float  scale = 0.9f + 0.1f * wave;
        const ImU32  col   = Col(theme::kAccent, 0.35f + 0.65f * wave);
        auto         at    = [&](float x, float y) {
            return ImVec2(pos.x + S(10.0f + (x - 10.0f) * scale), pos.y + S(16.0f + (y - 16.0f) * scale));
        };
        const std::pair<ImVec2, ImVec2> rays[] = {
            {at(4, 12), at(1, 9)}, {at(10, 8), at(10, 2)}, {at(16, 12), at(19, 9)}};
        for (const auto& [a, b] : rays) {
            dl->AddLine(a, b, col, S(2.0f));
            dl->AddCircleFilled(a, S(1.0f), col);
            dl->AddCircleFilled(b, S(1.0f), col);
        }
    }

    struct Hit {
        bool    clicked = false;
        bool    hovered = false;
        bool    active  = false;
        ImGuiID id      = 0;
    };

    Hit Press(const char* id, ImVec2 pos, ImVec2 size, ImGuiButtonFlags flags = 0) {
        ImGui::SetCursorScreenPos(pos);
        Hit hit;
        hit.clicked = ImGui::InvisibleButton(id, ImVec2(std::max(size.x, 1.0f), std::max(size.y, 1.0f)), flags);
        hit.hovered = ImGui::IsItemHovered();
        hit.active  = ImGui::IsItemActive();
        hit.id      = ImGui::GetItemID();
        if (hit.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (g_inHeader) g_clickable.push_back({pos, pos + size});
        return hit;
    }

    float HoverOf(const Hit& hit) { return Animate(AnimKey(hit.id, 1), hit.hovered ? 1.0f : 0.0f); }

    bool Toggle(const char* id, ImVec2 pos, bool* value) {
        const ImVec2 size = V(40, 24);
        const Hit    hit  = Press(id, pos, size);
        if (hit.clicked) *value = !*value;
        const float on    = Animate(AnimKey(hit.id, 2), *value ? 1.0f : 0.0f);
        const float hover = HoverOf(hit);

        ImDrawList*  dl    = ImGui::GetWindowDrawList();
        const ImVec4 off   = theme::Line(theme::kLineStrong + 0.06f * hover);
        const ImVec4 onCol = Mix(theme::kAccent, theme::kWhite, 0.1f * hover);
        Fill(dl, pos, pos + size, Mix(off, onCol, on), S(12.0f));
        const ImVec2 knob(pos.x + S(12.0f + 16.0f * on), pos.y + S(12.0f));
        dl->AddCircleFilled(knob + ImVec2(0.0f, S(1.0f)), S(9.0f), Col(theme::kShadow, 0.3f));
        dl->AddCircleFilled(knob, S(9.0f), Col(Mix(theme::kTextSecondary, theme::kWhite, on)));
        return hit.clicked;
    }

    struct SliderResult {
        bool changed   = false;
        bool wantsEdit = false;
    };

    struct SliderTrack {
        float x0;
        float x1;
        float vmin;
        float vmax;
        float step;

        float ToX(float v) const { return x0 + (x1 - x0) * (v - vmin) / (vmax - vmin); }

        float ToValue(float x) const {
            const float t = std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f);
            return std::clamp(std::round((vmin + t * (vmax - vmin)) / step) * step, vmin, vmax);
        }
    };

    constexpr int kLowThumb  = 1;
    constexpr int kHighThumb = 2;

    int NearestThumb(const SliderTrack& track, float mouseX, float lo, const float* hi) {
        if (!hi) return kLowThumb;
        if (lo == *hi) return mouseX < track.ToX(lo) ? kLowThumb : kHighThumb;
        const bool closerToLow = std::fabs(mouseX - track.ToX(lo)) <= std::fabs(mouseX - track.ToX(*hi));
        return closerToLow ? kLowThumb : kHighThumb;
    }

    bool DragThumb(const SliderTrack& track, int thumb, float mouseX, float* lo, float* hi) {
        float  value  = track.ToValue(mouseX);
        float* target = lo;
        if (thumb == kLowThumb) {
            if (hi) value = std::min(value, *hi);
        } else {
            value  = std::max(value, *lo);
            target = hi;
        }
        if (value == *target) return false;
        *target = value;
        return true;
    }

    SliderResult Slider(const char* id, ImVec2 pos, float width, float* lo, float* hi, float vmin, float vmax,
                        float step, bool fill = true) {
        const float       h   = S(20.0f);
        const Hit         hit = Press(id, pos, ImVec2(width, h));
        const float       r   = S(7.0f);
        const float       cy  = pos.y + h * 0.5f;
        const SliderTrack track{pos.x + r, pos.x + width - r, vmin, vmax, step};

        ImGuiStorage* store   = ImGui::GetStateStorage();
        const float   mouseX  = ImGui::GetIO().MousePos.x;
        int           grabbed = store->GetInt(hit.id, 0);
        if (ImGui::IsItemActivated()) grabbed = NearestThumb(track, mouseX, *lo, hi);

        SliderResult result;
        result.wantsEdit = hit.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        if (hit.active && grabbed && ImGui::GetIO().MouseDelta.x != 0.0f)
            result.changed = DragThumb(track, grabbed, mouseX, lo, hi);
        if (!hit.active) grabbed = 0;
        store->SetInt(hit.id, grabbed);

        ImDrawList* dl    = ImGui::GetWindowDrawList();
        const float hover = HoverOf(hit);
        Fill(dl, ImVec2(pos.x, cy - S(2.0f)), ImVec2(pos.x + width, cy + S(2.0f)), theme::Line(0.10f), S(2.0f));
        if (fill) {
            const float from = hi ? track.ToX(*lo) : pos.x;
            const float to   = track.ToX(hi ? *hi : *lo);
            Fill(dl, ImVec2(from, cy - S(2.0f)), ImVec2(to, cy + S(2.0f)), theme::kAccent, S(2.0f));
        }
        auto thumb = [&](float v, int which) {
            const float  grow = (hit.active && grabbed == which) ? S(1.5f) : S(1.0f) * hover;
            const ImVec2 c(track.ToX(v), cy);
            dl->AddCircleFilled(c + ImVec2(0.0f, S(1.0f)), r + grow, Col(theme::kShadow, 0.4f));
            dl->AddCircleFilled(c, r + grow, Col(theme::kText));
        };
        thumb(*lo, kLowThumb);
        if (hi) thumb(*hi, kHighThumb);
        return result;
    }

    std::string FormatValue(float value) {
        char        text[16];
        const float whole = std::round(value);
        if (std::fabs(value - whole) < limits::kValueStep * 0.5f)
            std::snprintf(text, sizeof(text), "%d", static_cast<int>(whole));
        else
            std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(value));
        return text;
    }

    std::string FormatRange(float lo, const float* hi) {
        if (!hi || *hi == lo) return FormatValue(lo);
        return FormatValue(lo) + "–" + FormatValue(*hi);
    }

    enum class ValueKind { Plain, Boost, Milliseconds, Every, Ramp, Offset, TapLength, Percent, Blocks };

    std::string FormatKind(ValueKind kind, float lo, const float* hi) {
        switch (kind) {
        case ValueKind::Boost:        return "+" + FormatRange(lo, hi);
        case ValueKind::Milliseconds: return FormatRange(lo, hi) + " ms";
        case ValueKind::Every:        {
            char text[48];
            std::snprintf(text, sizeof(text), T().every, FormatRange(lo, hi).c_str());
            return text;
        }
        case ValueKind::Ramp:      return lo <= 0.0f ? std::string(T().instant) : FormatValue(lo) + " ms";
        case ValueKind::Offset:    return (lo > 0.0f ? "+" : "") + FormatValue(lo) + " ms";
        case ValueKind::TapLength: return lo <= 0.0f ? std::string(T().tapAuto) : FormatValue(lo) + " ms";
        case ValueKind::Percent:   return FormatValue(lo) + " %";
        case ValueKind::Blocks:    return FormatValue(lo) + " " + T().blocksUnit;
        default:                   return FormatRange(lo, hi);
        }
    }

    float ValueWidth(const std::string& text) {
        return std::max(S(64.0f), TextWidth(text, 13.0f, Weight::Semibold) + S(16.0f));
    }

    bool ValueButton(const char* id, ImVec2 pos, float width, const std::string& text) {
        const ImVec2 size(width, S(28.0f));
        const Hit    hit = Press(id, pos, size);
        if (hit.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
        Tip(T().clickToType);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        Raised(dl, pos, pos + size, S(6.0f), HoverOf(hit));
        PutCentered(dl, pos, pos + size, text.c_str(), 13.0f, theme::kText, Weight::Semibold);
        return hit.clicked;
    }

    enum class Look { Primary, Secondary, Ghost, Danger };

    float ButtonWidth(const char* label, bool withIcon) {
        return TextWidth(label, 13.0f, Weight::Semibold) + (withIcon ? S(8.0f + 16.0f + 4.0f + 12.0f) : S(24.0f));
    }

    bool Button(const char* id, ImVec2 pos, const char* label, Look look, std::optional<Icon> icon = std::nullopt,
                float height = 32.0f) {
        const ImVec2 size(ButtonWidth(label, icon.has_value()), S(height));
        const Hit    hit   = Press(id, pos, size);
        const float  hover = HoverOf(hit);
        ImDrawList*  dl    = ImGui::GetWindowDrawList();
        const ImVec2 end   = pos + size;
        const float  r     = S(8.0f);

        ImVec4 text = theme::kText;
        switch (look) {
        case Look::Primary:
            Fill(dl, pos, end, Mix(theme::kText, theme::kTextSecondary, 0.15f * hover), r);
            text = theme::kPage;
            break;
        case Look::Secondary: Raised(dl, pos, end, r, hover); break;
        case Look::Ghost:
            Fill(dl, pos, end, theme::Line(0.06f * hover), r);
            text = Mix(theme::kTextSecondary, theme::kText, hover);
            break;
        case Look::Danger:
            Fill(dl, pos, end, Mix(theme::kNegative, theme::kNegativeText, hover), r);
            text = theme::kPage;
            break;
        }

        if (icon) {
            DrawIcon(dl, *icon, ImVec2(pos.x + S(8.0f), pos.y + (size.y - S(16.0f)) * 0.5f), text);
            PutText(dl, ImVec2(pos.x + S(28.0f), TextTop(pos.y, size.y, 13.0f)), label, 13.0f, text, Weight::Semibold);
        } else {
            PutCentered(dl, pos, end, label, 13.0f, text, Weight::Semibold);
        }
        return hit.clicked;
    }

    bool IconButton(const char* id, ImVec2 pos, Icon icon, const char* tooltip, bool raised = false,
                    float radius = 8.0f) {
        const ImVec2 size  = V(32, 32);
        const Hit    hit   = Press(id, pos, size);
        const float  hover = HoverOf(hit);
        Tip(tooltip);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (raised)
            Raised(dl, pos, pos + size, S(radius), hover);
        else
            Fill(dl, pos, pos + size, theme::Line(0.06f * hover), S(radius));
        DrawIcon(dl, icon, pos + V(8, 8), Mix(theme::kTextMuted, theme::kText, raised ? 0.5f + 0.5f * hover : hover));
        return hit.clicked;
    }

    bool Chip(const char* id, ImVec2 pos, ImVec2 size, const char* label, bool selected) {
        const Hit    hit   = Press(id, pos, size);
        const float  hover = HoverOf(hit);
        const float  on    = Animate(AnimKey(hit.id, 2), selected ? 1.0f : 0.0f);
        ImDrawList*  dl    = ImGui::GetWindowDrawList();
        const ImVec2 end   = pos + size;
        const float  r     = S(8.0f);

        Fill(dl, pos, end, theme::Line(0.04f * hover * (1.0f - on)), r);
        if (on > 0.0f) {
            const AlphaScope fade(on);
            Raised(dl, pos, end, r, hover, theme::kChipLine);
        }
        Outline(dl, pos, end, theme::Line(theme::kLine * (1.0f - on)), r);

        const ImVec4 color = Mix(Mix(theme::kTextSecondary, theme::kText, hover), theme::kText, on);
        const float  textW = TextWidth(label, 13.0f, Weight::Semibold);
        const float  fullW = selected ? textW + S(20.0f) : textW;
        float        x     = pos.x + (size.x - fullW) * 0.5f;
        if (selected) {
            DrawIcon(dl, Icon::Check, ImVec2(x, pos.y + (size.y - S(16.0f)) * 0.5f), color);
            x += S(20.0f);
        }
        PutText(dl, ImVec2(x, TextTop(pos.y, size.y, 13.0f)), label, 13.0f, color, Weight::Semibold);
        return hit.clicked;
    }

    struct SegmentItem {
        const char* label;
        const char* desc;
    };

    int Segment(const char* id, ImVec2 pos, float width, float itemHeight, std::span<const SegmentItem> items,
                int selected, const ImVec4& background, float radius, float labelSize) {
        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        const ImVec2 end = pos + ImVec2(width, itemHeight + S(8.0f));
        Fill(dl, pos, end, background, radius);
        Outline(dl, pos, end, theme::Line(theme::kCardLine), radius);

        const int   n       = static_cast<int>(items.size());
        const float gap     = S(4.0f);
        const float itemW   = (width - S(8.0f) - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
        const float inner   = std::max(radius - S(4.0f), S(4.0f));
        int         clicked = -1;

        ImGui::PushID(id);
        for (int i = 0; i < n; ++i) {
            ImGui::PushID(i);
            const ImVec2 a(pos.x + S(4.0f) + (itemW + gap) * static_cast<float>(i), pos.y + S(4.0f));
            const ImVec2 b     = a + ImVec2(itemW, itemHeight);
            const Hit    hit   = Press("##item", a, b - a);
            const float  hover = HoverOf(hit);
            const bool   on    = i == selected;
            if (on)
                Raised(dl, a, b, inner, 0.0f, 0.10f);
            else
                Fill(dl, a, b, theme::Line(0.04f * hover), inner);
            const ImVec4 color = on ? theme::kText : Mix(theme::kTextSecondary, theme::kText, hover);
            dl->PushClipRect(a, b, true);
            if (items[i].desc) {
                const float top = a.y + (itemHeight - S(36.0f)) * 0.5f;
                PutLine(dl, a.x + S(12.0f), top, items[i].label, labelSize, 20.0f, color, Weight::Semibold);
                PutLine(dl, a.x + S(12.0f), top + S(20.0f), items[i].desc, 12.0f, 16.0f, theme::kTextMuted);
            } else {
                PutCentered(dl, a, b, items[i].label, labelSize, color, Weight::Semibold);
            }
            dl->PopClipRect();
            if (hit.clicked) clicked = i;
            ImGui::PopID();
        }
        ImGui::PopID();
        return clicked;
    }

    float WarningHeight(float width, const char* text) {
        return std::max(S(16.0f), WrapHeight(width - S(48.0f), text, 12.0f, 16.0f)) + S(16.0f);
    }

    float Warning(ImDrawList* dl, ImVec2 pos, float width, const char* text) {
        const float  h   = WarningHeight(width, text);
        const ImVec2 end = pos + ImVec2(width, h);
        Fill(dl, pos, end, theme::Alpha(theme::kWarning, 0.08f), S(8.0f));
        Outline(dl, pos, end, theme::Alpha(theme::kWarning, 0.16f), S(8.0f));
        DrawIcon(dl, Icon::Warning, pos + V(12, 8), theme::kWarning);
        WrapText(dl, pos + V(36, 8), width - S(48.0f), text, 12.0f, 16.0f, theme::kWarningText);
        return h;
    }

    float Note(ImDrawList* dl, ImVec2 pos, float width, const char* text) {
        DrawIcon(dl, Icon::Info, pos, theme::kTextMuted);
        return std::max(S(16.0f),
                        WrapText(dl, pos + V(24, 0), width - S(24.0f), text, 12.0f, 16.0f, theme::kTextMuted));
    }

    void ShowToast(std::string text) {
        g_toast   = std::move(text);
        g_toastAt = ImGui::GetTime();
    }

    float FadeIn(double age) { return static_cast<float>(std::clamp(age / kPopIn, 0.0, 1.0)); }

    void DrawToast() {
        const double age = ImGui::GetTime() - g_toastAt;
        if (g_toast.empty() || age > kToastSeconds) return;
        const float      fadeOut = static_cast<float>(std::clamp((kToastSeconds - age) / 0.3, 0.0, 1.0));
        const AlphaScope fade(std::min(FadeIn(age), fadeOut));

        const ImGuiViewport* vp    = ImGui::GetMainViewport();
        ImDrawList*          dl    = ImGui::GetForegroundDrawList();
        const float          textW = std::min(TextWidth(g_toast, 13.0f), S(488.0f));
        const float          textH = WrapHeight(textW + 1.0f, g_toast.c_str(), 13.0f, 20.0f);
        const ImVec2         size(textW + S(32.0f), textH + S(16.0f));
        const float          rise = S(8.0f) * (1.0f - FadeIn(age));
        const ImVec2         pos(std::round(vp->Pos.x + (vp->Size.x - size.x) * 0.5f),
                                 std::round(vp->Pos.y + vp->Size.y - S(20.0f) - size.y + rise));
        const ImVec2         end = pos + size;
        Fill(dl, pos + V(0, 6), end + V(0, 6), theme::Alpha(theme::kShadow, 0.25f), S(10.0f));
        Fill(dl, pos, end, theme::kRaised, S(10.0f));
        Outline(dl, pos, end, theme::Line(0.10f), S(10.0f));
        WrapText(dl, pos + V(16, 8), textW + 1.0f, g_toast.c_str(), 13.0f, 20.0f, theme::kText);
    }

    struct ValueField {
        float Settings::* lo   = nullptr;
        float Settings::* hi   = nullptr;
        float             vmin = 0.0f;
        float             vmax = 0.0f;
    };

    struct EditRequest {
        bool        pending = false;
        bool        focus   = false;
        bool        error   = false;
        std::string title;
        ValueField  field;
        char        loText[16] = {};
        char        hiText[16] = {};
    };

    EditRequest g_edit;

    void OpenEdit(const char* title, const Settings& s, const ValueField& field) {
        g_edit.pending = true;
        g_edit.focus   = true;
        g_edit.error   = false;
        g_edit.title   = title;
        g_edit.field   = field;
        std::snprintf(g_edit.loText, sizeof(g_edit.loText), "%s", FormatValue(s.*field.lo).c_str());
        std::snprintf(g_edit.hiText, sizeof(g_edit.hiText), "%s", field.hi ? FormatValue(s.*field.hi).c_str() : "");
    }

    bool ParseValue(const char* text, float& out) {
        char*       end   = nullptr;
        const float value = std::strtof(text, &end);
        if (end == text || *end != '\0' || !std::isfinite(value)) return false;
        out = value;
        return true;
    }

    bool ApplyEdit(Settings& s) {
        const ValueField& field = g_edit.field;
        float             lo    = 0.0f;
        float             hi    = 0.0f;
        if (!ParseValue(g_edit.loText, lo) || (field.hi && !ParseValue(g_edit.hiText, hi))) {
            g_edit.error = true;
            return false;
        }
        lo = limits::Snap(lo, field.vmin, field.vmax);
        if (field.hi) {
            hi = limits::Snap(hi, field.vmin, field.vmax);
            if (hi < lo) std::swap(lo, hi);
            s.*field.hi = hi;
        }
        s.*field.lo = lo;
        return true;
    }

    struct FieldLook {
        float  height = 32.0f;
        ImVec4 background;
        float  textSize = 13.0f;
        Weight weight   = Weight::Medium;
    };

    bool TextField(const char* id, ImVec2 pos, float width, std::span<char> buffer, const char* hint,
                   ImGuiInputTextFlags flags, bool& focus, const FieldLook& look,
                   ImGuiInputTextCallback callback = nullptr) {
        const float height = S(look.height);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(12.0f), (height - FontPx(look.textSize)) * 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(8.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, look.background);
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, look.background);
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, look.background);
        ImGui::PushStyleColor(ImGuiCol_Border, theme::Line(theme::kLineStrong));
        ImGui::PushStyleColor(ImGuiCol_Text, theme::Alpha(theme::kText, g_alpha));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, theme::kTextMuted);
        ImGui::PushFont(FontOf(look.weight), look.textSize * theme::kFontEm);

        ImGui::SetCursorScreenPos(pos);
        ImGui::SetNextItemWidth(width);
        if (focus) {
            ImGui::SetKeyboardFocusHere();
            focus = false;
        }
        const bool result = hint ? ImGui::InputTextWithHint(id, hint, buffer.data(), buffer.size(), flags, callback)
                                 : ImGui::InputText(id, buffer.data(), buffer.size(), flags, callback);

        ImGui::PopFont();
        ImGui::PopStyleColor(6);
        ImGui::PopStyleVar(3);
        return result;
    }

    void EditDialog(Settings& s) {
        if (g_edit.pending) {
            ImGui::OpenPopup("##edit");
            g_edit.pending = false;
        }

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(S(304.0f), 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(20, 20));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, S(16.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Border, theme::Line(0.10f));
        const bool open = ImGui::BeginPopupModal("##edit", nullptr,
                                                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                                     ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
        if (!open) return;

        const strings::Text& t      = T();
        ImDrawList*          dl     = ImGui::GetWindowDrawList();
        const ImVec2         origin = ImGui::GetCursorScreenPos();
        const float          width  = S(264.0f);
        float                y      = origin.y;

        PutLine(dl, origin.x, y, g_edit.title.c_str(), 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 12.0f);

        const bool  range  = g_edit.field.hi != nullptr;
        const float fieldW = range ? (width - S(24.0f)) * 0.5f : width;
        auto        field  = [&](const char* id, float x, const char* label, std::span<char> buffer, bool focus) {
            PutLine(dl, x, y, label, 12.0f, 16.0f, theme::kTextSecondary);
            bool wantsFocus = focus;
            TextField(id, ImVec2(x, y + S(20.0f)), fieldW, buffer, nullptr,
                              ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll, wantsFocus,
                              {40.0f, theme::kPage, 16.0f, Weight::Semibold});
        };
        field("##lo", origin.x, range ? t.minimum : t.value, g_edit.loText, g_edit.focus);
        if (range) {
            PutCentered(dl, ImVec2(origin.x + fieldW, y + S(20.0f)), ImVec2(origin.x + fieldW + S(24.0f), y + S(60.0f)),
                        "–", 14.0f, theme::kTextMuted);
            field("##hi", origin.x + fieldW + S(24.0f), t.maximum, g_edit.hiText, false);
        }
        g_edit.focus = false;
        y += S(60.0f + 12.0f);

        char hint[160];
        std::snprintf(hint, sizeof(hint), t.editHint, FormatValue(g_edit.field.vmin).c_str(),
                      FormatValue(g_edit.field.vmax).c_str());
        y += WrapText(dl, ImVec2(origin.x, y), width, hint, 12.0f, 16.0f, theme::kTextMuted);
        if (g_edit.error) {
            y += S(12.0f);
            y += WrapText(dl, ImVec2(origin.x, y), width, t.editError, 12.0f, 16.0f, theme::kNegativeText);
        }
        y += S(16.0f);

        const float applyW  = ButtonWidth(t.apply, false);
        const float cancelW = ButtonWidth(t.cancel, false);
        const bool  apply   = Button("##apply", ImVec2(origin.x + width - applyW, y), t.apply, Look::Primary);
        const bool  cancel =
            Button("##cancel", ImVec2(origin.x + width - applyW - S(8.0f) - cancelW, y), t.cancel, Look::Ghost);

        const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
        if (((apply || enter) && ApplyEdit(s)) || cancel || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    struct ClickSeries {
        std::vector<float> cps;
        std::vector<bool>  spike;
        std::vector<bool>  hit;
        std::vector<float> timeMs;
        double             average     = 0.0;
        double             hitGapMs    = 0.0;
        int                clicks      = 0;
        int                spikeClicks = 0;
        int                hits        = 0;
    };

    ClickSeries Series(std::span<const ClickMark> clicks, std::span<const double> hits, size_t maxPoints) {
        ClickSeries series;
        series.clicks = static_cast<int>(clicks.size());
        if (clicks.empty()) return series;

        double previousHit = -1.0;
        double hitGapTotal = 0.0;
        int    hitGaps     = 0;
        for (size_t i = 0; i < clicks.size(); ++i) {
            const bool hit = std::ranges::find(hits, clicks[i].timeMs) != hits.end();
            if (hit) {
                ++series.hits;
                if (previousHit >= 0.0) {
                    hitGapTotal += clicks[i].timeMs - previousHit;
                    ++hitGaps;
                }
                previousHit = clicks[i].timeMs;
            }
            if (clicks[i].spike) ++series.spikeClicks;
            if (i == 0) continue;
            const double gap = clicks[i].timeMs - clicks[i - 1].timeMs;
            series.cps.push_back(static_cast<float>(1000.0 / std::max(gap, 1.0)));
            series.spike.push_back(clicks[i].spike);
            series.hit.push_back(hit);
            series.timeMs.push_back(static_cast<float>(clicks[i].timeMs));
        }
        if (series.cps.size() > maxPoints) {
            const auto drop = static_cast<std::ptrdiff_t>(series.cps.size() - maxPoints);
            series.cps.erase(series.cps.begin(), series.cps.begin() + drop);
            series.spike.erase(series.spike.begin(), series.spike.begin() + drop);
            series.hit.erase(series.hit.begin(), series.hit.begin() + drop);
            series.timeMs.erase(series.timeMs.begin(), series.timeMs.begin() + drop);
        }
        const double span = clicks.back().timeMs - clicks.front().timeMs;
        if (series.clicks >= 2 && span > 0.0) series.average = (series.clicks - 1) * 1000.0 / span;
        if (hitGaps > 0) series.hitGapMs = hitGapTotal / hitGaps;
        return series;
    }

    ClickSeries LastBurst(bool left) {
        const std::vector<ClickMark> clicks = state::RecentClicks(left);
        if (clicks.empty()) return {};

        size_t first = clicks.size() - 1;
        while (first > 0 && clicks[first].timeMs - clicks[first - 1].timeMs < kBurstGapMs) --first;
        const std::span<const ClickMark> burst(clicks.data() + first, clicks.size() - first);
        const std::vector<double>        hits = left ? state::RecentHits() : std::vector<double>{};
        return Series(burst, hits, kGraphSamples);
    }

    void Dashed(ImDrawList* dl, float x0, float x1, float y, const ImVec4& color) {
        const float yy = std::floor(y) + 0.5f;
        for (float x = x0; x < x1; x += S(8.0f))
            dl->AddLine(ImVec2(x, yy), ImVec2(std::min(x + S(4.0f), x1), yy), Col(color), 1.0f);
    }

    struct YScale {
        float lo;
        float hi;
    };

    YScale ScaleFor(const std::vector<float>& values, float low, float high) {
        float lo = low;
        float hi = high;
        for (const float v : values) {
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        return {std::max(0.0f, lo - 2.0f), hi + 2.0f};
    }

    void GuideLabels(ImDrawList* dl, float right, float yLow, float yHigh, float low, float high) {
        const std::string highText = FormatValue(high);
        const std::string lowText  = FormatValue(low);
        PutText(dl, ImVec2(right - TextWidth(highText, 12.0f), yHigh - S(2.0f) - FontPx(12.0f)), highText.c_str(),
                12.0f, theme::kTextMuted);
        if (low != high)
            PutText(dl, ImVec2(right - TextWidth(lowText, 12.0f), yLow + S(2.0f)), lowText.c_str(), 12.0f,
                    theme::kTextMuted);
    }

    void DrawLine(ImDrawList* dl, const std::vector<ImVec2>& line, const ClickSeries& series) {
        if (line.size() < 2) return;
        dl->AddPolyline(line.data(), static_cast<int>(line.size()), Col(theme::kAccent), ImDrawFlags_None, S(2.0f));
        for (size_t i = 1; i < line.size(); ++i)
            if (series.spike[i]) dl->AddLine(line[i - 1], line[i], Col(theme::kSpike), S(2.5f));
        for (size_t i = 0; i < line.size(); ++i)
            if (series.hit[i]) dl->AddCircleFilled(line[i], S(3.0f), Col(theme::kPositive));
    }

    void DrawGraph(ImDrawList* dl, ImVec2 min, ImVec2 max, const ClickSeries& series, float low, float high,
                   size_t slots) {
        const YScale scale = ScaleFor(series.cps, low, high);
        auto         toY   = [&](float v) { return max.y - (max.y - min.y) * (v - scale.lo) / (scale.hi - scale.lo); };
        Dashed(dl, min.x, max.x, toY(high), theme::Line(0.10f));
        if (low != high) Dashed(dl, min.x, max.x, toY(low), theme::Line(0.10f));
        GuideLabels(dl, max.x, toY(low), toY(high), low, high);
        if (series.cps.size() < 2) return;

        std::vector<ImVec2> line;
        line.reserve(series.cps.size());
        const float step  = (max.x - min.x) / static_cast<float>(std::max<size_t>(slots, 2) - 1);
        const float start = max.x - step * static_cast<float>(series.cps.size() - 1);
        for (size_t i = 0; i < series.cps.size(); ++i)
            line.emplace_back(start + step * static_cast<float>(i), toY(series.cps[i]));
        DrawLine(dl, line, series);
        dl->AddCircleFilled(line.back(), S(3.0f), Col(theme::kText));
    }

    void DrawTimeline(ImDrawList* dl, ImVec2 pos, float width, const ClickSeries& series, float low, float high) {
        const float plotH = S(120.0f);
        const float base  = std::floor(pos.y + plotH) + 0.5f;
        for (int i = 1; i < 10; ++i) {
            const float x = std::floor(pos.x + width * static_cast<float>(i) / 10.0f) + 0.5f;
            dl->AddLine(ImVec2(x, pos.y), ImVec2(x, base), Col(theme::Line(i % 2 == 0 ? theme::kLine : 0.04f)), 1.0f);
        }
        dl->AddLine(ImVec2(pos.x, base), ImVec2(pos.x + width, base), Col(theme::Line(theme::kLine)), 1.0f);

        const YScale scale = ScaleFor(series.cps, low, high);
        auto         toY   = [&](float v) {
            return pos.y + plotH - S(4.0f) - (plotH - S(8.0f)) * (v - scale.lo) / (scale.hi - scale.lo);
        };
        Dashed(dl, pos.x, pos.x + width, toY(high), theme::Line(theme::kLineStrong));
        if (low != high) Dashed(dl, pos.x, pos.x + width, toY(low), theme::Line(theme::kLineStrong));
        GuideLabels(dl, pos.x + width - S(4.0f), toY(low), toY(high), low, high);

        for (int second = 1; second < 5; ++second) {
            char label[8];
            std::snprintf(label, sizeof(label), "%d s", second);
            const float x = pos.x + width * static_cast<float>(second) / 5.0f;
            PutCentered(dl, ImVec2(x - S(20.0f), pos.y + plotH), ImVec2(x + S(20.0f), pos.y + plotH + S(20.0f)), label,
                        12.0f, theme::kTextMuted);
        }

        std::vector<ImVec2> line;
        line.reserve(series.cps.size());
        for (size_t i = 0; i < series.cps.size(); ++i)
            line.emplace_back(pos.x + width * series.timeMs[i] / static_cast<float>(kPreviewMs), toY(series.cps[i]));
        DrawLine(dl, line, series);
    }

    struct SpikePreset {
        float minBoost;
        float maxBoost;
        float minDuration;
        float maxDuration;
        float ramp;
        float minEvery;
        float maxEvery;
        float cooldown;
        bool  random;
        bool  onPlayers;
        bool  opener;
        bool  hitSync;
        bool  counter;
    };

    constexpr SpikePreset kSpikePresets[] = {
        {1.0f, 3.0f, 150.0f, 300.0f, 60.0f, 2.0f, 4.0f, 800.0f, true, true, true, false, false},
        {3.0f, 6.0f, 200.0f, 400.0f, 0.0f, 1.0f, 3.0f, 400.0f, true, true, true, true, true},
        {5.0f, 9.0f, 300.0f, 600.0f, 0.0f, 0.5f, 1.5f, 150.0f, true, false, true, true, true},
    };

    void ApplyPreset(const SpikePreset& p, Settings& s) {
        s.spikeHeight      = SpikeHeight::AboveMax;
        s.spikeMinBoost    = p.minBoost;
        s.spikeMaxBoost    = p.maxBoost;
        s.spikeMinDuration = p.minDuration;
        s.spikeMaxDuration = p.maxDuration;
        s.spikeRamp        = p.ramp;
        s.spikeMinEvery    = p.minEvery;
        s.spikeMaxEvery    = p.maxEvery;
        s.spikeCooldown    = p.cooldown;
        s.spikeRandom      = p.random;
        s.spikesOnPlayers  = p.onPlayers;
        s.spikeOpener      = p.opener;
        s.spikeHitSync     = p.hitSync;
        s.spikeCounter     = p.counter;
    }

    bool Matches(const SpikePreset& p, const Settings& s) {
        Settings preset = s;
        ApplyPreset(p, preset);
        return preset == s;
    }

    int MatchingPreset(const Settings& s) {
        for (int i = 0; i < static_cast<int>(std::size(kSpikePresets)); ++i)
            if (Matches(kSpikePresets[i], s)) return i;
        return -1;
    }

    const char* PresetName(int index) {
        const strings::Text& t = T();
        switch (index) {
        case 0:  return t.light;
        case 1:  return t.combo;
        case 2:  return t.aggressive;
        default: return t.custom;
        }
    }

    struct Preview {
        bool        valid = false;
        Settings    settings;
        double      latencyMs = 0.0;
        ClickSeries with;
        ClickSeries without;
    };

    Preview g_preview;

    double CurrentLatency() {
        const double latency = state::GetFightStats().latencyMs;
        return latency > 0.0 ? latency : 100.0;
    }

    void UpdatePreview(const Settings& s) {
        const double latency = CurrentLatency();
        if (g_preview.valid && g_preview.settings == s && g_preview.latencyMs == latency) return;
        RhythmParams with      = ColumnParams(s, true);
        with.spikes.enabled    = true;
        RhythmParams without   = with;
        without.spikes.enabled = false;
        const SimulatedFight a = SimulateFight(with, latency, kPreviewMs, kPreviewSeed);
        const SimulatedFight b = SimulateFight(without, latency, kPreviewMs, kPreviewSeed);
        g_preview              = {true, s, latency, Series(a.clicks, a.hits, a.clicks.size()),
                                  Series(b.clicks, b.hits, b.clicks.size())};
    }

    struct LinkView {
        const char* label = nullptr;
        const char* body  = nullptr;
        ImVec4      color;
    };

    LinkView DescribeLink(gamelink::Status status) {
        const strings::Text& t = T();
        switch (status) {
        case gamelink::Status::Active:       return {t.linkLinked, t.linkLinkedBody, theme::kPositive};
        case gamelink::Status::Waiting:      return {t.linkWaiting, t.linkWaitingBody, theme::kTextMuted};
        case gamelink::Status::Unsupported:  return {t.linkUnsupported, t.linkUnsupportedBody, theme::kWarning};
        case gamelink::Status::InjectFailed: return {t.linkFailed, t.linkFailedBody, theme::kNegative};
        default:                             return {t.linkOff, t.linkOffBody, theme::kNegative};
        }
    }

    const char* ActionName(BindTarget target) {
        const strings::Text& t = T();
        switch (target) {
        case BindTarget::Left:    return t.leftClick;
        case BindTarget::Right:   return t.rightClick;
        case BindTarget::Profile: return t.keyProfile;
        default:                  return "";
        }
    }

    std::string KeyLabel(BindTarget target, int vk, bool longForm) {
        const strings::Text& t = T();
        if (state::binding.load() == target) return longForm ? t.pressKey : t.pressShort;
        if (vk) return input::KeyName(vk);
        return longForm ? t.none : "—";
    }

    float KeyCapWidth(const std::string& label, float textSize, float minWidth) {
        return std::max(minWidth, TextWidth(label, textSize, Weight::Semibold) + S(16.0f));
    }

    void KeyCap(const char* id, ImVec2 pos, float width, float height, float textSize, const std::string& label,
                BindTarget target, int vk) {
        const ImVec2 size(width, height);
        const Hit    hit     = Press(id, pos, size);
        const bool   binding = state::binding.load() == target;
        if (hit.hovered) g_keyCapHovered = true;
        if (hit.clicked) {
            state::bindRejected = BindTarget::None;
            state::binding      = binding ? BindTarget::None : target;
        }
        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        const ImVec2 end = pos + size;
        const float  r   = S(6.0f);
        Fill(dl, pos, end, Mix(theme::kRaised, theme::kRaisedHover, HoverOf(hit)), r);
        Outline(dl, pos, end, binding ? theme::kAccent : theme::Line(0.10f), r);
        dl->AddLine(ImVec2(pos.x + r, end.y - 1.5f), ImVec2(end.x - r, end.y - 1.5f), Col(theme::kShadow, 0.4f), 1.0f);
        ImVec4 color = vk ? theme::kText : theme::kTextMuted;
        if (binding) color = theme::kAccent;
        PutCentered(dl, pos, end, label.c_str(), textSize, color, Weight::Semibold);
    }

    char                g_nameBuffer[profiles::kMaxNameLength + 1] = {};
    profiles::NameError g_nameError                                = profiles::NameError::None;
    bool                g_focusName                                = false;
    char                g_codeBuffer[512]                          = {};
    bool                g_importOpen                               = false;
    char                g_importBuffer[512]                        = {};
    const char*         g_importError                              = nullptr;
    bool                g_focusImport                              = false;

    enum class RowMode { Normal, Share, Rename, Delete };

    RowMode g_rowMode  = RowMode::Normal;
    int     g_rowIndex = -1;

    void StartRename(int index) {
        const std::vector<std::string> names = profiles::Names();
        if (index < 0 || index >= static_cast<int>(names.size())) return;
        g_rowMode  = RowMode::Rename;
        g_rowIndex = index;
        std::snprintf(g_nameBuffer, sizeof(g_nameBuffer), "%s", names[index].c_str());
        g_nameError = profiles::NameError::None;
        g_focusName = true;
    }

    void NewProfile() {
        const strings::Text& t     = T();
        const int            count = static_cast<int>(profiles::Names().size());
        if (count >= profiles::kMaxProfiles) {
            ShowToast(t.maxProfiles);
            return;
        }
        char base[64];
        std::snprintf(base, sizeof(base), t.newProfileName, count + 1);
        if (profiles::Create(profiles::UniqueName(base)) != profiles::NameError::None) return;
        g_page = Page::Settings;
        StartRename(profiles::ActiveIndex());
    }

    void ProfileMenu(ImVec2 anchor) {
        const strings::Text&           t      = T();
        const std::vector<std::string> names  = profiles::Names();
        const int                      active = profiles::ActiveIndex();
        const float                    width =
            std::max(S(264.0f), S(8.0f + 12.0f + 16.0f + 8.0f + 12.0f) + TextWidth(t.newFromCurrent, 14.0f));

        ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(4, 4));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, S(12.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, theme::Line(0.10f));
        const bool open = ImGui::BeginPopup("##profilemenu");
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        if (!open) return;

        ImDrawList*  dl     = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float  inner  = width - S(8.0f);
        float        y      = origin.y;

        if (names.empty()) {
            y += S(8.0f);
            y += WrapText(dl, ImVec2(origin.x + S(12.0f), y), inner - S(24.0f), t.noProfileYet, 13.0f, 20.0f,
                          theme::kTextSecondary);
            y += S(8.0f);
        }
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            ImGui::PushID(i);
            const ImVec2 a(origin.x, y);
            const ImVec2 b(origin.x + inner, y + S(32.0f));
            const Hit    hit = Press("##row", a, b - a);
            Fill(dl, a, b, theme::Line(0.06f * HoverOf(hit)), S(8.0f));
            dl->PushClipRect(a, ImVec2(b.x - S(32.0f), b.y), true);
            PutLine(dl, a.x + S(12.0f), a.y + S(6.0f), names[i].c_str(), 14.0f, 20.0f, theme::kText);
            dl->PopClipRect();
            if (i == active) DrawIcon(dl, Icon::Check, ImVec2(b.x - S(24.0f), a.y + S(8.0f)), theme::kTextSecondary);
            if (hit.clicked) {
                profiles::Activate(i);
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
            y += S(32.0f);
        }

        y += S(4.0f);
        dl->AddLine(ImVec2(origin.x + S(8.0f), std::floor(y) + 0.5f),
                    ImVec2(origin.x + inner - S(8.0f), std::floor(y) + 0.5f), Col(theme::Line(theme::kLine)), 1.0f);
        y += S(5.0f);

        auto action = [&](const char* id, Icon icon, const char* label, const ImVec4& color) {
            const ImVec2 a(origin.x, y);
            const ImVec2 b(origin.x + inner, y + S(32.0f));
            const Hit    hit   = Press(id, a, b - a);
            const float  hover = HoverOf(hit);
            Fill(dl, a, b, theme::Line(0.06f * hover), S(8.0f));
            const ImVec4 c = Mix(color, theme::kText, hover);
            DrawIcon(dl, icon, ImVec2(a.x + S(12.0f), a.y + S(8.0f)), c);
            PutLine(dl, a.x + S(36.0f), a.y + S(6.0f), label, 14.0f, 20.0f, c);
            y += S(32.0f);
            return hit.clicked;
        };
        if (action("##new", Icon::Plus, t.newFromCurrent, theme::kText)) {
            NewProfile();
            ImGui::CloseCurrentPopup();
        }
        if (action("##manage", Icon::List, t.manageProfiles, theme::kTextSecondary)) {
            g_page = Page::Settings;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void LinkPopover(ImVec2 anchor, const LinkView& link) {
        ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(S(300.0f), 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(16, 16));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, S(12.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, theme::Line(0.10f));
        const bool open = ImGui::BeginPopup("##linkinfo");
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        if (!open) return;

        ImDrawList*  dl     = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float  width  = S(268.0f);
        dl->AddCircleFilled(origin + V(4, 10), S(4.0f), Col(link.color));
        PutLine(dl, origin.x + S(16.0f), origin.y, link.label, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        const float bodyH = WrapText(dl, origin + V(0, 28), width, link.body, 13.0f, 20.0f, theme::kTextSecondary);
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(ImVec2(width, S(28.0f) + bodyH));
        ImGui::EndPopup();
    }

    void SavedBadge(ImDrawList* dl, float right, float centerY) {
        const double age = ImGui::GetTime() - g_savedAt;
        if (age > kSavedShow + kSavedFade) return;
        const float      fadeOut = static_cast<float>(std::clamp(1.0 - (age - kSavedShow) / kSavedFade, 0.0, 1.0));
        const AlphaScope fade(std::min(FadeIn(age), fadeOut));
        const char*      text = T().saved;
        const float      x    = right - TextWidth(text, 12.0f);
        PutLine(dl, x, centerY - S(10.0f), text, 12.0f, 20.0f, theme::kTextSecondary);
        DrawIcon(dl, Icon::Check, ImVec2(x - S(20.0f), centerY - S(8.0f)), theme::kTextSecondary);
    }

    bool Unsaved() { return !(SavedState::Current() == g_saved); }

    void SaveNow(const SavedState& current) {
        config::Save();
        g_saved   = current;
        g_savedAt = ImGui::GetTime();
    }

    void SaveButton(ImDrawList* dl, float& right, float top) {
        const strings::Text& t     = T();
        const bool           dirty = Unsaved();
        const float          width = S(12.0f + 8.0f + 8.0f + 12.0f) + TextWidth(t.save, 13.0f, Weight::Semibold);
        right -= S(4.0f) + width;
        const ImVec2     a(right, top);
        const ImVec2     b   = a + ImVec2(width, S(32.0f));
        const Hit        hit = Press("##save", a, b - a);
        const AlphaScope dim(dirty ? 1.0f : 0.5f);
        Tip(dirty ? t.saveChanges : nullptr);
        Raised(dl, a, b, S(8.0f), dirty ? HoverOf(hit) : 0.0f);
        dl->AddCircleFilled(a + V(16, 16), S(4.0f), Col(dirty ? theme::kWarning : theme::Line(0.16f)));
        PutLine(dl, a.x + S(28.0f), a.y + S(6.0f), t.save, 13.0f, 20.0f, theme::kText, Weight::Semibold);
        if (hit.clicked && dirty) SaveNow(SavedState::Current());
    }

    void RestartForUpdate() {
        updater::SetRestart(true);
        if (g_host.close) g_host.close();
    }

    bool UpdateFound(updater::Phase phase) {
        return phase == updater::Phase::Available || phase == updater::Phase::Downloading ||
               phase == updater::Phase::InstallFailed || phase == updater::Phase::Ready;
    }

    void OpenUpdate(updater::Phase phase) {
        if (phase == updater::Phase::Ready)
            RestartForUpdate();
        else
            g_updateOpen = true;
    }

    void UpdateButton(ImDrawList* dl, float& right, float top) {
        const updater::Status status = updater::GetStatus();
        if (!UpdateFound(status.phase)) return;
        const strings::Text& t = T();
        char                 label[96];
        if (status.phase == updater::Phase::Ready)
            std::snprintf(label, sizeof(label), "%s", t.updateRestart);
        else
            std::snprintf(label, sizeof(label), t.updateBadge, status.version.c_str());
        const float width = S(12.0f + 8.0f + 8.0f + 12.0f) + TextWidth(label, 13.0f, Weight::Semibold);
        right -= S(4.0f) + width;
        const ImVec2 a(right, top);
        const ImVec2 b   = a + ImVec2(width, S(32.0f));
        const Hit    hit = Press("##update", a, b - a);
        Raised(dl, a, b, S(8.0f), HoverOf(hit));
        dl->AddCircleFilled(a + V(16, 16), S(4.0f), Col(theme::kAccent));
        PutLine(dl, a.x + S(28.0f), a.y + S(6.0f), label, 13.0f, 20.0f, theme::kText, Weight::Semibold);
        if (hit.clicked) OpenUpdate(status.phase);
    }

    void Header() {
        const strings::Text& t      = T();
        ImDrawList*          dl     = ImGui::GetWindowDrawList();
        const ImVec2         origin = ImGui::GetWindowPos();
        const float          width  = ImGui::GetWindowWidth();
        const float          top    = origin.y + S(12.0f);
        g_inHeader                  = true;

        Fill(dl, origin, origin + ImVec2(width, S(kHeaderHeight)), theme::kDeep, 0.0f);
        const float lineY = std::floor(origin.y + S(kHeaderHeight)) - 0.5f;
        dl->AddLine(ImVec2(origin.x, lineY), ImVec2(origin.x + width, lineY), Col(theme::Line(theme::kLine)), 1.0f);
        if (g_host.logo != ImTextureID_Invalid) {
            const ImVec2 a = origin + V(20, 8);
            dl->AddImage(ImTextureRef(g_host.logo), a, a + ImVec2(S(40.0f) * g_host.logoAspect, S(40.0f)));
        }

        float right = origin.x + width - S(12.0f) - S(32.0f);
        if (IconButton("##close", ImVec2(right, top), Icon::Close, nullptr) && g_host.close) g_host.close();
        right -= S(4.0f + 32.0f);
        if (IconButton("##minimize", ImVec2(right, top), Icon::Minimize, nullptr) && g_host.minimize) g_host.minimize();
        right -= S(12.0f);

        const std::vector<std::string> names  = profiles::Names();
        const int                      active = profiles::ActiveIndex();
        const bool                     none   = active == profiles::kNone;
        const char*                    name   = none ? t.noProfile : names[active].c_str();
        const float                    labelW = TextWidth(t.profile, 13.0f);
        const float                    nameW  = std::min(TextWidth(name, 13.0f, Weight::Semibold), S(160.0f));
        const float profileW = std::max(S(152.0f), S(12.0f + 8.0f + 8.0f + 16.0f + 8.0f) + labelW + nameW);
        right -= profileW;
        {
            const ImVec2 a(right, top);
            const ImVec2 b   = a + ImVec2(profileW, S(32.0f));
            const Hit    hit = Press("##profile", a, b - a);
            Raised(dl, a, b, S(8.0f), HoverOf(hit));
            PutLine(dl, a.x + S(12.0f), a.y + S(6.0f), t.profile, 13.0f, 20.0f, theme::kTextMuted);
            const float nameX = a.x + S(20.0f) + labelW;
            dl->PushClipRect(ImVec2(nameX, a.y), ImVec2(b.x - S(32.0f), b.y), true);
            PutLine(dl, nameX, a.y + S(6.0f), name, 13.0f, 20.0f, none ? theme::kTextMuted : theme::kText,
                    Weight::Semibold);
            dl->PopClipRect();
            DrawIcon(dl, Icon::ChevronDown, ImVec2(b.x - S(24.0f), a.y + S(8.0f)), theme::kTextMuted);
            if (hit.clicked) ImGui::OpenPopup("##profilemenu");
            ProfileMenu(ImVec2(b.x, a.y + S(40.0f)));
        }
        right -= S(8.0f);

        const LinkView link  = DescribeLink(gamelink::GetStatus());
        const float    linkW = S(12.0f + 8.0f + 8.0f + 12.0f) + TextWidth(link.label, 13.0f, Weight::Semibold);
        right -= linkW;
        {
            const ImVec2 a(right, top);
            const ImVec2 b     = a + ImVec2(linkW, S(32.0f));
            const Hit    hit   = Press("##link", a, b - a);
            const float  hover = HoverOf(hit);
            Fill(dl, a, b, theme::Line(0.06f * hover), S(8.0f));
            dl->AddCircleFilled(a + V(16, 16), S(4.0f), Col(link.color));
            PutLine(dl, a.x + S(28.0f), a.y + S(6.0f), link.label, 13.0f, 20.0f,
                    Mix(theme::kTextSecondary, theme::kText, hover), Weight::Semibold);
            if (hit.clicked) ImGui::OpenPopup("##linkinfo");
            LinkPopover(ImVec2(b.x, a.y + S(40.0f)), link);
        }
        if (!state::autoSave) SaveButton(dl, right, top);
        UpdateButton(dl, right, top);
        SavedBadge(dl, right - S(16.0f), top + S(16.0f));

        g_inHeader     = false;
        g_headerBottom = S(kHeaderHeight);
    }

    void Nav() {
        const strings::Text& t = T();
        struct Tab {
            const char* label;
            Page        page;
        };
        const Tab    tabs[] = {{t.tabClicker, Page::Clicker},
                               {t.tabCombat, Page::Combat},
                               {t.tabArena, Page::Arena},
                               {t.tabSettings, Page::Settings}};
        ImDrawList*  dl     = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetWindowPos();
        float        x      = origin.x + S(kPageX);
        const float  y      = origin.y + S(68.0f);

        for (const Tab& tab : tabs) {
            ImGui::PushID(static_cast<int>(tab.page));
            const float  w = TextWidth(tab.label, 14.0f, Weight::Semibold) + S(32.0f);
            const ImVec2 a(x, y);
            const ImVec2 b        = a + ImVec2(w, S(32.0f));
            const Hit    hit      = Press("##tab", a, b - a);
            const float  hover    = HoverOf(hit);
            const bool   selected = g_page == tab.page;
            if (selected)
                Raised(dl, a, b, S(8.0f), 0.0f, 0.10f);
            else
                Fill(dl, a, b, theme::Line(0.04f * hover), S(8.0f));
            PutCentered(dl, a, b, tab.label, 14.0f,
                        selected ? theme::kText : Mix(theme::kTextSecondary, theme::kText, hover), Weight::Semibold);
            if (hit.clicked) g_page = tab.page;
            ImGui::PopID();
            x += w + S(4.0f);
        }
    }

    float RangeRow(const char* id, float x, float y, float width, const char* label, Settings& s,
                   const ValueField& field, const char* editTitle) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        PutLine(dl, x, y + S(4.0f), label, 13.0f, 20.0f, theme::kTextSecondary);
        const std::string text = FormatKind(ValueKind::Plain, s.*field.lo, field.hi ? &(s.*field.hi) : nullptr);
        const float       vw   = ValueWidth(text);
        const float       sx   = x + S(kLabelWidth + 12.0f);
        const float       sw   = x + width - vw - S(12.0f) - sx;
        ImGui::PushID(id);
        const SliderResult slider = Slider("##slider", ImVec2(sx, y + S(4.0f)), sw, &(s.*field.lo),
                                           field.hi ? &(s.*field.hi) : nullptr, field.vmin, field.vmax, 1.0f);
        if (ValueButton("##value", ImVec2(x + width - vw, y), vw, text) || slider.wantsEdit)
            OpenEdit(editTitle, s, field);
        ImGui::PopID();
        return S(28.0f);
    }

    void LiveCps(ImDrawList* dl, float x, float y, float width, bool left, bool enabled) {
        const strings::Text& t        = T();
        const float          measured = left ? state::leftMeasuredCps.load() : state::rightMeasuredCps.load();
        float&               shown    = left ? g_leftCpsShown : g_rightCpsShown;
        shown += (measured - shown) * std::min(1.0f, ImGui::GetIO().DeltaTime * kCpsAnimSpeed);
        if (std::fabs(measured - shown) < 0.05f) shown = measured;
        const bool  clicking = measured > 0.0f;
        const float lit      = Animate(left ? "##leftlit" : "##rightlit", clicking ? 1.0f : 0.0f);

        char number[16];
        std::snprintf(number, sizeof(number), "%.1f", static_cast<double>(shown));
        const float numberTop = TextTop(y + S(8.0f), S(40.0f), 40.0f);
        const float baseline  = numberTop + Ascent(40.0f, Weight::Semibold);
        PutText(dl, ImVec2(x, numberTop), number, 40.0f, Mix(theme::kTextMuted, theme::kAccent, lit), Weight::Semibold);
        const float unitX = x + TextWidth(number, 40.0f, Weight::Semibold) + S(8.0f);
        PutText(dl, ImVec2(unitX, baseline - Ascent(13.0f)), "CPS", 13.0f, theme::kTextSecondary);
        if (clicking) DrawRays(dl, ImVec2(unitX + TextWidth("CPS", 13.0f) + S(8.0f), y + S(8.0f)));

        const char* status = left ? t.holdLeft : t.holdRight;
        if (!enabled)
            status = t.off;
        else if (clicking)
            status = t.clicking;
        PutText(dl, ImVec2(x + width - TextWidth(status, 12.0f), baseline - Ascent(12.0f)), status, 12.0f,
                theme::kTextSecondary);
    }

    const char* TapName(TapMode mode) {
        const strings::Text& t = T();
        switch (mode) {
        case TapMode::STap:     return t.tapSTap;
        case TapMode::BlockHit: return t.tapBlockHit;
        case TapMode::WTap:     break;
        }
        return t.tapWTap;
    }

    std::string CombatSummary(const Settings& s) {
        std::string text;
        auto        add = [&text](const char* part) {
            if (!text.empty()) text += " · ";
            text += part;
        };
        if (s.leftSpikes) add(PresetName(MatchingPreset(s)));
        if (s.sprintReset) add(TapName(s.tapMode));
        if (s.jumpReset) add(T().jumpReset);
        return text;
    }

    float CombatRow(const Settings& s, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t = T();
        PutLine(dl, x, y + S(6.0f), t.tabCombat, 13.0f, 20.0f, theme::kTextSecondary);
        const ImVec2 a(x + S(kLabelWidth + 12.0f), y);
        const ImVec2 b(x + width, y + S(32.0f));
        const Hit    hit = Press("##combat", a, b - a);
        Raised(dl, a, b, S(8.0f), HoverOf(hit));
        const std::string summary = CombatSummary(s);
        const bool        on      = !summary.empty();
        dl->AddCircleFilled(a + V(16, 16), S(4.0f), Col(on ? theme::kSpike : theme::Line(theme::kChipLine)));
        const std::string label = FitText(on ? summary : t.off, b.x - a.x - S(64.0f), 14.0f, Weight::Semibold);
        PutLine(dl, a.x + S(28.0f), a.y + S(6.0f), label.c_str(), 14.0f, 20.0f,
                on ? theme::kText : theme::kTextSecondary, Weight::Semibold);
        DrawIcon(dl, Icon::ChevronRight, ImVec2(b.x - S(24.0f), a.y + S(8.0f)), theme::kTextMuted);
        if (hit.clicked) g_page = Page::Combat;
        return S(32.0f);
    }

    float ItemsBlock(ImDrawList* dl, float x, float y, float width, std::span<const items::CategoryInfo> categories,
                     uint8_t& mask, bool linked) {
        const strings::Text& t        = T();
        const float          top      = y;
        const float          baseline = TextTop(y, S(20.0f), 13.0f) + Ascent(13.0f);
        PutText(dl, ImVec2(x, baseline - Ascent(13.0f)), t.items, 13.0f, theme::kTextSecondary);
        PutText(dl, ImVec2(x + TextWidth(t.items, 13.0f) + S(8.0f), baseline - Ascent(12.0f)),
                mask ? t.onlyThese : t.anyItem, 12.0f, theme::kTextMuted);
        y += S(28.0f);

        const int   n     = static_cast<int>(categories.size());
        const float chipW = (width - S(4.0f) * static_cast<float>(n - 1)) / static_cast<float>(n);
        for (int i = 0; i < n; ++i) {
            ImGui::PushID(i);
            const auto bit = static_cast<uint8_t>(1u << i);
            if (Chip("##item", ImVec2(x + (chipW + S(4.0f)) * static_cast<float>(i), y), ImVec2(chipW, S(32.0f)),
                     strings::ItemLabel(categories[i].category), (mask & bit) != 0))
                mask = static_cast<uint8_t>(mask ^ bit);
            ImGui::PopID();
        }
        y += S(32.0f);
        if (mask != 0 && !linked) {
            y += S(8.0f);
            y += Warning(dl, ImVec2(x, y), width, t.filterNoLink);
        }
        return y - top;
    }

    struct SwitchRowResult {
        float height       = 0.0f;
        bool  valueClicked = false;
    };

    SwitchRowResult SwitchRow(const char* id, ImVec2 pos, float width, const char* label, const char* hint,
                              const ImVec4& hintColor, bool* value, const std::string& valueText = {}) {
        ImDrawList* dl      = ImGui::GetWindowDrawList();
        const float toggleX = pos.x + width - S(40.0f);
        const float vw      = valueText.empty() ? 0.0f : ValueWidth(valueText);
        const float textW   = toggleX - S(12.0f) - (valueText.empty() ? 0.0f : vw + S(12.0f)) - pos.x;
        const float hintH   = WrapHeight(textW, hint, 12.0f, 16.0f);
        const float textH   = S(20.0f) + hintH;
        const float h       = std::max(textH, S(28.0f));
        const float textTop = pos.y + (h - textH) * 0.5f;
        PutLine(dl, pos.x, textTop, label, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        WrapText(dl, ImVec2(pos.x, textTop + S(20.0f)), textW, hint, 12.0f, 16.0f, hintColor);

        SwitchRowResult result;
        result.height = h;
        ImGui::PushID(id);
        if (!valueText.empty())
            result.valueClicked =
                ValueButton("##value", ImVec2(toggleX - S(12.0f) - vw, pos.y + (h - S(28.0f)) * 0.5f), vw, valueText);
        Toggle("##toggle", ImVec2(toggleX, pos.y + (h - S(24.0f)) * 0.5f), value);
        ImGui::PopID();
        return result;
    }

    float MoreBlock(Settings& s, ImDrawList* dl, float x, float y, float width, bool linked) {
        const strings::Text& t      = T();
        const float          top    = y;
        const char*          label  = g_moreOpen ? t.fewer : t.more;
        const float          labelW = TextWidth(label, 13.0f, Weight::Semibold);
        const Hit            hit    = Press("##more", ImVec2(x, y), ImVec2(labelW + S(24.0f), S(32.0f)));
        const float          hover  = HoverOf(hit);
        PutLine(dl, x, y + S(6.0f), label, 13.0f, 20.0f, Mix(theme::kTextSecondary, theme::kText, hover),
                Weight::Semibold);
        const float turn = Animate(AnimKey(hit.id, 3), g_moreOpen ? 1.0f : 0.0f);
        DrawIcon(dl, Icon::ChevronDown, ImVec2(x + labelW + S(8.0f), y + S(8.0f)), theme::kTextMuted, turn * kPi);
        if (hit.clicked) g_moreOpen = !g_moreOpen;
        y += S(32.0f);
        if (!g_moreOpen) return y - top;

        y += S(8.0f);
        const float panelTop = y;
        const float px       = x + S(16.0f);
        const float pw       = width - S(32.0f);
        y += S(12.0f);

        const SwitchRowResult jitter = SwitchRow("##jitter", ImVec2(px, y), pw, t.jitter, t.jitterHint,
                                                 theme::kTextMuted, &s.jitter, FormatValue(s.jitterStrength));
        if (jitter.valueClicked)
            OpenEdit(t.editJitter, s, {&Settings::jitterStrength, nullptr, limits::kMinJitter, limits::kMaxJitter});
        y += jitter.height + S(12.0f);

        const SwitchRowResult inventory =
            SwitchRow("##inventory", ImVec2(px, y), pw, t.inventory, linked ? t.inventoryHint : t.needsLink,
                      linked ? theme::kTextMuted : theme::kWarningText, &s.inventory,
                      FormatRange(s.inventoryMinCps, &s.inventoryMaxCps));
        if (inventory.valueClicked)
            OpenEdit(t.editInventory, s,
                     {&Settings::inventoryMinCps, &Settings::inventoryMaxCps, limits::kMinCps, limits::kMaxCps});
        y += inventory.height + S(12.0f);

        y += SwitchRow("##breakblocks", ImVec2(px, y), pw, t.breakBlocks, linked ? t.breakBlocksHint : t.needsLink,
                       linked ? theme::kTextMuted : theme::kWarningText, &s.allowBreakingBlocks)
                 .height;
        y += S(12.0f);
        Inset(ImVec2(x, panelTop), ImVec2(x + width, y));
        return y - top;
    }

    float ColumnCard(Settings& s, bool left, ImVec2 pos, float width, bool linked) {
        const strings::Text& t       = T();
        ImDrawList*          dl      = ImGui::GetWindowDrawList();
        const float          x       = pos.x + S(kPad);
        const float          inner   = width - S(kPad * 2.0f);
        float                y       = pos.y + S(kPad);
        bool&                enabled = left ? s.leftEnabled : s.rightEnabled;
        ImGui::PushID(left ? "left" : "right");

        const char*       title  = left ? t.leftClick : t.rightClick;
        const BindTarget  target = left ? BindTarget::Left : BindTarget::Right;
        const int         vk     = left ? state::leftKey.load() : state::rightKey.load();
        const std::string key    = KeyLabel(target, vk, false);
        PutLine(dl, x, y, title, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        KeyCap("##key", ImVec2(x + TextWidth(title, 16.0f, Weight::Semibold) + S(8.0f), y),
               KeyCapWidth(key, 12.0f, S(24.0f)), S(24.0f), 12.0f, key, target, vk);
        Toggle("##on", ImVec2(x + inner - S(40.0f), y), &enabled);
        y += S(24.0f + 8.0f);

        LiveCps(dl, x, y, inner, left, enabled);
        y += S(48.0f + 20.0f);

        {
            const AlphaScope dim(0.4f + 0.6f * Animate("##dim", enabled ? 1.0f : 0.0f));
            if (left) {
                y += RangeRow("##range", x, y, inner, t.range, s,
                              {&Settings::leftMinCps, &Settings::leftMaxCps, limits::kMinCps, limits::kMaxCps},
                              t.editLeft);
                y += S(16.0f);
                y += CombatRow(s, dl, x, y, inner);
                y += S(16.0f);
                y += ItemsBlock(dl, x, y, inner, items::kLeftCategories, s.leftItemMask, linked);
                y += S(16.0f);
                y += MoreBlock(s, dl, x, y, inner, linked);
            } else {
                y += RangeRow("##range", x, y, inner, t.range, s,
                              {&Settings::rightMinCps, &Settings::rightMaxCps, limits::kMinCps, limits::kMaxCps},
                              t.editRight);
                y += S(16.0f);
                y += ItemsBlock(dl, x, y, inner, items::kRightCategories, s.rightItemMask, linked);
                if (s.rightItemMask & items::kRodBit) {
                    y += S(16.0f);
                    y += RangeRow("##rod", x, y, inner, t.rod, s,
                                  {&Settings::rodMinCps, &Settings::rodMaxCps, limits::kMinCps, limits::kMaxCps},
                                  t.editRod);
                }
                y += S(16.0f);
                y += Note(dl, ImVec2(x, y), inner, t.safeItems);
            }
        }
        y += S(kPad);
        ImGui::PopID();
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    float ClickerPage(Settings& s, ImVec2 origin, bool linked) {
        const float width = (S(kPageWidth) - S(kGap)) * 0.5f;
        const float left  = ColumnCard(s, true, origin, width, linked);
        const float right = ColumnCard(s, false, origin + ImVec2(width + S(kGap), 0.0f), width, linked);
        return std::max(left, right);
    }

    float StackedRow(const char* id, float x, float y, float width, const char* label, Settings& s,
                     const ValueField& field, ValueKind kind, float step, bool fill = true) {
        ImDrawList*       dl   = ImGui::GetWindowDrawList();
        const std::string text = FormatKind(kind, s.*field.lo, field.hi ? &(s.*field.hi) : nullptr);
        const float       tw   = TextWidth(text, 13.0f, Weight::Semibold);
        PutLine(dl, x, y, label, 13.0f, 20.0f, theme::kTextSecondary);
        ImGui::PushID(id);
        const Hit   hit   = Press("##value", ImVec2(x + width - tw - S(4.0f), y), ImVec2(tw + S(4.0f), S(20.0f)));
        const float hover = HoverOf(hit);
        if (hit.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
        Tip(T().clickToType);
        PutLine(dl, x + width - tw, y, text.c_str(), 13.0f, 20.0f, Mix(theme::kText, theme::kAccent, hover),
                Weight::Semibold);
        const SliderResult slider = Slider("##slider", ImVec2(x, y + S(24.0f)), width, &(s.*field.lo),
                                           field.hi ? &(s.*field.hi) : nullptr, field.vmin, field.vmax, step, fill);
        if (hit.clicked || slider.wantsEdit) OpenEdit(label, s, field);
        ImGui::PopID();
        return S(44.0f);
    }

    const char* TapHint(TapMode mode) {
        const strings::Text& t = T();
        switch (mode) {
        case TapMode::STap:     return t.tapSTapHint;
        case TapMode::BlockHit: return t.tapBlockHitHint;
        case TapMode::WTap:     break;
        }
        return t.tapWTapHint;
    }

    float SprintResetRows(Settings& s, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t   = T();
        const float          top = y;
        y += SwitchRow("##sprintreset", ImVec2(x, y), width, t.sprintReset, t.sprintResetHint, theme::kTextMuted,
                       &s.sprintReset)
                 .height;
        if (!s.sprintReset) return y - top;

        y += S(12.0f);
        const SegmentItem modes[] = {{t.tapWTap, nullptr}, {t.tapSTap, nullptr}, {t.tapBlockHit, nullptr}};
        const int picked = Segment("##tapmode", ImVec2(x, y), width, S(28.0f), modes, static_cast<int>(s.tapMode),
                                   theme::kDeep, S(10.0f), 13.0f);
        if (picked >= 0) s.tapMode = static_cast<TapMode>(picked);
        y += S(28.0f + 8.0f + 8.0f);
        y += WrapText(dl, ImVec2(x, y), width, TapHint(s.tapMode), 12.0f, 16.0f, theme::kTextMuted) + S(12.0f);

        y += StackedRow("##tapdelay", x, y, width, t.tapDelay, s,
                        {&Settings::tapDelay, nullptr, limits::kMinTapDelay, limits::kMaxTapDelay},
                        ValueKind::Milliseconds, 5.0f) +
             S(12.0f);
        y += StackedRow("##tapduration", x, y, width, t.tapDuration, s,
                        {&Settings::tapDuration, nullptr, limits::kMinTapDuration, limits::kMaxTapDuration},
                        ValueKind::TapLength, 5.0f) +
             S(12.0f);
        y += StackedRow("##tapchance", x, y, width, t.tapChance, s,
                        {&Settings::tapChance, nullptr, limits::kMinTapChance, limits::kMaxTapChance},
                        ValueKind::Percent, 5.0f);
        if (s.tapDuration <= 0.0f) {
            y += S(12.0f);
            y += StackedRow("##taprange", x, y, width, t.tapRange, s,
                            {&Settings::tapRange, nullptr, limits::kMinTapRange, limits::kMaxTapRange},
                            ValueKind::Blocks, 0.1f);
            y += S(4.0f) + WrapText(dl, ImVec2(x, y), width, t.tapRangeHint, 12.0f, 16.0f, theme::kTextMuted);
        }
        return y - top;
    }

    float JumpResetRows(Settings& s, float x, float y, float width) {
        const strings::Text& t   = T();
        const float          top = y;
        y +=
            SwitchRow("##jumpreset", ImVec2(x, y), width, t.jumpReset, t.jumpResetHint, theme::kTextMuted, &s.jumpReset)
                .height;
        if (!s.jumpReset) return y - top;
        y += S(12.0f);
        y += StackedRow("##jumpchance", x, y, width, t.tapChance, s,
                        {&Settings::jumpChance, nullptr, limits::kMinTapChance, limits::kMaxTapChance},
                        ValueKind::Percent, 5.0f);
        return y - top;
    }

    float ShapeCard(Settings& s, ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.shape, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        y += S(20.0f + 16.0f);
        const SegmentItem modes[] = {{t.aboveMax, nullptr}, {t.exactCps, nullptr}};
        const int mode = Segment("##heightmode", ImVec2(x, y), inner, S(28.0f), modes, static_cast<int>(s.spikeHeight),
                                 theme::kPage, S(10.0f), 13.0f);
        if (mode >= 0) s.spikeHeight = static_cast<SpikeHeight>(mode);
        y += S(36.0f + 16.0f);

        if (s.spikeHeight == SpikeHeight::AboveMax)
            y += StackedRow("##boost", x, y, inner, t.height, s,
                            {&Settings::spikeMinBoost, &Settings::spikeMaxBoost, limits::kMinBoost, limits::kMaxBoost},
                            ValueKind::Boost, 1.0f);
        else
            y += StackedRow("##target", x, y, inner, t.height, s,
                            {&Settings::spikeMinTarget, &Settings::spikeMaxTarget, limits::kMinCps, limits::kMaxCps},
                            ValueKind::Plain, 1.0f);
        y += S(16.0f);
        y += StackedRow(
            "##duration", x, y, inner, t.duration, s,
            {&Settings::spikeMinDuration, &Settings::spikeMaxDuration, limits::kMinDuration, limits::kMaxDuration},
            ValueKind::Milliseconds, 10.0f);
        y += S(16.0f);
        y += StackedRow("##ramp", x, y, inner, t.ramp, s,
                        {&Settings::spikeRamp, nullptr, limits::kMinRamp, limits::kMaxRamp}, ValueKind::Ramp, 10.0f);
        y += S(16.0f);
        y += StackedRow("##every", x, y, inner, t.frequency, s,
                        {&Settings::spikeMinEvery, &Settings::spikeMaxEvery, limits::kMinEvery, limits::kMaxEvery},
                        ValueKind::Every, 0.5f);
        y += S(16.0f);
        y += StackedRow("##cooldown", x, y, inner, t.cooldown, s,
                        {&Settings::spikeCooldown, nullptr, limits::kMinCooldown, limits::kMaxCooldown},
                        ValueKind::Milliseconds, 50.0f);
        y += S(kPad);
        return y - pos.y;
    }

    float TriggersCard(Settings& s, ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.triggers, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        y += S(20.0f + 4.0f + 12.0f);

        y += SwitchRow("##random", ImVec2(x, y), inner, t.random, t.randomHint, theme::kTextMuted, &s.spikeRandom)
                 .height;
        y += S(12.0f);
        {
            const AlphaScope dim(0.4f + 0.6f * Animate("##randomdim", s.spikeRandom ? 1.0f : 0.0f));
            y += SwitchRow("##onplayers", ImVec2(x + S(16.0f), y), inner - S(16.0f), t.onPlayers, t.onPlayersHint,
                           theme::kTextMuted, &s.spikesOnPlayers)
                     .height;
        }
        y += S(12.0f);
        y += SwitchRow("##opener", ImVec2(x, y), inner, t.opener, t.openerHint, theme::kTextMuted, &s.spikeOpener)
                 .height;
        y += S(12.0f);
        y +=
            SwitchRow("##hitreset", ImVec2(x, y), inner, t.hitReset, t.hitResetHint, theme::kTextMuted, &s.spikeHitSync)
                .height;
        y += S(12.0f);
        y += SwitchRow("##counter", ImVec2(x, y), inner, t.counter, t.counterHint, theme::kTextMuted, &s.spikeCounter)
                 .height;
        y += S(kPad);
        return y - pos.y;
    }

    void LegendItem(ImDrawList* dl, float& right, float y, const char* label, const ImVec4& color, float markW,
                    float markH) {
        right -= TextWidth(label, 12.0f);
        PutLine(dl, right, y, label, 12.0f, 20.0f, theme::kTextSecondary);
        right -= S(8.0f) + S(markW);
        const float cy = y + S(10.0f);
        Fill(dl, ImVec2(right, cy - S(markH) * 0.5f), ImVec2(right + S(markW), cy + S(markH) * 0.5f), color,
             S(std::min(markW, markH) * 0.5f));
        right -= S(16.0f);
    }

    float PreviewCard(const Settings& s, ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);
        UpdatePreview(s);

        PutLine(dl, x, y, t.simFight, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        float right = x + inner;
        LegendItem(dl, right, y, t.hits, theme::kPositive, 8.0f, 8.0f);
        LegendItem(dl, right, y, t.spikes, theme::kSpike, 12.0f, 3.0f);
        LegendItem(dl, right, y, "CPS", theme::kAccent, 12.0f, 2.0f);
        y += S(20.0f + 12.0f);

        DrawTimeline(dl, ImVec2(x, y), inner, g_preview.with, s.leftMinCps, s.leftMaxCps);
        y += S(140.0f + 12.0f);

        char stat[96];
        std::snprintf(stat, sizeof(stat), t.hitsEvery, g_preview.with.hits,
                      static_cast<int>(std::lround(g_preview.with.hitGapMs)));
        PutLine(dl, x, y, stat, 13.0f, 20.0f, theme::kText, Weight::Semibold);
        char versus[96];
        std::snprintf(versus, sizeof(versus), t.withoutSpikes,
                      static_cast<int>(std::lround(g_preview.without.hitGapMs)));
        PutLine(dl, x + TextWidth(stat, 13.0f, Weight::Semibold) + S(12.0f), y, versus, 13.0f, 20.0f,
                theme::kTextSecondary);
        char latency[64];
        std::snprintf(latency, sizeof(latency),
                      state::GetFightStats().latencyOrigin != LatencyOrigin::Default ? t.latencyValue
                                                                                     : t.latencyDefault,
                      static_cast<int>(std::lround(g_preview.latencyMs)));
        PutLine(dl, x + inner - TextWidth(latency, 12.0f), y, latency, 12.0f, 20.0f, theme::kTextMuted);
        y += S(20.0f + kPad);
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    float LatencySourceRow(Settings& s, ImDrawList* dl, float x, float y, float width);

    float SectionHead(const char* id, ImVec2 pos, float width, const char* title, const char* intro, bool* toggle) {
        ImDrawList* dl    = ImGui::GetWindowDrawList();
        const float textW = width - (toggle ? S(40.0f + 16.0f) : 0.0f);
        const float headH = S(28.0f) + WrapHeight(textW, intro, 13.0f, 20.0f);
        PutLine(dl, pos.x, pos.y, title, 20.0f, 28.0f, theme::kText, Weight::Semibold);
        WrapText(dl, ImVec2(pos.x, pos.y + S(28.0f)), textW, intro, 13.0f, 20.0f, theme::kTextSecondary);
        if (toggle) Toggle(id, ImVec2(pos.x + width - S(40.0f), pos.y + (headH - S(24.0f)) * 0.5f), toggle);
        return headH;
    }

    float FineTuneBar(ImDrawList* dl, ImVec2 a, float width) {
        const strings::Text& t     = T();
        const ImVec2         b     = a + ImVec2(width, S(48.0f));
        const Hit            hit   = Press("##finetune", a, b - a);
        const float          hover = HoverOf(hit);
        Fill(dl, a, b, Mix(theme::kCard, theme::kRaised, 0.5f * hover), S(12.0f));
        Outline(dl, a, b, theme::Line(theme::kCardLine), S(12.0f));
        PutLine(dl, a.x + S(20.0f), a.y + S(14.0f), t.fineTune, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        const float turn = Animate(AnimKey(hit.id, 3), g_fineTuneOpen ? 1.0f : 0.0f);
        DrawIcon(dl, Icon::ChevronDown, ImVec2(b.x - S(32.0f), a.y + S(16.0f)), theme::kTextMuted, turn * kPi);
        PutLine(dl, b.x - S(44.0f) - TextWidth(t.fineTuneHint, 12.0f), a.y + S(14.0f), t.fineTuneHint, 12.0f, 20.0f,
                theme::kTextMuted);
        if (hit.clicked) g_fineTuneOpen = !g_fineTuneOpen;
        return S(48.0f);
    }

    float SpikesSection(Settings& s, ImVec2 origin, float width) {
        const strings::Text& t  = T();
        ImDrawList*          dl = ImGui::GetWindowDrawList();
        float                y  = origin.y;
        y += SectionHead("##spikeson", origin, width, t.spikes, t.spikesIntro, &s.leftSpikes) + S(16.0f);

        const AlphaScope  dim(0.4f + 0.6f * Animate("##spikesdim", s.leftSpikes ? 1.0f : 0.0f));
        const int         match     = MatchingPreset(s);
        const SegmentItem presets[] = {
            {t.light, t.lightDesc}, {t.combo, t.comboDesc}, {t.aggressive, t.aggressiveDesc}, {t.custom, t.customDesc}};
        const int picked = Segment("##presets", ImVec2(origin.x, y), width, S(52.0f), presets, match < 0 ? 3 : match,
                                   theme::kDeep, S(12.0f), 14.0f);
        if (picked >= 0 && picked < 3) {
            ApplyPreset(kSpikePresets[picked], s);
            s.leftSpikes = true;
        } else if (picked == 3) {
            g_fineTuneOpen = true;
        }
        y += S(60.0f + 16.0f);
        y += PreviewCard(s, ImVec2(origin.x, y), width) + S(16.0f);
        y += FineTuneBar(dl, ImVec2(origin.x, y), width);

        if (g_fineTuneOpen) {
            y += S(16.0f);
            const float  cardW = (width - S(kGap)) * 0.5f;
            const ImVec2 left(origin.x, y);
            const ImVec2 right(origin.x + cardW + S(kGap), y);
            const float  h = std::max(ShapeCard(s, left, cardW), TriggersCard(s, right, cardW));
            Card(left, left + ImVec2(cardW, h));
            Card(right, right + ImVec2(cardW, h));
            y += h;
        }
        return y - origin.y;
    }

    float SprintResetCard(Settings& s, ImVec2 pos, float width) {
        const float y = pos.y + S(kPad);
        return S(kPad) + SprintResetRows(s, ImGui::GetWindowDrawList(), pos.x + S(kPad), y, width - S(kPad * 2.0f)) +
               S(kPad);
    }

    float JumpResetCard(Settings& s, ImVec2 pos, float width) {
        const float y = pos.y + S(kPad);
        return S(kPad) + JumpResetRows(s, pos.x + S(kPad), y, width - S(kPad * 2.0f)) + S(kPad);
    }

    float TimingCard(Settings& s, ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.timing, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        y += S(20.0f + 16.0f);
        y += LatencySourceRow(s, dl, x, y, inner) + S(8.0f);
        const AlphaScope dim(0.4f + 0.6f * Animate("##timingdim", s.leftSpikes && s.spikeHitSync ? 1.0f : 0.0f));
        y += StackedRow("##timing", x, y, inner, t.hitResetTiming, s,
                        {&Settings::spikeSyncOffset, nullptr, limits::kMinSyncOffset, limits::kMaxSyncOffset},
                        ValueKind::Offset, 5.0f, false);
        y += S(kPad);
        return y - pos.y;
    }

    float ResetsSection(Settings& s, ImVec2 origin, float width) {
        const strings::Text& t     = T();
        float                y     = origin.y;
        const float          cardW = (width - S(kGap)) * 0.5f;
        y += SectionHead("##resets", origin, width, t.resets, t.resetsIntro, nullptr) + S(16.0f);

        const ImVec2 left(origin.x, y);
        const ImVec2 right(origin.x + cardW + S(kGap), y);
        const float  sprintH = SprintResetCard(s, left, cardW);
        const float  jumpH   = JumpResetCard(s, right, cardW);
        const ImVec2 timing  = right + ImVec2(0.0f, jumpH + S(kGap));
        const float  timingH = std::max(TimingCard(s, timing, cardW), sprintH - jumpH - S(kGap));
        const float  h       = std::max(sprintH, jumpH + S(kGap) + timingH);
        Card(left, left + ImVec2(cardW, h));
        Card(right, right + ImVec2(cardW, jumpH));
        Card(timing, timing + ImVec2(cardW, timingH));
        return y + h - origin.y;
    }

    float CombatPage(Settings& s, ImVec2 origin, bool linked) {
        const float width = S(kPageWidth);
        float       y     = origin.y;
        if (!linked) y += Warning(ImGui::GetWindowDrawList(), ImVec2(origin.x, y), width, T().combatNoLink) + S(24.0f);
        y += SpikesSection(s, ImVec2(origin.x, y), width) + S(40.0f);
        y += ResetsSection(s, ImVec2(origin.x, y), width);
        return y - origin.y;
    }

    struct TileSpec {
        std::string   value;
        const char*   label;
        const ImVec4* dot;
    };

    float Tiles(ImDrawList* dl, ImVec2 pos, float width, int columns, std::span<const TileSpec> tiles, float valueSize,
                float valueLine, ImVec2 pad) {
        const float gap    = S(8.0f);
        const float tileW  = (width - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
        float       labelH = S(16.0f);
        for (const TileSpec& tile : tiles)
            labelH = std::max(
                labelH, WrapHeight(tileW - pad.x * 2.0f - (tile.dot ? S(10.0f) : 0.0f), tile.label, 12.0f, 16.0f));
        const float tileH = pad.y * 2.0f + S(valueLine) + labelH;
        const int   rows  = (static_cast<int>(tiles.size()) + columns - 1) / columns;

        for (size_t i = 0; i < tiles.size(); ++i) {
            const int    col = static_cast<int>(i) % columns;
            const int    row = static_cast<int>(i) / columns;
            const ImVec2 a(pos.x + (tileW + gap) * static_cast<float>(col),
                           pos.y + (tileH + gap) * static_cast<float>(row));
            const ImVec2 b = a + ImVec2(tileW, tileH);
            Fill(dl, a, b, theme::kPage, S(10.0f));
            Outline(dl, a, b, theme::Line(theme::kCardLine), S(10.0f));
            PutLine(dl, a.x + pad.x, a.y + pad.y, tiles[i].value.c_str(), valueSize, valueLine, theme::kText,
                    Weight::Semibold);
            float       labelX = a.x + pad.x;
            const float labelY = a.y + pad.y + S(valueLine);
            if (tiles[i].dot) {
                dl->AddCircleFilled(ImVec2(labelX + S(3.0f), labelY + S(8.0f)), S(3.0f), Col(*tiles[i].dot));
                labelX += S(10.0f);
            }
            WrapText(dl, ImVec2(labelX, labelY), b.x - pad.x - labelX, tiles[i].label, 12.0f, 16.0f,
                     theme::kTextSecondary);
        }
        return tileH * static_cast<float>(rows) + gap * static_cast<float>(rows - 1);
    }

    float TestCard(const Settings& s, ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.clickTest, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f);
        y += WrapText(dl, ImVec2(x, y), inner, t.clickTestIntro, 13.0f, 20.0f, theme::kTextSecondary);
        y += S(16.0f);

        const ImVec2 a(x, y);
        const ImVec2 b = a + ImVec2(inner, S(224.0f));
        const Hit  pad = Press("##pad", a, b - a, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        TestTarget target = TestTarget::None;
        if (pad.active) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
                target = TestTarget::Left;
            else if (ImGui::IsMouseDown(ImGuiMouseButton_Right))
                target = TestTarget::Right;
        }
        state::testing = target;
        if (target != TestTarget::None) g_testShown = target;
        const float live = Animate(AnimKey(pad.id, 2), target != TestTarget::None ? 1.0f : 0.0f);
        Fill(dl, a, b, theme::kPage, S(10.0f));
        Outline(dl, a, b, Mix(theme::Line(theme::kCardLine), theme::kAccent, live), S(10.0f));

        const bool        left   = g_testShown == TestTarget::Left;
        const ClickSeries series = LastBurst(left);
        DrawGraph(dl, a + V(12, 24), b - V(12, 24), series, left ? s.leftMinCps : s.rightMinCps,
                  left ? s.leftMaxCps : s.rightMaxCps, kGraphSamples);
        if (series.cps.size() < 2 && target == TestTarget::None) {
            const float labelW = TextWidth(t.holdHere, 14.0f, Weight::Semibold);
            const float startX = (a.x + b.x - labelW - S(24.0f)) * 0.5f;
            const float cy     = (a.y + b.y) * 0.5f;
            DrawIcon(dl, Icon::Pointer, ImVec2(startX, cy - S(8.0f)), theme::kTextSecondary);
            PutLine(dl, startX + S(24.0f), cy - S(10.0f), t.holdHere, 14.0f, 20.0f, theme::kTextSecondary,
                    Weight::Semibold);
        }
        y += S(224.0f + 16.0f);

        char average[16];
        std::snprintf(average, sizeof(average), "%.1f", series.average);
        const TileSpec tiles[] = {
            {average, t.avgCps, nullptr},
            {std::to_string(series.clicks), t.clicks, nullptr},
            {std::to_string(series.spikeClicks), t.inSpikes, &theme::kSpike},
            {std::to_string(series.hits), t.hits, &theme::kPositive},
        };
        y += Tiles(dl, ImVec2(x, y), inner, 4, tiles, 20.0f, 28.0f, V(12, 8));
        y += S(kPad);
        return y - pos.y;
    }

    const char* LatencyHint(LatencyOrigin origin) {
        const strings::Text& t = T();
        switch (origin) {
        case LatencyOrigin::Ping:    return t.latencyPingHint;
        case LatencyOrigin::Hits:    return t.latencyHint;
        case LatencyOrigin::Default: break;
        }
        return t.latencyDefaultHint;
    }

    float LatencyLine(ImDrawList* dl, const FightStats& f, float x, float y, float width) {
        const strings::Text& t     = T();
        const bool           known = f.latencyOrigin != LatencyOrigin::Default;
        char                 text[64];
        std::snprintf(text, sizeof(text), known ? t.latencyValue : t.latencyDefault,
                      static_cast<int>(std::lround(CurrentLatency())));
        dl->AddCircleFilled(ImVec2(x + S(4.0f), y + S(10.0f)), S(4.0f),
                            Col(known ? theme::kPositive : theme::kTextMuted));
        PutLine(dl, x + S(16.0f), y, text, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        return S(20.0f) + WrapText(dl, ImVec2(x + S(16.0f), y + S(20.0f)), width - S(16.0f),
                                   LatencyHint(f.latencyOrigin), 12.0f, 16.0f, theme::kTextMuted);
    }

    const char* LatencySourceName(LatencySource source) {
        const strings::Text& t = T();
        switch (source) {
        case LatencySource::Ping: return t.latencyPing;
        case LatencySource::Hits: return t.latencyHits;
        case LatencySource::Auto: break;
        }
        return t.latencyAuto;
    }

    float LatencySourceRow(Settings& s, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t       = T();
        const SegmentItem    items[] = {
            {t.latencyAuto, nullptr},
            {t.latencyPing, nullptr},
            {t.latencyHits, nullptr},
        };
        const float top = y;
        PutLine(dl, x, y, t.latencySource, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        y += S(20.0f);
        y += WrapText(dl, ImVec2(x, y), width, t.latencySourceHint, 12.0f, 16.0f, theme::kTextMuted) + S(8.0f);
        const int picked = Segment("##latencysource", ImVec2(x, y), width, S(32.0f), items,
                                   static_cast<int>(s.latencySource), theme::kPage, S(10.0f), 13.0f);
        if (picked >= 0) s.latencySource = static_cast<LatencySource>(picked);
        return y + S(32.0f + 8.0f) - top;
    }

    float StatsCard(const Settings& s, ImVec2 pos, float width, bool linked) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        const float resetW = ButtonWidth(t.reset, false);
        const float textW  = inner - resetW - S(8.0f);
        PutLine(dl, x, y, t.fightStats, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        const float introH =
            WrapText(dl, ImVec2(x, y + S(24.0f)), textW, t.fightStatsIntro, 13.0f, 20.0f, theme::kTextSecondary);
        if (Button("##reset", ImVec2(x + inner - resetW, y), t.reset, Look::Secondary)) state::fightStatsReset = true;
        y += std::max(S(24.0f) + introH, S(32.0f)) + S(16.0f);

        if (!linked) y += Warning(dl, ImVec2(x, y), inner, t.statsNoLink) + S(16.0f);

        const FightStats f = state::GetFightStats();
        char             rate[16];
        char             gap[16];
        if (f.clicksOnTarget > 0)
            std::snprintf(rate, sizeof(rate), "%.0f%%", 100.0 * f.hits / f.clicksOnTarget);
        else
            std::snprintf(rate, sizeof(rate), "–");
        if (f.hitGaps > 0)
            std::snprintf(gap, sizeof(gap), "%.0f ms", f.hitGapTotalMs / f.hitGaps);
        else
            std::snprintf(gap, sizeof(gap), "–");
        const TileSpec tiles[] = {
            {std::to_string(f.hits), t.hits, nullptr},
            {rate, t.hitRate, nullptr},
            {gap, t.betweenHits, nullptr},
            {std::to_string(f.bestCombo), t.bestCombo, nullptr},
        };
        {
            const AlphaScope dim(linked ? 1.0f : 0.45f);
            y += Tiles(dl, ImVec2(x, y), inner, 2, tiles, 24.0f, 32.0f, V(16, 12));
        }

        if (linked) y += LatencyLine(dl, f, x, y + S(16.0f), inner) + S(16.0f);
        y += S(16.0f);
        char link[64];
        std::snprintf(link, sizeof(link), t.latencySourceLink, LatencySourceName(s.latencySource));
        if (Button("##latencysource", ImVec2(x, y), link, Look::Secondary, Icon::ChevronRight)) g_page = Page::Combat;
        y += S(32.0f + kPad);
        return y - pos.y;
    }

    float ArenaPage(Settings& s, ImVec2 origin, bool linked) {
        const float  total    = S(kPageWidth) - S(kGap);
        const float  testW    = std::round(total * 1.35f / 2.35f);
        const float  statsW   = total - testW;
        const ImVec2 statsPos = origin + ImVec2(testW + S(kGap), 0.0f);
        const float  h        = std::max(TestCard(s, origin, testW), StatsCard(s, statsPos, statsW, linked));
        Card(origin, origin + ImVec2(testW, h));
        Card(statsPos, statsPos + ImVec2(statsW, h));
        return h;
    }

    int FilterNameChar(ImGuiInputTextCallbackData* data) {
        return (data->EventChar >= 0x20 && data->EventChar <= 0x7E) ? 0 : 1;
    }

    const char* NameErrorText(profiles::NameError error) {
        const strings::Text& t = T();
        switch (error) {
        case profiles::NameError::Empty:   return t.nameEmpty;
        case profiles::NameError::Taken:   return t.nameTaken;
        case profiles::NameError::TooMany: return t.maxProfiles;
        default:                           return nullptr;
        }
    }

    void DoImport() {
        const strings::Text&                   t       = T();
        const std::optional<profiles::Profile> profile = profilecode::Decode(g_importBuffer);
        if (!profile) {
            g_importError = t.importInvalid;
            return;
        }
        const int index = profiles::Add(profile->name, profile->settings);
        if (index == profiles::kNone) {
            g_importError = t.maxProfiles;
            return;
        }
        const std::vector<std::string> names = profiles::Names();
        char                           message[160];
        std::snprintf(message, sizeof(message), t.imported,
                      index < static_cast<int>(names.size()) ? names[index].c_str() : profile->name.c_str());
        ShowToast(message);
        g_importOpen      = false;
        g_importError     = nullptr;
        g_importBuffer[0] = '\0';
    }

    float ImportPanel(ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t   = T();
        const float          top = y;
        const float          px  = x + S(12.0f);
        const float          pw  = width - S(24.0f);
        y += S(12.0f);
        PutLine(dl, px, y, t.importLabel, 12.0f, 16.0f, theme::kTextSecondary);
        y += S(20.0f);
        const bool entered = TextField("##importcode", ImVec2(px, y), pw, g_importBuffer, "JAAJ1-…",
                                       ImGuiInputTextFlags_EnterReturnsTrue, g_focusImport, {32.0f, theme::kCard});
        if (ImGui::IsItemEdited()) g_importError = nullptr;
        y += S(32.0f);
        if (g_importError) {
            y += S(8.0f);
            y += WrapText(dl, ImVec2(px, y), pw, g_importError, 12.0f, 16.0f, theme::kNegativeText);
        }
        y += S(8.0f);
        const float importW = ButtonWidth(t.importButton, false);
        const float cancelW = ButtonWidth(t.cancel, false);
        const bool  doIt    = Button("##doimport", ImVec2(px + pw - importW, y), t.importButton, Look::Primary);
        const bool  cancel =
            Button("##cancelimport", ImVec2(px + pw - importW - S(8.0f) - cancelW, y), t.cancel, Look::Ghost);
        y += S(32.0f + 12.0f);
        Inset(ImVec2(x, top), ImVec2(x + width, y));
        if (doIt || entered) DoImport();
        if (cancel) g_importOpen = false;
        return y - top;
    }

    float EmptyProfiles(ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t   = T();
        const float          top = y;
        y += S(24.0f);
        y += WrapText(dl, ImVec2(x + S(16.0f), y), width - S(32.0f), t.noProfileYet, 13.0f, 20.0f,
                      theme::kTextSecondary, Weight::Medium, true);
        y += S(12.0f);
        const float buttonW = ButtonWidth(t.createProfile, true);
        if (Button("##create", ImVec2(x + (width - buttonW) * 0.5f, y), t.createProfile, Look::Primary, Icon::Plus))
            NewProfile();
        y += S(32.0f + 24.0f);
        Outline(dl, ImVec2(x, top), ImVec2(x + width, y), theme::Line(theme::kLineStrong), S(10.0f));
        return y - top;
    }

    Settings ProfileSettings(int index) {
        int                                  active = profiles::kNone;
        const std::vector<profiles::Profile> list   = profiles::Snapshot(active);
        if (index == active) return state::GetSettings();
        return index < static_cast<int>(list.size()) ? list[index].settings : state::GetSettings();
    }

    float RenameRow(int index, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t       = T();
        const float          top     = y;
        const float          saveW   = ButtonWidth(t.save, false);
        const bool           entered = TextField("##name", ImVec2(x, y), width - saveW - S(8.0f), g_nameBuffer, nullptr,
                                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter,
                                                 g_focusName, {32.0f, theme::kPage, 14.0f}, FilterNameChar);
        const bool           save    = Button("##save", ImVec2(x + width - saveW, y), t.save, Look::Primary);
        y += S(32.0f);
        if (entered || save) {
            g_nameError = profiles::Rename(index, g_nameBuffer);
            if (g_nameError == profiles::NameError::None) g_rowMode = RowMode::Normal;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) g_rowMode = RowMode::Normal;
        if (const char* error = NameErrorText(g_nameError)) {
            y += S(4.0f);
            y += WrapText(dl, ImVec2(x, y), width, error, 12.0f, 16.0f, theme::kNegativeText);
        }
        y += S(4.0f);
        y += WrapText(dl, ImVec2(x, y), width, t.renameHint, 12.0f, 16.0f, theme::kTextMuted);
        y += S(8.0f);
        return y - top;
    }

    float DeleteRow(int index, const std::string& name, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t       = T();
        const float          removeW = ButtonWidth(t.remove, false);
        const float          cancelW = ButtonWidth(t.cancel, false);
        const float          textW   = width - removeW - cancelW - S(16.0f);
        char                 title[96];
        std::snprintf(title, sizeof(title), t.deleteTitle, name.c_str());
        const float bodyH   = WrapHeight(textW, t.deleteBody, 12.0f, 16.0f);
        const float h       = std::max(S(20.0f) + bodyH, S(32.0f));
        const float textTop = y + (h - S(20.0f) - bodyH) * 0.5f;
        dl->PushClipRect(ImVec2(x, y), ImVec2(x + textW, y + h), true);
        PutLine(dl, x, textTop, title, 14.0f, 20.0f, theme::kText, Weight::Semibold);
        dl->PopClipRect();
        WrapText(dl, ImVec2(x, textTop + S(20.0f)), textW, t.deleteBody, 12.0f, 16.0f, theme::kTextSecondary);
        const float buttonY = y + (h - S(32.0f)) * 0.5f;
        const bool  remove  = Button("##remove", ImVec2(x + width - removeW, buttonY), t.remove, Look::Danger);
        const bool  cancel =
            Button("##cancel", ImVec2(x + width - removeW - S(8.0f) - cancelW, buttonY), t.cancel, Look::Ghost);
        if (cancel) g_rowMode = RowMode::Normal;
        if (remove) {
            profiles::Remove(index);
            char message[96];
            std::snprintf(message, sizeof(message), t.deleted, name.c_str());
            ShowToast(message);
            g_rowMode  = RowMode::Normal;
            g_rowIndex = -1;
        }
        return h + S(4.0f);
    }

    float SharePanel(int index, const std::string& name, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t    = T();
        const float          top  = y;
        const std::string    code = profilecode::Encode({name, ProfileSettings(index)});
        std::snprintf(g_codeBuffer, sizeof(g_codeBuffer), "%s", code.c_str());
        y += S(8.0f);
        y += WrapText(dl, ImVec2(x, y), width, t.shareHint, 12.0f, 16.0f, theme::kTextSecondary);
        y += S(4.0f);
        const float copyW = ButtonWidth(t.copy, false);
        bool        focus = false;
        TextField("##code", ImVec2(x, y), width - copyW - S(8.0f), g_codeBuffer, nullptr,
                  ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AutoSelectAll, focus, {32.0f, theme::kPage});
        if (Button("##copy", ImVec2(x + width - copyW, y), t.copy, Look::Secondary)) {
            ImGui::SetClipboardText(g_codeBuffer);
            ShowToast(t.copied);
        }
        y += S(32.0f + 8.0f);
        return y - top;
    }

    void SelectRowMode(int index, RowMode mode) {
        const bool alreadyOpen = g_rowIndex == index && g_rowMode == mode;
        g_rowMode              = alreadyOpen ? RowMode::Normal : mode;
        g_rowIndex             = index;
    }

    float NormalRow(int index, const std::string& name, bool isActive, ImDrawList* dl, float x, float y, float width) {
        const strings::Text& t      = T();
        const float          top    = y;
        const float          iconsW = S(32.0f * 3.0f);
        const float          badgeW = isActive ? TextWidth(t.active, 12.0f) + S(8.0f) : 0.0f;
        const float          nameW  = width - iconsW - badgeW;
        const Hit            pick   = Press("##pick", ImVec2(x, y), ImVec2(nameW, S(32.0f)));
        dl->PushClipRect(ImVec2(x, y), ImVec2(x + nameW, y + S(32.0f)), true);
        PutLine(dl, x, y + S(6.0f), name.c_str(), 14.0f, 20.0f,
                isActive || pick.hovered ? theme::kText : theme::kTextSecondary,
                isActive ? Weight::Semibold : Weight::Medium);
        dl->PopClipRect();
        if (pick.clicked && !isActive) profiles::Activate(index);
        if (isActive) PutLine(dl, x + nameW, y + S(6.0f), t.active, 12.0f, 20.0f, theme::kTextMuted);

        const float iconsX = x + width - iconsW;
        if (IconButton("##share", ImVec2(iconsX, y), Icon::Share, t.share, false, 6.0f))
            SelectRowMode(index, RowMode::Share);
        if (IconButton("##rename", ImVec2(iconsX + S(32.0f), y), Icon::Pencil, t.rename, false, 6.0f))
            StartRename(index);
        if (IconButton("##delete", ImVec2(iconsX + S(64.0f), y), Icon::Trash, t.remove, false, 6.0f))
            SelectRowMode(index, RowMode::Delete);
        y += S(32.0f);

        if (g_rowMode == RowMode::Share && g_rowIndex == index) y += SharePanel(index, name, dl, x, y, width - S(4.0f));
        y += S(4.0f);
        return y - top;
    }

    float ProfileRow(int index, const std::string& name, bool isActive, ImDrawList* dl, float x, float y, float width) {
        const float   top  = y;
        const RowMode mode = g_rowIndex == index ? g_rowMode : RowMode::Normal;
        const float   rx   = x + S(12.0f);
        const float   rw   = width - S(16.0f);
        ImGui::PushID(index);
        y += S(4.0f);

        switch (mode) {
        case RowMode::Rename: y += RenameRow(index, dl, rx, y, rw); break;
        case RowMode::Delete: y += DeleteRow(index, name, dl, rx, y, rw); break;
        default:              y += NormalRow(index, name, isActive, dl, rx, y, rw); break;
        }

        const ImVec2 a(x, top);
        const ImVec2 b(x + width, y);
        if (isActive) {
            g_layers->Behind(1, [&](ImDrawList* layer) { Raised(layer, a, b, S(10.0f), 0.0f); });
        } else if (ImGui::IsMouseHoveringRect(a, b) && ImGui::IsWindowHovered()) {
            g_layers->Behind(1, [&](ImDrawList* layer) { Fill(layer, a, b, theme::Line(0.03f), S(10.0f)); });
        }
        ImGui::PopID();
        return y - top;
    }

    float ProfilesCard(ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        const float newW    = ButtonWidth(t.newShort, true);
        const float importW = ButtonWidth(t.importButton, false);
        PutLine(dl, x, y + S(4.0f), t.profiles, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        if (Button("##new", ImVec2(x + inner - newW, y), t.newShort, Look::Primary, Icon::Plus)) NewProfile();
        if (Button("##import", ImVec2(x + inner - newW - S(8.0f) - importW, y), t.importButton, Look::Secondary)) {
            g_importOpen      = !g_importOpen;
            g_importError     = nullptr;
            g_importBuffer[0] = '\0';
            g_focusImport     = g_importOpen;
        }
        y += S(32.0f + 12.0f);
        y += WrapText(dl, ImVec2(x, y), inner, t.profilesIntro, 13.0f, 20.0f, theme::kTextSecondary);
        y += S(12.0f);
        if (g_importOpen) y += ImportPanel(dl, x, y, inner) + S(12.0f);

        const std::vector<std::string> names  = profiles::Names();
        const int                      active = profiles::ActiveIndex();
        if (g_rowIndex >= static_cast<int>(names.size())) {
            g_rowMode  = RowMode::Normal;
            g_rowIndex = -1;
        }
        if (names.empty()) {
            y += EmptyProfiles(dl, x, y, inner);
        } else {
            for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                if (i) y += S(4.0f);
                y += ProfileRow(i, names[i], i == active, dl, x, y, inner);
            }
        }
        y += S(kPad);
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    float KeysCard(ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.keys, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 8.0f);
        y += WrapText(dl, ImVec2(x, y), inner, t.keysIntro, 13.0f, 20.0f, theme::kTextSecondary);
        y += S(4.0f);

        struct KeyRow {
            const char* label;
            BindTarget  target;
            int         vk;
        };
        const KeyRow rows[] = {
            {t.keyLeft, BindTarget::Left, state::leftKey},
            {t.keyRight, BindTarget::Right, state::rightKey},
            {t.keyProfile, BindTarget::Profile, state::profileKey},
        };
        for (const KeyRow& row : rows) {
            y += S(8.0f);
            ImGui::PushID(static_cast<int>(row.target));
            PutLine(dl, x, y + S(10.0f), row.label, 14.0f, 20.0f, theme::kText);
            const std::string label = KeyLabel(row.target, row.vk, true);
            const float       w     = KeyCapWidth(label, 13.0f, S(32.0f));
            KeyCap("##key", ImVec2(x + inner - w, y + S(6.0f)), w, S(28.0f), 13.0f, label, row.target, row.vk);
            ImGui::PopID();
            y += S(40.0f);
        }
        y += S(kPad);
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    float LanguageCard(ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.language, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 12.0f);
        const SegmentItem languages[] = {{"English", nullptr}, {"Français", nullptr}};
        const int         picked      = Segment("##language", ImVec2(x, y), inner, S(32.0f), languages,
                                   state::language == Language::French ? 1 : 0, theme::kPage, S(10.0f), 14.0f);
        if (picked >= 0) state::language = picked == 1 ? Language::French : Language::English;
        y += S(40.0f + kPad);
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    float SavingCard(ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.saving, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 12.0f);
        bool autoSave = state::autoSave;
        y += SwitchRow("##autosave", ImVec2(x, y), inner, t.autoSave, t.autoSaveHint, theme::kTextMuted, &autoSave)
                 .height;
        state::autoSave = autoSave;
        y += S(16.0f);

        const std::filesystem::path folder = platform::ConfigPath().parent_path();
        const std::u8string         utf8   = folder.u8string();
        const std::string           text(utf8.begin(), utf8.end());
        PutLine(dl, x, y, t.configFolder, 12.0f, 16.0f, theme::kTextSecondary);
        y += S(16.0f + 4.0f);
        y += WrapText(dl, ImVec2(x, y), inner, text.c_str(), 12.0f, 16.0f, theme::kTextMuted);
        y += S(12.0f);
        if (Button("##openfolder", ImVec2(x, y), t.openFolder, Look::Secondary)) {
            std::error_code error;
            std::filesystem::create_directories(folder, error);
            platform::OpenFolder(folder);
        }
        y += S(32.0f + kPad);
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    std::string UpdateLine(const updater::Status& status) {
        const strings::Text& t = T();
        char                 found[64];
        std::snprintf(found, sizeof(found), t.updateAvailable, status.version.c_str());
        const char* detail = nullptr;
        switch (status.phase) {
        case updater::Phase::Checking:    detail = t.checking; break;
        case updater::Phase::UpToDate:    detail = t.upToDate; break;
        case updater::Phase::CheckFailed: detail = t.checkFailed; break;
        case updater::Phase::Idle:        break;
        default:                          detail = found; break;
        }
        char line[160];
        if (detail)
            std::snprintf(line, sizeof(line), t.versionStatus, updater::CurrentVersion(), detail);
        else
            std::snprintf(line, sizeof(line), t.versionOnly, updater::CurrentVersion());
        return line;
    }

    float UpdatesCard(ImVec2 pos, float width) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = pos.x + S(kPad);
        const float          inner = width - S(kPad * 2.0f);
        float                y     = pos.y + S(kPad);

        PutLine(dl, x, y, t.updates, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 12.0f);
        bool check = state::checkUpdates;
        y += SwitchRow("##checkupdates", ImVec2(x, y), inner, t.checkUpdates, t.checkUpdatesHint, theme::kTextMuted,
                       &check)
                 .height;
        if (check != state::checkUpdates) {
            state::checkUpdates = check;
            if (check) updater::CheckNow();
        }
        y += S(16.0f);

        const updater::Status status = updater::GetStatus();
        const bool            found  = UpdateFound(status.phase);
        const char*           label  = found ? t.updateInstall : t.checkNow;
        const float           labelW = ButtonWidth(label, false);
        const std::string     line   = UpdateLine(status);
        dl->PushClipRect(ImVec2(x, y), ImVec2(x + inner - labelW - S(12.0f), y + S(32.0f)), true);
        PutLine(dl, x, y + S(6.0f), line.c_str(), 13.0f, 20.0f, theme::kTextSecondary);
        dl->PopClipRect();
        if (Button("##checknow", ImVec2(x + inner - labelW, y), label, found ? Look::Primary : Look::Secondary)) {
            if (found)
                OpenUpdate(status.phase);
            else if (status.phase != updater::Phase::Checking)
                updater::CheckNow();
        }
        y += S(32.0f + kPad);
        Card(pos, ImVec2(pos.x + width, y));
        return y - pos.y;
    }

    float SettingsPage(ImVec2 origin) {
        const float  width = (S(kPageWidth) - S(kGap)) * 0.5f;
        const float  left  = ProfilesCard(origin, width);
        const float  save  = SavingCard(origin + ImVec2(0.0f, left + S(kGap)), width);
        const ImVec2 right = origin + ImVec2(width + S(kGap), 0.0f);
        const float  keys  = KeysCard(right, width);
        const float  lang  = LanguageCard(right + ImVec2(0.0f, keys + S(kGap)), width);
        const float  apps  = UpdatesCard(right + ImVec2(0.0f, keys + lang + S(kGap * 2.0f)), width);
        return std::max(left + S(kGap) + save, keys + lang + apps + S(kGap * 2.0f));
    }

    void PageArea(Settings& s, bool linked) {
        const ImGuiViewport* vp    = ImGui::GetMainViewport();
        const char*          ids[] = {"##clickerpage", "##spikespage", "##arenapage", "##settingspage"};
        ImGui::SetCursorScreenPos(ImVec2(vp->Pos.x, vp->Pos.y + S(kPageTop)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        const bool visible =
            ImGui::BeginChild(ids[static_cast<int>(g_page)], ImVec2(vp->Size.x, vp->Size.y - S(kPageTop)),
                              ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        ImGui::PopStyleVar();
        if (visible) {
            const ImVec2 origin = ImGui::GetCursorScreenPos() + ImVec2(S(kPageX), 0.0f);
            float        height = 0.0f;
            {
                Layers layers;
                g_layers = &layers;
                switch (g_page) {
                case Page::Clicker:  height = ClickerPage(s, origin, linked); break;
                case Page::Combat:   height = CombatPage(s, origin, linked); break;
                case Page::Arena:    height = ArenaPage(s, origin, linked); break;
                case Page::Settings: height = SettingsPage(origin); break;
                }
                g_layers = nullptr;
            }
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + height));
            ImGui::Dummy(ImVec2(S(kPageWidth), S(kPad)));
        }
        ImGui::EndChild();
    }

    void UnsavedDialog() {
        if (g_closePrompt) {
            ImGui::OpenPopup("##unsaved");
            g_closePrompt = false;
        }

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(S(380.0f), 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(20, 20));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, S(16.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Border, theme::Line(0.10f));
        const bool open = ImGui::BeginPopupModal("##unsaved", nullptr,
                                                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                                     ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
        if (!open) return;

        const strings::Text& t      = T();
        ImDrawList*          dl     = ImGui::GetWindowDrawList();
        const ImVec2         origin = ImGui::GetCursorScreenPos();
        const float          width  = S(340.0f);
        float                y      = origin.y;

        PutLine(dl, origin.x, y, t.unsavedTitle, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 8.0f);
        y += WrapText(dl, ImVec2(origin.x, y), width, t.unsavedBody, 13.0f, 20.0f, theme::kTextSecondary);
        y += S(20.0f);

        float x     = origin.x + width;
        auto  place = [&](const char* id, const char* label, Look look) {
            x -= ButtonWidth(label, false);
            const bool clicked = Button(id, ImVec2(x, y), label, look);
            x -= S(8.0f);
            return clicked;
        };
        const bool save    = place("##save", t.save, Look::Primary);
        const bool discard = place("##discard", t.dontSave, Look::Secondary);
        const bool cancel  = place("##cancel", t.cancel, Look::Ghost);

        const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
        if (save || enter) SaveNow(SavedState::Current());
        if (save || enter || discard) {
            g_closeConfirmed = true;
            ImGui::CloseCurrentPopup();
            if (g_host.close) g_host.close();
        } else if (cancel || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
            updater::SetRestart(false);
        }
        ImGui::EndPopup();
    }

    float NotesBox(ImVec2 pos, float width, const std::string& notes) {
        const float textW  = width - S(36.0f);
        const float textH  = WrapHeight(textW, notes.c_str(), 13.0f, 20.0f);
        const float height = std::min(textH + S(24.0f), S(180.0f));
        Fill(ImGui::GetWindowDrawList(), pos, pos + ImVec2(width, height), theme::kPage, S(10.0f));
        ImGui::SetCursorScreenPos(pos);
        if (ImGui::BeginChild("##notes", ImVec2(width, height), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground)) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            WrapText(ImGui::GetWindowDrawList(), at + V(12, 12), textW, notes.c_str(), 13.0f, 20.0f,
                     theme::kTextSecondary);
            ImGui::Dummy(ImVec2(textW, textH + S(24.0f)));
        }
        ImGui::EndChild();
        return height;
    }

    void ProgressBar(ImDrawList* dl, ImVec2 pos, float width, float progress) {
        const strings::Text& t = T();
        char                 label[64];
        std::snprintf(label, sizeof(label), t.updateProgress, static_cast<int>(progress * 100.0f));
        PutLine(dl, pos.x, pos.y, label, 13.0f, 20.0f, theme::kTextSecondary);
        const ImVec2 track = pos + V(0, 26);
        Fill(dl, track, track + ImVec2(width, S(6.0f)), theme::kPage, S(3.0f));
        Fill(dl, track, track + ImVec2(width * std::clamp(progress, 0.0f, 1.0f), S(6.0f)), theme::kAccent, S(3.0f));
    }

    void UpdateFooter(const updater::Status& status, ImVec2 pos, float width) {
        const strings::Text& t  = T();
        ImDrawList*          dl = ImGui::GetWindowDrawList();
        switch (status.phase) {
        case updater::Phase::Downloading: ProgressBar(dl, pos, width, status.progress); return;
        case updater::Phase::Ready:
            PutLine(dl, pos.x, pos.y + S(6.0f), t.updateRestarting, 13.0f, 20.0f, theme::kTextSecondary);
            if (!g_restartAsked) {
                g_restartAsked = true;
                ImGui::CloseCurrentPopup();
                RestartForUpdate();
            }
            return;
        default: break;
        }

        const bool  failed   = status.phase == updater::Phase::InstallFailed;
        const char* confirm  = failed ? t.updateRetry : t.updateInstall;
        const float confirmW = ButtonWidth(confirm, false);
        const float laterW   = ButtonWidth(t.updateLater, false);
        const bool  install  = Button("##install", ImVec2(pos.x + width - confirmW, pos.y), confirm, Look::Primary);
        const bool  later =
            Button("##later", ImVec2(pos.x + width - confirmW - S(8.0f) - laterW, pos.y), t.updateLater, Look::Ghost);
        if (install) updater::Install();
        if (later || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    }

    void UpdateDialog() {
        if (g_updateOpen) {
            ImGui::OpenPopup("##update");
            g_updateOpen = false;
        }

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(S(420.0f), 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(20, 20));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, S(16.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Border, theme::Line(0.10f));
        const bool open = ImGui::BeginPopupModal("##update", nullptr,
                                                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                                     ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
        if (!open) return;

        const strings::Text&  t      = T();
        const updater::Status status = updater::GetStatus();
        ImDrawList*           dl     = ImGui::GetWindowDrawList();
        const ImVec2          origin = ImGui::GetCursorScreenPos();
        const float           width  = S(380.0f);
        float                 y      = origin.y;
        char                  text[256];

        std::snprintf(text, sizeof(text), t.updateTitle, status.version.c_str());
        PutLine(dl, origin.x, y, text, 16.0f, 24.0f, theme::kText, Weight::Semibold);
        y += S(24.0f + 8.0f);
        std::snprintf(text, sizeof(text), t.updateCurrent, updater::CurrentVersion());
        y += WrapText(dl, ImVec2(origin.x, y), width, text, 13.0f, 20.0f, theme::kTextSecondary) + S(16.0f);
        if (!status.notes.empty()) y += NotesBox(ImVec2(origin.x, y), width, status.notes) + S(16.0f);
        y += Note(dl, ImVec2(origin.x, y), width, t.updateMinecraft) + S(16.0f);
        if (status.phase == updater::Phase::InstallFailed)
            y +=
                WrapText(dl, ImVec2(origin.x, y), width, t.updateFailed, 12.0f, 16.0f, theme::kNegativeText) + S(16.0f);

        UpdateFooter(status, ImVec2(origin.x, y), width);
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
        ImGui::Dummy(ImVec2(width, S(32.0f)));
        ImGui::EndPopup();
    }

    void SaveIfChanged() {
        const SavedState current = SavedState::Current();
        if (current == g_saved) return;
        const bool shortcut = ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S);
        const bool automatic =
            !ImGui::IsMouseDown(ImGuiMouseButton_Left) && (current.autoSave || current.autoSave != g_saved.autoSave);
        if (shortcut || automatic) SaveNow(current);
    }
}

namespace gui {
    void Init(const Host& host, float dpiScale, const theme::Fonts& fonts) {
        g_host  = host;
        g_scale = dpiScale;
        g_fonts = fonts;
        g_saved = SavedState::Current();
    }

    bool ConfirmClose() {
        if (g_closeConfirmed || state::autoSave || !Unsaved()) return true;
        g_closePrompt = true;
        return false;
    }

    bool IsDragArea(float x, float y) {
        if (g_popupOpen || y < 0.0f || y >= g_headerBottom) return false;
        return std::ranges::none_of(g_clickable, [&](const Rect& r) { return r.Contains(x, y); });
    }

    void Render() {
        g_clickable.clear();
        g_keyCapHovered = false;

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##main", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();

        if (const BindTarget rejected = state::bindRejected.exchange(BindTarget::None); rejected != BindTarget::None) {
            char message[160];
            std::snprintf(message, sizeof(message), T().keyTaken, ActionName(rejected));
            ShowToast(message);
        }

        Settings       s        = state::GetSettings();
        const Settings before   = s;
        const uint32_t revision = profiles::Revision();
        const bool     linked   = gamelink::GetStatus() == gamelink::Status::Active;

        Header();
        Nav();
        PageArea(s, linked);
        if (g_page != Page::Arena) state::testing = TestTarget::None;
        EditDialog(s);
        UnsavedDialog();
        UpdateDialog();

        if (state::binding.load() != BindTarget::None && !g_keyCapHovered &&
            (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)))
            state::binding = BindTarget::None;

        if (profiles::Revision() == revision && !(s == before))
            state::UpdateSettings([&](Settings& live) {
                if (live == before) live = s;
            });
        SaveIfChanged();
        g_popupOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

        DrawToast();
        ImGui::End();
    }
}
