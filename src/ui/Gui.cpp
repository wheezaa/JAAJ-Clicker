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
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config/Config.h"
#include "core/GameLink.h"
#include "core/Input.h"
#include "core/Items.h"
#include "core/ProfileCode.h"
#include "core/Profiles.h"
#include "core/Rhythm.h"
#include "core/State.h"
#include "core/Updater.h"
#include "platform/Platform.h"
#include "ui/Pixels.h"
#include "ui/Strings.h"
#include "ui/Theme.h"

namespace {
    using strings::T;

    constexpr float  kCpsAnimSpeed  = 8.0f;
    constexpr double kSavedSeconds  = 1.8;
    constexpr double kToastSeconds  = 2.6;
    constexpr double kPopInSeconds  = 0.1;
    constexpr float  kToggleSeconds = 0.09f;
    constexpr float  kAnimSteps     = 3.0f;
    constexpr double kTapPeriod     = 0.25;
    constexpr double kHeartPeriod   = 0.5;
    constexpr double kHeartFlash    = 0.12;
    constexpr double kBurstGapMs    = 600.0;
    constexpr float  kGraphMinTop   = 16.0f;
    constexpr size_t kRoomyMenu     = 8;
    constexpr int    kBarSegments   = static_cast<int>(limits::kMaxCps);
    constexpr float  kShadowAlpha   = 0.63f;
    constexpr float  kOffIconAlpha  = 0.55f;

    enum class Page { Clicker, Arena, Settings };

    struct Rect {
        ImVec2 min;
        ImVec2 max;
        bool   Contains(float x, float y) const { return x >= min.x && x < max.x && y >= min.y && y < max.y; }
    };

    struct SavedState {
        Settings settings;
        int      leftKey      = 0;
        int      rightKey     = 0;
        int      profileKey   = 0;
        Language language     = Language::English;
        uint32_t revision     = 0;
        bool     checkUpdates = true;
        bool     sounds       = true;

        bool operator==(const SavedState&) const = default;

        static SavedState Current() {
            return {state::GetSettings(), state::leftKey,       state::rightKey,     state::profileKey,
                    state::language,      profiles::Revision(), state::checkUpdates, state::sounds};
        }
    };

    gui::Host    g_host;
    float        g_scale = 1.0f;
    float        g_pixel = theme::kArtPixel;
    theme::Fonts g_fonts;

    bool              g_inHeader     = false;
    float             g_headerBottom = 0.0f;
    bool              g_popupOpen    = false;
    std::vector<Rect> g_clickable;

    Page               g_page          = Page::Clicker;
    bool               g_moreOpen      = false;
    std::optional<int> g_slotShown     = std::nullopt;
    float              g_leftCpsShown  = 0.0f;
    float              g_rightCpsShown = 0.0f;
    bool               g_keyCapHovered = false;
    TestTarget         g_testShown     = TestTarget::Left;

    SavedState                g_saved;
    std::optional<SavedState> g_failedSave;
    double                    g_savedAt      = -100.0;
    bool                      g_updateOpen   = false;
    bool                      g_restartAsked = false;
    std::string               g_toast;
    double                    g_toastAt = -100.0;

    float S(float v) { return std::round(v * g_scale); }

    ImVec2 V(float x, float y) { return {S(x), S(y)}; }

    float ArtPixel(float size) { return std::max(1.0f, std::ceil(size * g_scale - 0.5f)); }

    ImU32 Col(const ImVec4& c) { return ImGui::GetColorU32(c); }

    ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    }

    float Slide(ImGuiID key, float target, float seconds) {
        ImGuiStorage* store = ImGui::GetStateStorage();
        float         value = store->GetFloat(key, target);
        const float   step  = ImGui::GetIO().DeltaTime / seconds;
        value               = target > value ? std::min(target, value + step) : std::max(target, value - step);
        store->SetFloat(key, value);
        return std::round(value * kAnimSteps) / kAnimSteps;
    }

    enum class Type { Small, SmallStrong, Body, Strong, Title, Large, Huge };

    struct Face {
        ImFont* font;
        float   px;
        float   line;
    };

    Face FaceOf(Type type) {
        const auto text  = [](float size) { return S(size * theme::kFontEm); };
        const auto pixel = [](float size) { return ArtPixel(size) * theme::kPixelFontEm; };
        switch (type) {
        case Type::Small:       return {g_fonts.regular, text(theme::kSmallSize), S(theme::kSmallLine)};
        case Type::SmallStrong: return {g_fonts.medium, text(theme::kSmallSize), S(theme::kSmallLine)};
        case Type::Strong:      return {g_fonts.medium, text(theme::kTextSize), S(theme::kTextLine)};
        case Type::Title:       return {g_fonts.pixel, pixel(theme::kArtPixel), S(theme::kTitleLine)};
        case Type::Large:       return {g_fonts.pixel, pixel(theme::kLargePixel), S(theme::kLargeLine)};
        case Type::Huge:        return {g_fonts.pixel, pixel(theme::kHugePixel), S(theme::kHugeLine)};
        case Type::Body:        break;
        }
        return {g_fonts.regular, text(theme::kTextSize), S(theme::kTextLine)};
    }

    float TextWidth(const std::string& text, Type type) {
        const Face face = FaceOf(type);
        return std::ceil(face.font->CalcTextSizeA(face.px, FLT_MAX, 0.0f, text.c_str()).x);
    }

    std::string FitText(std::string text, float width, Type type) {
        if (TextWidth(text, type) <= width) return text;
        static constexpr const char* kEllipsis = "…";
        while (!text.empty() && TextWidth(text + kEllipsis, type) > width) {
            text.pop_back();
            while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0u) == 0x80u) text.pop_back();
        }
        while (text.ends_with(' ')) text.pop_back();
        return text + kEllipsis;
    }

    void PutText(ImDrawList* dl, ImVec2 pos, float height, const std::string& text, Type type, const ImVec4& color) {
        const Face face = FaceOf(type);
        dl->AddText(face.font, face.px, ImVec2(std::round(pos.x), std::round(pos.y + (height - face.px) * 0.5f)),
                    Col(color), text.c_str());
    }

    void PutLine(ImDrawList* dl, ImVec2 pos, const std::string& text, Type type, const ImVec4& color) {
        PutText(dl, pos, FaceOf(type).line, text, type, color);
    }

    void PutRight(ImDrawList* dl, ImVec2 topRight, const std::string& text, Type type, const ImVec4& color) {
        PutLine(dl, topRight - ImVec2(TextWidth(text, type), 0.0f), text, type, color);
    }

    void PutCentered(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& text, Type type, const ImVec4& color) {
        PutText(dl, ImVec2((a.x + b.x - TextWidth(text, type)) * 0.5f, a.y), b.y - a.y, text, type, color);
    }

    float WrapText(ImDrawList* dl, ImVec2 pos, float width, const char* text, Type type, const ImVec4& color,
                   bool center = false) {
        const Face  face = FaceOf(type);
        const char* cur  = text;
        const char* end  = text + std::strlen(text);
        float       y    = pos.y;
        while (cur < end) {
            const char* stop = face.font->CalcWordWrapPosition(face.px, cur, end, std::max(width, 1.0f));
            if (stop <= cur) stop = end;
            if (dl) {
                const std::string line(cur, stop);
                const float       x = center ? pos.x + (width - TextWidth(line, type)) * 0.5f : pos.x;
                PutText(dl, ImVec2(x, y), face.line, line, type, color);
            }
            y += face.line;
            cur = stop;
            while (cur < end && (*cur == ' ' || *cur == '\n')) ++cur;
        }
        return y - pos.y;
    }

    void Fill(ImDrawList* dl, ImVec2 a, ImVec2 b, const ImVec4& color) {
        dl->AddRectFilled(a, b, Col(color), theme::kRadius);
    }

    void Rim(ImDrawList* dl, ImVec2 a, ImVec2 b, float pixels, const ImVec4& color) {
        const ImVec2 grow(g_pixel * pixels, g_pixel * pixels);
        Fill(dl, a - grow, b + grow, color);
    }

    void Bevel(ImDrawList* dl, ImVec2 a, ImVec2 b, const ImVec4& light, const ImVec4& dark) {
        const float p = g_pixel;
        Fill(dl, ImVec2(a.x, b.y - p), b, dark);
        Fill(dl, ImVec2(b.x - p, a.y), b, dark);
        Fill(dl, a, ImVec2(b.x, a.y + p), light);
        Fill(dl, a, ImVec2(a.x + p, b.y), light);
    }

    void Panel(ImDrawList* dl, ImVec2 a, ImVec2 b) {
        Rim(dl, a, b, 1.0f, theme::kDeep);
        Fill(dl, a, b, theme::kPanel);
        Bevel(dl, a, b, theme::kEdge, theme::kPage);
    }

    ImVec2 Card(ImDrawList* dl, ImVec2 a, ImVec2 size) {
        Fill(dl, a, a + size, theme::kCard);
        Bevel(dl, a, a + size, theme::kDeep, theme::kCardEdge);
        return a + V(theme::kSpaceL, theme::kSpaceL);
    }

    void Veil(ImDrawList* dl, ImVec2 a, ImVec2 b, const ImVec4& background) {
        Rim(dl, a, b, 2.0f, theme::Alpha(background, theme::kDisabledAlpha));
    }

    void Well(ImDrawList* dl, ImVec2 a, ImVec2 b, bool lit) {
        Rim(dl, a, b, 1.0f, lit ? theme::kText : theme::kEdge);
        Fill(dl, a, b, theme::kDeep);
    }

    template <typename Content>
    float Inset(ImDrawList* dl, ImVec2 pos, float width, Content content) {
        const ImVec2 pad = V(theme::kSpaceM, theme::kSpaceM);
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        const float height = content(pos + pad, width - pad.x * 2.0f) + pad.y * 2.0f;
        dl->ChannelsSetCurrent(0);
        Fill(dl, pos, pos + ImVec2(width, height), theme::kDeep);
        dl->ChannelsMerge();
        return height;
    }

    void Tip(const std::string& text) {
        if (text.empty() || !ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) return;
        const Face face = FaceOf(Type::Small);
        ImGui::PushFont(face.font, theme::kSmallSize * theme::kFontEm);
        if (ImGui::BeginTooltip()) {
            ImGui::PushTextWrapPos(S(theme::kLinkWidth));
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::PopFont();
    }

    using Art = std::span<const std::string_view>;

    template <typename Shade>
    void DrawArt(ImDrawList* dl, ImVec2 pos, Art art, float cell, Shade shade) {
        for (size_t y = 0; y < art.size(); ++y) {
            const std::string_view row = art[y];
            const float            top = pos.y + cell * static_cast<float>(y);
            for (size_t x = 0; x < row.size();) {
                size_t end = x + 1;
                while (end < row.size() && row[end] == row[x]) ++end;
                if (row[x] != '.')
                    Fill(dl, ImVec2(pos.x + cell * static_cast<float>(x), top),
                         ImVec2(pos.x + cell * static_cast<float>(end), top + cell), shade(row[x]));
                x = end;
            }
        }
    }

    float IconSize() { return S(theme::kSpaceL); }

    void DrawIcon(ImDrawList* dl, Art icon, ImVec2 pos, const ImVec4& color) {
        const float inset = std::floor((IconSize() - g_pixel * static_cast<float>(icon.size())) * 0.5f);
        DrawArt(dl, pos + ImVec2(inset, inset), icon, g_pixel, [&](char) { return color; });
    }

    float Notice(ImDrawList* dl, ImVec2 pos, float width, const char* text, const ImVec4& color) {
        const float indent = IconSize() + S(theme::kSpaceS);
        DrawIcon(dl, pixels::kWarning, pos + V(0.0f, theme::kIconNudge), color);
        return WrapText(dl, pos + ImVec2(indent, 0.0f), width - indent, text, Type::Small, color);
    }

    struct Hit {
        bool    clicked = false;
        bool    hovered = false;
        bool    active  = false;
        ImGuiID id      = 0;

        bool Pressed() const { return active && hovered; }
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

    enum class Look { Normal, Primary, Danger };

    struct Skin {
        ImVec4 fill;
        ImVec4 hover;
        ImVec4 light;
        ImVec4 dark;
        ImVec4 text;
    };

    Skin SkinOf(Look look) {
        switch (look) {
        case Look::Primary:
            return {theme::kAccent, theme::kAccentHover, theme::kAccentLight, theme::kAccentDark, theme::kDeep};
        case Look::Danger:
            return {theme::kHeart, theme::kHeartHover, theme::kHeartLight, theme::kHeartDark, theme::kDeep};
        case Look::Normal: break;
        }
        return {theme::kRaised, theme::kRaisedHover, theme::kEdge, theme::kCard, theme::kText};
    }

    float Raised(ImDrawList* dl, ImVec2 a, ImVec2 b, const Skin& skin, bool hovered, bool sunken) {
        Rim(dl, a, b, 1.0f, theme::kDeep);
        Fill(dl, a, b, hovered ? skin.hover : skin.fill);
        Bevel(dl, a, b, sunken ? skin.dark : skin.light, sunken ? skin.light : skin.dark);
        return sunken ? g_pixel : 0.0f;
    }

    constexpr Art kNoArt;

    struct ButtonSpec {
        std::string label;
        Look        look     = Look::Normal;
        Art         icon     = kNoArt;
        Art         endIcon  = kNoArt;
        float       width    = 0.0f;
        bool        selected = false;
        bool        disabled = false;
    };

    Type LabelType(const ButtonSpec& spec) { return spec.look == Look::Normal ? Type::Body : Type::Strong; }

    float ContentWidth(const ButtonSpec& spec) {
        const float icon = IconSize() + S(theme::kSpaceS);
        return TextWidth(spec.label, LabelType(spec)) + (spec.icon.empty() ? 0.0f : icon) +
               (spec.endIcon.empty() ? 0.0f : icon);
    }

    float ButtonWidth(const ButtonSpec& spec) {
        return spec.width > 0.0f ? spec.width : ContentWidth(spec) + S(theme::kSpaceM * 2.0f);
    }

    bool Button(const char* id, ImVec2 pos, const ButtonSpec& spec) {
        const ImVec2 size(ButtonWidth(spec), S(theme::kControl));
        ImGui::BeginDisabled(spec.disabled);
        const Hit hit = Press(id, pos, size);
        ImGui::EndDisabled();

        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        const ImVec2 end  = pos + size;
        Skin         skin = SkinOf(spec.look);
        float        drop = 0.0f;
        if (spec.disabled) {
            skin.text = theme::kTextMuted;
            Rim(dl, pos, end, 1.0f, theme::kDeep);
            Fill(dl, pos, end, theme::kCard);
        } else {
            const bool pressed = hit.Pressed();
            Raised(dl, pos, end, skin, hit.hovered, pressed || spec.selected);
            drop = pressed ? g_pixel : 0.0f;
        }

        float       x     = std::round(pos.x + (size.x - ContentWidth(spec)) * 0.5f);
        const float iconY = std::round(pos.y + (size.y - IconSize()) * 0.5f) + drop;
        if (!spec.icon.empty()) {
            DrawIcon(dl, spec.icon, ImVec2(x, iconY), skin.text);
            x += IconSize() + S(theme::kSpaceS);
        }
        PutText(dl, ImVec2(x, pos.y + drop), size.y, spec.label, LabelType(spec), skin.text);
        if (!spec.endIcon.empty())
            DrawIcon(dl, spec.endIcon, ImVec2(x + TextWidth(spec.label, LabelType(spec)) + S(theme::kSpaceS), iconY),
                     skin.text);
        return hit.clicked;
    }

    bool IconButton(const char* id, ImVec2 pos, Art icon, const char* tooltip) {
        const ImVec2 size = V(theme::kControl, theme::kControl);
        const Hit    hit  = Press(id, pos, size);
        Tip(tooltip);
        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        const Skin   skin = SkinOf(Look::Normal);
        const float  drop = Raised(dl, pos, pos + size, skin, hit.hovered, hit.Pressed());
        const ImVec2 inset((size.x - IconSize()) * 0.5f, (size.y - IconSize()) * 0.5f);
        DrawIcon(dl, icon, pos + inset + ImVec2(0.0f, drop), skin.text);
        return hit.clicked;
    }

    ImVec2 ToggleSize() {
        const float rim = g_pixel * 4.0f;
        return V(theme::kToggleWidth, theme::kToggleHeight) + ImVec2(rim, rim);
    }

    void Toggle(const char* id, ImVec2 pos, bool* value, const char* tooltip = "") {
        const Hit hit = Press(id, pos, ToggleSize());
        Tip(tooltip);
        if (hit.clicked) *value = !*value;

        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        const bool   on   = *value;
        const ImVec2 a    = pos + ImVec2(g_pixel * 2.0f, g_pixel * 2.0f);
        const ImVec2 b    = a + V(theme::kToggleWidth, theme::kToggleHeight);
        const float  knob = S(theme::kToggleKnob);
        const float  at   = Slide(hit.id, on ? 1.0f : 0.0f, kToggleSeconds);
        Rim(dl, a, b, 2.0f, hit.hovered ? theme::kText : theme::kEdge);
        Rim(dl, a, b, 1.0f, theme::kDeep);
        Fill(dl, a, b, on ? theme::kAccent : theme::kDeep);
        if (on)
            PutCentered(dl, a, b - ImVec2(knob, 0.0f), "ON", Type::Title, theme::kDeep);
        else
            PutCentered(dl, a + ImVec2(knob, 0.0f), b, "OFF", Type::Title, theme::kTextSecondary);

        const ImVec2 k(std::round(a.x + (b.x - a.x - knob) * at), a.y);
        const ImVec2 end(k.x + knob, b.y);
        Fill(dl, k - ImVec2(at > 0.0f ? g_pixel : 0.0f, 0.0f), end + ImVec2(at < 1.0f ? g_pixel : 0.0f, 0.0f),
             theme::kDeep);
        Fill(dl, k, end, on ? theme::kTextSecondary : theme::kTextMuted);
        Fill(dl, k, end - ImVec2(g_pixel, g_pixel * 2.0f), on ? theme::kText : theme::kTextSecondary);
    }

    struct BarTrack {
        float x0;
        float pitch;
        float vmin;
        float vmax;

        float ToX(float v) const { return std::round(x0 + (v - vmin + 0.5f) * pitch); }

        float ToValue(float x) const { return std::clamp(std::round((x - x0) / pitch - 0.5f + vmin), vmin, vmax); }
    };

    constexpr int kLowThumb  = 1;
    constexpr int kHighThumb = 2;

    int NearestThumb(const BarTrack& track, float mouseX, float lo, float hi) {
        if (lo == hi) return mouseX < track.ToX(lo) ? kLowThumb : kHighThumb;
        return std::fabs(mouseX - track.ToX(lo)) <= std::fabs(mouseX - track.ToX(hi)) ? kLowThumb : kHighThumb;
    }

    void DragThumb(const BarTrack& track, int thumb, float mouseX, float& lo, float& hi) {
        const float value = track.ToValue(mouseX);
        if (thumb == kLowThumb)
            lo = std::min(value, hi);
        else
            hi = std::max(value, lo);
    }

    void BarThumb(ImDrawList* dl, float x, float top, float bottom) {
        const float  half = std::round(S(theme::kThumbWidth) * 0.5f);
        const ImVec2 a(x - half, top);
        const ImVec2 b(x + half, bottom);
        Rim(dl, a, b, 1.0f, theme::kDeep);
        Fill(dl, a, b, theme::kTextSecondary);
        Fill(dl, a, b - ImVec2(g_pixel, g_pixel * 2.0f), theme::kText);
    }

    bool CpsBar(const char* id, ImVec2 pos, float width, float& lo, float& hi, float live) {
        const ImVec2   size(width, S(theme::kBarHeight));
        const Hit      hit   = Press(id, pos, size);
        const float    inner = width - S(theme::kSpaceXs) + g_pixel;
        const float    pitch = std::floor(inner / static_cast<float>(kBarSegments));
        const float    start = pos.x + std::round((width - pitch * kBarSegments + g_pixel) * 0.5f);
        const BarTrack track{start - g_pixel * 0.5f, pitch, limits::kMinCps, limits::kMaxCps};

        ImGuiStorage* store   = ImGui::GetStateStorage();
        const float   mouseX  = ImGui::GetIO().MousePos.x;
        int           grabbed = store->GetInt(hit.id, 0);
        if (ImGui::IsItemActivated()) grabbed = NearestThumb(track, mouseX, lo, hi);
        if (hit.active && grabbed && ImGui::GetIO().MouseDelta.x != 0.0f) DragThumb(track, grabbed, mouseX, lo, hi);
        if (!hit.active) grabbed = 0;
        store->SetInt(hit.id, grabbed);

        ImDrawList* dl  = ImGui::GetWindowDrawList();
        const float top = pos.y + S(theme::kSpaceXs);
        const float end = pos.y + size.y - S(theme::kSpaceXs);
        Well(dl, pos, pos + size, hit.hovered || hit.active);
        for (int i = 0; i < kBarSegments; ++i) {
            const float  value = limits::kMinCps + static_cast<float>(i);
            const float  x     = start + pitch * static_cast<float>(i);
            const bool   lit   = value >= std::floor(lo) && value <= std::ceil(hi);
            const ImVec4 color = lit ? theme::kAccent : theme::kPanel;
            Fill(dl, ImVec2(x, top), ImVec2(x + pitch - g_pixel, end), value == live ? theme::kText : color);
        }
        BarThumb(dl, track.ToX(lo), pos.y - g_pixel * 2.0f, pos.y + size.y + g_pixel * 2.0f);
        BarThumb(dl, track.ToX(hi), pos.y - g_pixel * 2.0f, pos.y + size.y + g_pixel * 2.0f);
        return hit.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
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

    void ShowToast(std::string text) {
        g_toast   = std::move(text);
        g_toastAt = ImGui::GetTime();
    }

    float Rise(double openedAt) {
        const double progress = std::clamp((ImGui::GetTime() - openedAt) / kPopInSeconds, 0.0, 1.0);
        const double left     = 1.0 - std::floor(progress * kAnimSteps) / kAnimSteps;
        return std::round(S(theme::kSpaceS) * static_cast<float>(left));
    }

    void DrawToast() {
        if (g_toast.empty() || ImGui::GetTime() - g_toastAt > kToastSeconds) return;
        const ImGuiViewport* vp    = ImGui::GetMainViewport();
        ImDrawList*          dl    = ImGui::GetForegroundDrawList();
        const float          textW = std::min(TextWidth(g_toast, Type::Body), vp->Size.x - S(theme::kPanelX * 4.0f));
        const float          textH = WrapText(nullptr, {}, textW, g_toast.c_str(), Type::Body, theme::kDeep);
        const ImVec2         size(textW + S(theme::kSpaceL * 2.0f), textH + S(theme::kSpaceXl));
        const ImVec2         pos(std::round(vp->Pos.x + (vp->Size.x - size.x) * 0.5f),
                                 vp->Pos.y + vp->Size.y - g_pixel * 2.0f - size.y + Rise(g_toastAt));
        const ImVec2         end = pos + size;
        Rim(dl, pos, end, 1.0f, theme::kDeep);
        Fill(dl, pos, end, theme::kTextSecondary);
        Fill(dl, pos, end - ImVec2(g_pixel, g_pixel * 2.0f), theme::kText);
        WrapText(dl, pos + V(theme::kSpaceL, theme::kSpaceS), textW, g_toast.c_str(), Type::Body, theme::kDeep);
    }

    struct PopSpec {
        const char* id = nullptr;
        ImVec2      pos;
        ImVec2      pivot;
        float       width = 0.0f;
        float       pad   = 0.0f;
        bool        modal = false;
    };

    std::optional<ImVec2> BeginPop(const PopSpec& spec) {
        const float shadow = S(theme::kSpaceS);
        ImGui::SetNextWindowPos(spec.pos, ImGuiCond_Always, spec.pivot);
        ImGui::SetNextWindowSize(ImVec2(S(spec.width) + g_pixel + shadow, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4());
        constexpr ImGuiWindowFlags kFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        const bool open =
            spec.modal ? ImGui::BeginPopupModal(spec.id, nullptr, kFlags) : ImGui::BeginPopup(spec.id, kFlags);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
        if (!open) return std::nullopt;

        ImGuiStorage* store = ImGui::GetStateStorage();
        const ImGuiID key   = ImGui::GetID("##openedat");
        if (ImGui::IsWindowAppearing()) store->SetFloat(key, static_cast<float>(ImGui::GetTime()));
        const ImVec2 a  = ImGui::GetWindowPos() + ImVec2(g_pixel, g_pixel + Rise(store->GetFloat(key)));
        const ImVec2 b  = a + ImGui::GetWindowSize() - ImVec2(g_pixel + shadow, g_pixel + shadow);
        ImDrawList*  dl = ImGui::GetWindowDrawList();
        Fill(dl, a + ImVec2(shadow, shadow), b + ImVec2(shadow, shadow), theme::Alpha(theme::kDeep, kShadowAlpha));
        Panel(dl, a, b);
        return a + V(spec.pad, spec.pad);
    }

    void EndPop(float contentHeight, float pad) {
        ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
        ImGui::Dummy(ImVec2(1.0f, contentHeight + S(pad) * 2.0f + g_pixel + S(theme::kSpaceS)));
        ImGui::EndPopup();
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

    bool TextField(const char* id, ImVec2 pos, float width, std::span<char> buffer, const char* hint,
                   ImGuiInputTextFlags flags, bool& focus, ImGuiInputTextCallback callback = nullptr) {
        const Face   face = FaceOf(Type::Body);
        const ImVec2 size(width, S(theme::kControl));
        ImDrawList*  dl = ImGui::GetWindowDrawList();
        Fill(dl, pos, pos + size, theme::kPage);
        Fill(dl, pos, ImVec2(pos.x + size.x, pos.y + g_pixel), theme::kDeep);
        Fill(dl, pos, ImVec2(pos.x + g_pixel, pos.y + size.y), theme::kDeep);

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(theme::kSpaceM), (size.y - face.px) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4());
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4());
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4());
        ImGui::PushFont(face.font, theme::kTextSize * theme::kFontEm);
        ImGui::SetCursorScreenPos(pos);
        ImGui::SetNextItemWidth(width);
        if (focus) {
            ImGui::SetKeyboardFocusHere();
            focus = false;
        }
        const bool   result = hint ? ImGui::InputTextWithHint(id, hint, buffer.data(), buffer.size(), flags, callback)
                                   : ImGui::InputText(id, buffer.data(), buffer.size(), flags, callback);
        const ImVec2 half(g_pixel * 0.5f, g_pixel * 0.5f);
        dl->AddRect(pos - half, pos + size + half, Col(ImGui::IsItemActive() ? theme::kText : theme::kEdge),
                    theme::kRadius, g_pixel);
        ImGui::PopFont();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        return result;
    }

    struct Choice {
        bool confirmed = false;
        bool cancelled = false;
    };

    Choice DialogButtons(ImVec2 pos, float width, const char* cancel, const ButtonSpec& confirm) {
        const ButtonSpec no{.label = cancel};
        const float      confirmX = pos.x + width - ButtonWidth(confirm);
        const float      cancelX  = confirmX - S(theme::kSpaceM) - ButtonWidth(no);
        Choice           choice;
        choice.cancelled = Button("##cancel", ImVec2(cancelX, pos.y), no);
        choice.confirmed = Button("##confirm", ImVec2(confirmX, pos.y), confirm);
        return choice;
    }

    float EditFields(ImDrawList* dl, ImVec2 pos, float width) {
        const strings::Text& t      = T();
        const bool           range  = g_edit.field.hi != nullptr;
        const float          fieldW = range ? std::round((width - S(theme::kSpaceL)) * 0.5f) : width;
        const float          top    = pos.y + S(theme::kSmallLine + theme::kSpaceS);
        auto field = [&](const char* id, float x, const char* label, std::span<char> buffer, bool focus) {
            PutLine(dl, ImVec2(x, pos.y), label, Type::Small, theme::kTextSecondary);
            TextField(id, ImVec2(x, top), fieldW, buffer, nullptr,
                      ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll, focus);
        };
        field("##lo", pos.x, range ? t.minimum : t.value, g_edit.loText, g_edit.focus);
        if (range) field("##hi", pos.x + width - fieldW, t.maximum, g_edit.hiText, false);
        g_edit.focus = false;
        return top + S(theme::kControl) - pos.y;
    }

    void EditDialog(Settings& s) {
        if (g_edit.pending) {
            ImGui::OpenPopup("##edit");
            g_edit.pending = false;
        }
        constexpr float             kPad   = theme::kSpaceXl;
        const std::optional<ImVec2> origin = BeginPop({.id    = "##edit",
                                                       .pos   = ImGui::GetMainViewport()->GetCenter(),
                                                       .pivot = {0.5f, 0.5f},
                                                       .width = theme::kDialogWidth,
                                                       .pad   = kPad,
                                                       .modal = true});
        if (!origin) return;

        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const float          x     = origin->x;
        const float          width = S(theme::kDialogWidth - kPad * 2.0f);
        float                y     = origin->y;

        y += WrapText(dl, *origin, width, g_edit.title.c_str(), Type::Title, theme::kText) + S(theme::kSpaceM);
        y += EditFields(dl, ImVec2(x, y), width) + S(theme::kSpaceM);
        if (g_edit.error) {
            y += Notice(dl, ImVec2(x, y), width, t.editError, theme::kErrorText);
        } else {
            char hint[160];
            std::snprintf(hint, sizeof(hint), t.editHint, FormatValue(g_edit.field.vmin).c_str(),
                          FormatValue(g_edit.field.vmax).c_str());
            y += WrapText(dl, ImVec2(x, y), width, hint, Type::Small, theme::kTextSecondary);
        }
        y += S(theme::kSpaceL);

        const Choice choice = DialogButtons(ImVec2(x, y), width, t.cancel, {.label = t.apply, .look = Look::Primary});
        const bool   enter  = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
        if (((choice.confirmed || enter) && ApplyEdit(s)) || choice.cancelled || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        EndPop(y + S(theme::kControl) - origin->y, kPad);
    }

    struct ClickSeries {
        std::vector<float> cps;
        std::vector<bool>  spike;
        std::vector<bool>  hit;
        double             average     = 0.0;
        int                clicks      = 0;
        int                spikeClicks = 0;
        int                hits        = 0;
    };

    ClickSeries Series(std::span<const ClickMark> clicks, std::span<const double> hits, size_t maxPoints) {
        ClickSeries series;
        series.clicks = static_cast<int>(clicks.size());
        if (clicks.empty()) return series;

        for (size_t i = 0; i < clicks.size(); ++i) {
            const bool hit = std::ranges::find(hits, clicks[i].timeMs) != hits.end();
            if (hit) ++series.hits;
            if (clicks[i].spike) ++series.spikeClicks;
            if (i == 0) continue;
            const double gap = clicks[i].timeMs - clicks[i - 1].timeMs;
            series.cps.push_back(static_cast<float>(1000.0 / std::max(gap, 1.0)));
            series.spike.push_back(clicks[i].spike);
            series.hit.push_back(hit);
        }
        if (series.cps.size() > maxPoints) {
            const auto drop = static_cast<std::ptrdiff_t>(series.cps.size() - maxPoints);
            series.cps.erase(series.cps.begin(), series.cps.begin() + drop);
            series.spike.erase(series.spike.begin(), series.spike.begin() + drop);
            series.hit.erase(series.hit.begin(), series.hit.begin() + drop);
        }
        const double span = clicks.back().timeMs - clicks.front().timeMs;
        if (series.clicks >= 2 && span > 0.0) series.average = (series.clicks - 1) * 1000.0 / span;
        return series;
    }

    ClickSeries LastBurst(bool left, size_t maxPoints) {
        const std::vector<ClickMark> clicks = state::RecentClicks(left);
        if (clicks.empty()) return {};

        size_t first = clicks.size() - 1;
        while (first > 0 && clicks[first].timeMs - clicks[first - 1].timeMs < kBurstGapMs) --first;
        const std::span<const ClickMark> burst(clicks.data() + first, clicks.size() - first);
        const std::vector<double>        hits = left ? state::RecentHits() : std::vector<double>{};
        return Series(burst, hits, maxPoints);
    }

    void Guide(ImDrawList* dl, ImVec2 a, float right, float labelY, const std::string& label) {
        const float gutter = S(theme::kControl);
        for (float x = a.x + gutter; x < right; x += g_pixel * 6.0f)
            Fill(dl, ImVec2(x, a.y), ImVec2(std::min(x + g_pixel * 3.0f, right), a.y + g_pixel), theme::kEdge);
        const float line = FaceOf(Type::Small).line;
        PutRight(dl, ImVec2(a.x + gutter - S(theme::kSpaceS), labelY - line * 0.5f), label, Type::Small,
                 theme::kTextSecondary);
    }

    size_t GraphSamples(float width) {
        return static_cast<size_t>((width - S(theme::kControl + theme::kSpaceS)) / (g_pixel * 3.0f));
    }

    void DrawGraph(ImDrawList* dl, ImVec2 min, ImVec2 max, const ClickSeries& series, float low, float high) {
        float top = kGraphMinTop;
        for (const float cps : series.cps) top = std::max(top, cps);
        const float full = max.y - min.y - S(theme::kSpaceXl);
        auto        toY  = [&](float cps) { return max.y - std::round(cps / top * full / g_pixel) * g_pixel; };

        const float line  = FaceOf(Type::Small).line;
        const float highY = toY(high);
        const float lowY  = toY(low);
        Guide(dl, ImVec2(min.x, highY), max.x, highY, FormatValue(high));
        if (low != high) Guide(dl, ImVec2(min.x, lowY), max.x, std::max(lowY, highY + line), FormatValue(low));

        float        x     = min.x + S(theme::kControl + theme::kSpaceXs);
        const float  width = g_pixel * 2.0f;
        const ImVec2 above(g_pixel * 3.0f, g_pixel * 9.0f);
        for (size_t i = 0; i < series.cps.size(); ++i) {
            const float y = toY(series.cps[i]);
            Fill(dl, ImVec2(x, y), ImVec2(x + width, max.y), series.spike[i] ? theme::kText : theme::kTextMuted);
            if (series.hit[i]) DrawIcon(dl, pixels::kHeart, ImVec2(x, y) - above, theme::kHeart);
            x += g_pixel * 3.0f;
        }
    }

    struct LinkView {
        const char* label = nullptr;
        const char* body  = nullptr;
        Art         icon;
        ImVec4      color;
    };

    LinkView DescribeLink(gamelink::Status status) {
        const strings::Text& t = T();
        switch (status) {
        case gamelink::Status::Active:  return {t.linkLinked, t.linkLinkedBody, pixels::kCheck, theme::kAccent};
        case gamelink::Status::Waiting: return {t.linkWaiting, t.linkWaitingBody, pixels::kDots, theme::kTextSecondary};
        case gamelink::Status::Unsupported:
            return {t.linkUnsupported, t.linkUnsupportedBody, pixels::kWarning, theme::kWarning};
        case gamelink::Status::AccessDenied: return {t.linkDenied, t.linkDeniedBody, pixels::kCross, theme::kErrorText};
        case gamelink::Status::Java32Bit:    return {t.linkJava32, t.linkJava32Body, pixels::kWarning, theme::kWarning};
        case gamelink::Status::InjectFailed: return {t.linkFailed, t.linkFailedBody, pixels::kCross, theme::kErrorText};
        default:                             return {t.linkOff, t.linkOffBody, pixels::kCross, theme::kErrorText};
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

    struct KeySlot {
        BindTarget target = BindTarget::None;
        int        vk     = 0;
        bool       wide   = false;
    };

    struct KeyFace {
        std::string text;
        Type        type;
        float       width;
        bool        waiting;
        bool        empty;
    };

    KeyFace KeyFaceOf(const KeySlot& slot) {
        const bool  waiting = state::binding.load() == slot.target;
        std::string text    = slot.vk ? input::KeyName(slot.vk) : T().noKey;
        if (waiting) text = T().pressShort;
        const Type  type = text.size() == 1 ? Type::Title : Type::SmallStrong;
        const float side = S(theme::kSpaceS);
        if (slot.wide) {
            const float width = S(theme::kKeyCapWide);
            return {FitText(text, width - side, type), type, width, waiting, false};
        }
        if (!waiting && !slot.vk) return {{}, type, S(theme::kKeyCap), false, true};
        text = FitText(text, S(theme::kKeyCapMax) - side, type);
        return {text, type, std::max(S(theme::kKeyCap), TextWidth(text, type) + side), waiting, false};
    }

    void KeyCap(const char* id, ImVec2 pos, const KeySlot& slot) {
        const KeyFace face = KeyFaceOf(slot);
        const ImVec2  size(face.width, S(theme::kKeyCap));
        const Hit     hit = Press(id, pos, size);
        Tip((slot.vk ? input::KeyName(slot.vk) + ". " : std::string()) + T().keysIntro);
        if (hit.hovered) g_keyCapHovered = true;
        if (hit.clicked) {
            state::bindRejected = BindTarget::None;
            state::binding      = face.waiting ? BindTarget::None : slot.target;
        }

        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        const ImVec2 end = pos + size;
        const ImVec2 lip(g_pixel, g_pixel * 2.0f);
        const ImVec2 a   = hit.Pressed() ? pos + lip : pos;
        const ImVec2 b   = hit.Pressed() ? end : end - lip;
        const ImVec4 top = hit.hovered ? theme::kWhite : theme::kText;
        Rim(dl, pos, end, 1.0f, theme::kDeep);
        Fill(dl, pos, end, face.waiting ? theme::kWarningDark : theme::kTextSecondary);
        Fill(dl, a, b, face.waiting ? theme::kWarning : top);
        if (!face.empty) {
            PutCentered(dl, a, b, face.text, face.type, theme::kDeep);
            return;
        }
        const ImVec2 center = (a + b) * 0.5f;
        const float  half   = IconSize() * 0.5f;
        DrawIcon(dl, pixels::kPlus, ImVec2(std::round(center.x - half), std::round(center.y - half)), theme::kDeep);
    }

    char                g_nameBuffer[profiles::kMaxNameLength + 1] = {};
    profiles::NameError g_nameError                                = profiles::NameError::None;
    bool                g_focusName                                = false;
    char                g_codeBuffer[512]                          = {};
    bool                g_importOpen                               = false;
    char                g_importBuffer[512]                        = {};
    const char*         g_importError                              = nullptr;
    bool                g_focusImport                              = false;
    bool                g_revealRow                                = false;

    enum class RowMode { Normal, Share, Server, Rename, Delete };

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
        g_revealRow = true;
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

    bool MenuRow(const char* id, ImVec2 pos, float width, Art icon, const std::string& label) {
        const ImVec2 size(width, S(theme::kControl));
        const Hit    hit = Press(id, pos, size);
        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        if (hit.hovered) Fill(dl, pos, pos + size, theme::kRaisedHover);
        const ImVec2 iconPos = pos + V(theme::kSpaceS, (theme::kControl - theme::kSpaceL) * 0.5f);
        if (!icon.empty()) DrawIcon(dl, icon, iconPos, theme::kText);
        const float textX = iconPos.x + IconSize() + S(theme::kSpaceS);
        PutText(dl, ImVec2(textX, pos.y), size.y,
                FitText(label, pos.x + width - textX - S(theme::kSpaceXs), Type::Body), Type::Body, theme::kText);
        return hit.clicked;
    }

    void ProfileMenu(ImVec2 anchor) {
        constexpr float             kPad   = theme::kSpaceS;
        const std::optional<ImVec2> origin = BeginPop(
            {.id = "##profilemenu", .pos = anchor, .pivot = {1.0f, 0.0f}, .width = theme::kMenuWidth, .pad = kPad});
        if (!origin) return;

        const strings::Text&           t      = T();
        const std::vector<std::string> names  = profiles::Names();
        const int                      active = profiles::ActiveIndex();
        ImDrawList*                    dl     = ImGui::GetWindowDrawList();
        const float                    width  = S(theme::kMenuWidth - kPad * 2.0f);
        const float                    row    = S(names.size() > kRoomyMenu ? theme::kTightRow : theme::kControl);
        ImVec2                         at     = *origin;

        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            ImGui::PushID(i);
            if (MenuRow("##row", at, width, i == active ? Art(pixels::kCheck) : Art(), names[i])) {
                profiles::Activate(i);
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
            at.y += row;
        }
        if (!names.empty()) {
            at.y += S(theme::kSpaceXs);
            Fill(dl, at, at + ImVec2(width, g_pixel), theme::kCard);
            at.y += g_pixel + S(theme::kSpaceXs);
        }
        if (MenuRow("##new", at, width, pixels::kPlus, t.newFromCurrent)) {
            NewProfile();
            ImGui::CloseCurrentPopup();
        }
        at.y += S(theme::kControl);
        if (MenuRow("##manage", at, width, {}, t.manageProfiles)) {
            g_page = Page::Settings;
            ImGui::CloseCurrentPopup();
        }
        EndPop(at.y + S(theme::kControl) - origin->y, kPad);
    }

    void LinkPopover(ImVec2 anchor, const LinkView& link) {
        constexpr float             kPad   = theme::kSpaceL;
        const std::optional<ImVec2> origin = BeginPop(
            {.id = "##linkinfo", .pos = anchor, .pivot = {1.0f, 0.0f}, .width = theme::kLinkWidth, .pad = kPad});
        if (!origin) return;
        ImDrawList* dl    = ImGui::GetWindowDrawList();
        const float width = S(theme::kLinkWidth - kPad * 2.0f);
        DrawIcon(dl, link.icon, *origin + ImVec2(0.0f, g_pixel), link.color);
        PutLine(dl, *origin + ImVec2(IconSize() + S(theme::kSpaceS), 0.0f), link.label, Type::Strong, theme::kText);
        const float top = S(theme::kTextLine + theme::kSpaceS);
        const float body =
            WrapText(dl, *origin + ImVec2(0.0f, top), width, link.body, Type::Small, theme::kTextSecondary);
        EndPop(top + body, kPad);
    }

    void SavedBadge(ImDrawList* dl, float logoRight, float right, float top, float height) {
        if (ImGui::GetTime() - g_savedAt > kSavedSeconds) return;
        const float gap  = IconSize() + S(theme::kSpaceS);
        const float text = right - TextWidth(T().saved, Type::Body);
        const bool  fits = text - gap > logoRight;
        if (fits) PutText(dl, ImVec2(text, top), height, T().saved, Type::Body, theme::kAccentText);
        DrawIcon(dl, pixels::kCheck,
                 ImVec2(fits ? text - gap : right - IconSize(), std::round(top + (height - IconSize()) * 0.5f)),
                 theme::kAccentText);
    }

    void SaveNow(const SavedState& current) {
        if (!config::Save()) {
            g_failedSave = current;
            ShowToast(T().saveFailed);
            return;
        }
        g_saved      = current;
        g_failedSave = std::nullopt;
        g_savedAt    = ImGui::GetTime();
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

    void UpdateButton(float& right, float top) {
        const updater::Status status = updater::GetStatus();
        if (!UpdateFound(status.phase)) return;
        char label[96];
        if (status.phase == updater::Phase::Ready)
            std::snprintf(label, sizeof(label), "%s", T().updateRestart);
        else
            std::snprintf(label, sizeof(label), T().updateBadge, status.version.c_str());
        const ButtonSpec spec{.label = label, .look = Look::Primary};
        right -= ButtonWidth(spec);
        if (Button("##update", ImVec2(right, top), spec)) OpenUpdate(status.phase);
        right -= S(theme::kSpaceM);
    }

    bool WindowButton(const char* id, ImVec2 pos, Art icon, const ImVec4& hover, const ImVec4& ink) {
        const ImVec2 size = V(theme::kControl, theme::kControl);
        const Hit    hit  = Press(id, pos, size);
        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        if (hit.hovered) Fill(dl, pos, pos + size, hover);
        const float inset = std::round((size.x - IconSize()) * 0.5f);
        DrawIcon(dl, icon, pos + ImVec2(inset, inset), hit.hovered ? ink : theme::kText);
        return hit.clicked;
    }

    void ProfileButton(float& right, float top) {
        const strings::Text&           t      = T();
        const std::vector<std::string> names  = profiles::Names();
        const int                      active = profiles::ActiveIndex();
        const std::string              full   = active == profiles::kNone ? t.noProfile : names[active];
        const std::string              name   = FitText(full, S(theme::kNameWidth), Type::Strong);
        const float                    labelW = TextWidth(t.profile, Type::Body) + S(theme::kSpaceXs);
        const float                    nameW  = TextWidth(name, Type::Strong);
        const float                    width  = labelW + nameW + IconSize() + S(theme::kSpaceM * 2.0f + theme::kSpaceS);
        right -= width;

        const ImVec2 a(right, top);
        const ImVec2 b    = a + ImVec2(width, S(theme::kControl));
        const Hit    hit  = Press("##profile", a, b - a);
        ImDrawList*  dl   = ImGui::GetWindowDrawList();
        const float  drop = Raised(dl, a, b, SkinOf(Look::Normal), hit.hovered, hit.Pressed());
        const ImVec2 text = a + ImVec2(S(theme::kSpaceM), drop);
        PutText(dl, text, b.y - a.y, t.profile, Type::Body, theme::kTextSecondary);
        PutText(dl, text + ImVec2(labelW, 0.0f), b.y - a.y, name, Type::Strong, theme::kText);
        DrawIcon(dl, pixels::kChevronDown,
                 ImVec2(b.x - S(theme::kSpaceM) - IconSize(), std::round((a.y + b.y - IconSize()) * 0.5f) + drop),
                 theme::kText);
        if (hit.clicked) ImGui::OpenPopup("##profilemenu");
        ProfileMenu(ImVec2(b.x + g_pixel + S(theme::kSpaceS), b.y + S(theme::kSpaceS)));
        right -= S(theme::kSpaceM);
    }

    float DrawWordmark(ImDrawList* dl, ImVec2 origin) {
        const bool   clicking = state::leftMeasuredCps.load() > 0.0f || state::rightMeasuredCps.load() > 0.0f;
        const bool   flash    = clicking && std::fmod(ImGui::GetTime(), kHeartPeriod) < kHeartFlash;
        const float  height   = g_pixel * static_cast<float>(std::size(pixels::kWordmark));
        const ImVec2 pos = origin + ImVec2(S(theme::kPanelX), std::round((S(theme::kHeaderHeight) - height) * 0.5f));
        DrawArt(dl, pos, pixels::kWordmark, g_pixel, [&](char letter) {
            const ImVec4 color = pixels::Ink(letter);
            return flash && (letter == 'r' || letter == 'q') ? Mix(color, theme::kWhite, 0.5f) : color;
        });
        return pos.x + g_pixel * static_cast<float>(pixels::kWordmark[0].size());
    }

    void Header() {
        ImDrawList*  dl       = ImGui::GetWindowDrawList();
        const ImVec2 origin   = ImGui::GetWindowPos();
        const float  side     = S(theme::kControl);
        const float  top      = origin.y + std::round((S(theme::kHeaderHeight) - side) * 0.5f);
        g_inHeader            = true;
        const float logoRight = DrawWordmark(dl, origin);

        float right = origin.x + ImGui::GetWindowWidth() - S(theme::kSpaceL) - side;
        if (WindowButton("##close", ImVec2(right, top), pixels::kCross, theme::kHeart, theme::kDeep) && g_host.close)
            g_host.close();
        right -= side;
        if (WindowButton("##minimize", ImVec2(right, top), pixels::kMinus, theme::kRaised, theme::kText) &&
            g_host.minimize)
            g_host.minimize();
        right -= S(theme::kSpaceM);
        ProfileButton(right, top);
        UpdateButton(right, top);
        SavedBadge(dl, logoRight, right, top, side);

        g_inHeader     = false;
        g_headerBottom = S(theme::kHeaderHeight);
    }

    void LinkButton(ImVec2 origin) {
        const LinkView link  = DescribeLink(gamelink::GetStatus());
        const float    width = IconSize() + TextWidth(link.label, Type::Body) + S(theme::kSpaceS * 3.0f);
        const ImVec2   b     = origin + V(theme::kPanelX + theme::kPanelWidth, theme::kPanelTop - theme::kSpaceS);
        const ImVec2   a     = b - ImVec2(width, S(theme::kSmallControl));
        const Hit      hit   = Press("##link", a, b - a);
        ImDrawList*    dl    = ImGui::GetWindowDrawList();
        if (hit.hovered) Fill(dl, a, b, theme::kRaised);
        DrawIcon(dl, link.icon, ImVec2(a.x + S(theme::kSpaceS), std::round((a.y + b.y - IconSize()) * 0.5f)),
                 link.color);
        PutText(dl, a + ImVec2(IconSize() + S(theme::kSpaceS * 2.0f), 0.0f), b.y - a.y, link.label, Type::Body,
                theme::kText);
        if (hit.clicked) ImGui::OpenPopup("##linkinfo");
        LinkPopover(ImVec2(b.x + g_pixel + S(theme::kSpaceS), b.y + S(theme::kSpaceS)), link);
    }

    void DrawTab(ImDrawList* dl, ImVec2 a, ImVec2 b, const char* label, bool selected, bool hovered) {
        const ImVec4 idle = hovered ? theme::kPanel : theme::kTab;
        const ImVec4 edge = selected ? theme::kEdge : theme::kRaised;
        Rim(dl, a, ImVec2(b.x, b.y - g_pixel), 1.0f, theme::kDeep);
        Fill(dl, a, ImVec2(b.x, b.y + g_pixel), selected ? theme::kPanel : idle);
        Fill(dl, a, ImVec2(b.x, a.y + g_pixel), edge);
        Fill(dl, a, ImVec2(a.x + g_pixel, b.y + g_pixel), edge);
        PutCentered(dl, a, b - ImVec2(0.0f, g_pixel), label, Type::Title,
                    selected || hovered ? theme::kText : theme::kTextSecondary);
    }

    void Nav() {
        const strings::Text& t = T();
        struct Tab {
            const char* label;
            Page        page;
        };
        const Tab tabs[] = {{t.tabClicker, Page::Clicker}, {t.tabArena, Page::Arena}, {t.tabSettings, Page::Settings}};
        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetWindowPos();
        const ImVec2 panel  = origin + V(theme::kPanelX, theme::kPanelTop);
        const Page   page   = g_page;
        float        x      = panel.x + g_pixel;

        dl->ChannelsSplit(3);
        dl->ChannelsSetCurrent(1);
        Panel(dl, panel, panel + V(theme::kPanelWidth, theme::kPanelHeight));
        for (const Tab& tab : tabs) {
            const bool   selected = page == tab.page;
            const float  width    = TextWidth(tab.label, Type::Title) + S(theme::kSpaceL * 2.0f);
            const ImVec2 a(x, panel.y - S(selected ? theme::kTabSelected : theme::kTabHeight));
            const ImVec2 b(x + width, panel.y);
            ImGui::PushID(static_cast<int>(tab.page));
            const Hit hit = Press("##tab", a, b - a);
            ImGui::PopID();
            if (hit.clicked) g_page = tab.page;
            dl->ChannelsSetCurrent(selected ? 2 : 0);
            DrawTab(dl, a, b, tab.label, selected, hit.hovered);
            x += width + g_pixel * 3.0f;
        }
        dl->ChannelsMerge();
        LinkButton(origin);
    }

    struct Status {
        std::string text;
        ImVec4      color;
        bool        warning = false;
    };

    Status StatusOf(bool left, bool enabled, bool blocked, bool clicking) {
        const strings::Text& t = T();
        if (!enabled) return {t.off, theme::kTextSecondary};
        if (blocked) return {t.filterBlocks, theme::kWarning, true};
        if (clicking) return {t.clicking, theme::kAccentText};
        return {left ? t.holdLeft : t.holdRight, theme::kTextSecondary};
    }

    float LiveCps(bool left) {
        const float measured = left ? state::leftMeasuredCps.load() : state::rightMeasuredCps.load();
        float&      shown    = left ? g_leftCpsShown : g_rightCpsShown;
        shown += (measured - shown) * std::min(1.0f, ImGui::GetIO().DeltaTime * kCpsAnimSpeed);
        if (std::fabs(measured - shown) < 0.05f || measured <= 0.0f) shown = measured;
        return shown;
    }

    struct ColumnView {
        const char* title        = nullptr;
        const char* editTitle    = nullptr;
        bool Settings::* enabled = nullptr;
        ValueField       range;
        uint8_t Settings::*              mask = nullptr;
        std::span<const items::Category> categories;
        KeySlot                          key;
    };

    ColumnView ViewOf(bool left) {
        const strings::Text& t = T();
        if (left)
            return {t.leftClick,
                    t.editLeft,
                    &Settings::leftEnabled,
                    {&Settings::leftMinCps, &Settings::leftMaxCps, limits::kMinCps, limits::kMaxCps},
                    &Settings::leftItemMask,
                    items::kLeftCategories,
                    {BindTarget::Left, state::leftKey, false}};
        return {t.rightClick,
                t.editRight,
                &Settings::rightEnabled,
                {&Settings::rightMinCps, &Settings::rightMaxCps, limits::kMinCps, limits::kMaxCps},
                &Settings::rightItemMask,
                items::kRightCategories,
                {BindTarget::Right, state::rightKey, false}};
    }

    void ColumnHead(Settings& s, const ColumnView& view, ImVec2 pos, float width) {
        ImDrawList*  dl     = ImGui::GetWindowDrawList();
        const ImVec2 toggle = ToggleSize();
        PutText(dl, pos, toggle.y, view.title, Type::Title, theme::kText);
        const float keyY = std::round(pos.y + (toggle.y - S(theme::kKeyCap)) * 0.5f);
        KeyCap("##key", ImVec2(pos.x + TextWidth(view.title, Type::Title) + S(theme::kSpaceS), keyY), view.key);
        Toggle("##on", ImVec2(pos.x + width - toggle.x, pos.y), &(s.*view.enabled));
    }

    void RangeLine(Settings& s, const ColumnView& view, ImVec2 pos, float width, float live) {
        ImDrawList*       dl    = ImGui::GetWindowDrawList();
        const std::string range = FormatRange(s.*view.range.lo, &(s.*view.range.hi));
        const Type        type  = TextWidth(range, Type::Huge) > S(theme::kRangeWidth) ? Type::Large : Type::Huge;
        const float       textW = TextWidth(range, type);
        const ImVec2      size(textW, S(theme::kHugeLine));
        const Hit         hit = Press("##value", pos, size);
        Tip(T().clickToType);
        if (hit.hovered) Fill(dl, pos, pos + size, theme::kRaised);
        PutText(dl, pos, size.y, range, type, theme::kText);
        if (hit.clicked) OpenEdit(view.editTitle, s, view.range);

        const float base = pos.y + size.y - S(theme::kSpaceXs);
        PutLine(dl, ImVec2(pos.x + textW + S(theme::kSpaceS), base - S(theme::kTextLine)), "CPS", Type::Body,
                theme::kTextSecondary);
        if (live <= 0.0f) return;
        char number[16];
        std::snprintf(number, sizeof(number), "%.1f", static_cast<double>(live));
        const float numberX = pos.x + width - TextWidth(number, Type::Title);
        const float tap     = std::fmod(ImGui::GetTime(), kTapPeriod) < kTapPeriod * 0.5 ? 0.0f : g_pixel;
        PutLine(dl, ImVec2(numberX, base - S(theme::kTitleLine) + g_pixel), number, Type::Title, theme::kText);
        DrawIcon(dl, pixels::kCursor,
                 ImVec2(numberX - S(theme::kSpaceS) - IconSize() - tap, base - IconSize() - g_pixel * 2.0f - tap),
                 theme::kText);
    }

    void ChipRow(ImVec2 pos, float width, std::span<const items::Category> categories, uint8_t& mask) {
        std::vector<ButtonSpec> chips;
        const float             gap   = S(theme::kChipGap);
        float                   spare = width - gap * static_cast<float>(categories.size() - 1);
        for (size_t i = 0; i < categories.size(); ++i) {
            const bool on = (mask & (1u << i)) != 0;
            chips.push_back({.label    = strings::ItemLabel(categories[i]),
                             .look     = on ? Look::Primary : Look::Normal,
                             .icon     = on ? Art(pixels::kCheck) : Art(),
                             .selected = on});
            spare -= ButtonWidth(chips.back());
        }
        const float share = std::floor(spare / static_cast<float>(chips.size()));
        float       x     = pos.x;
        for (size_t i = 0; i < chips.size(); ++i) {
            const bool last = i + 1 == chips.size();
            chips[i].width  = last ? pos.x + width - x : ButtonWidth(chips[i]) + share;
            ImGui::PushID(static_cast<int>(i));
            if (Button("##item", ImVec2(x, pos.y), chips[i])) mask = static_cast<uint8_t>(mask ^ (1u << i));
            ImGui::PopID();
            x += chips[i].width + gap;
        }
    }

    void Append(std::string& list, const char* name) {
        if (!list.empty()) list += ", ";
        list += name;
    }

    std::string ItemNames(std::span<const items::Category> categories, uint8_t mask) {
        std::string names;
        for (size_t i = 0; i < categories.size(); ++i)
            if (mask & (1u << i)) Append(names, strings::ItemLabel(categories[i]));
        return names;
    }

    std::string ItemsLine(std::span<const items::Category> categories, uint8_t mask) {
        const std::string names = ItemNames(categories, mask);
        char              line[128];
        std::snprintf(line, sizeof(line), T().items, names.empty() ? T().allItems : names.c_str());
        return line;
    }

    std::string ExtrasLine(const Settings& s, float width) {
        const strings::Text& t     = T();
        std::string          names = ItemNames(items::kLeftCategories, s.leftItemMask);
        if (s.allowBreakingBlocks) Append(names, t.breakBlocks);
        if (s.inventory) Append(names, t.inventory);
        if (s.jitter) Append(names, t.jitter);
        if (s.cpsLimit < limits::kMaxCps) Append(names, t.cpsLimit);
        if (names.empty()) return t.extrasNone;
        char line[160];
        std::snprintf(line, sizeof(line), t.extrasOn, names.c_str());
        if (TextWidth(line, Type::Small) <= width) return line;
        std::snprintf(line, sizeof(line), t.extrasMany, static_cast<int>(std::ranges::count(names, ',')) + 1);
        return line;
    }

    void ColumnFront(Settings& s, bool left, ImVec2 pos, float width, bool linked) {
        const ColumnView view = ViewOf(left);
        ImDrawList*      dl   = ImGui::GetWindowDrawList();
        uint8_t&         mask = s.*view.mask;
        const float      live = LiveCps(left);
        ImVec2           at   = pos;

        ColumnHead(s, view, at, width);
        at.y += ToggleSize().y + S(theme::kSpaceXl);
        const bool   enabled   = s.*view.enabled;
        const Status status    = StatusOf(left, enabled, !linked && mask != 0, live > 0.0f);
        const ImVec2 statusPos = at + V(0.0f, theme::kHugeLine + theme::kSpaceXs);
        const ImVec2 top       = at;
        RangeLine(s, view, at, width, live);
        at.y = statusPos.y + S(theme::kTextLine + theme::kSpaceXl);
        if (CpsBar("##bar", at, width, s.*view.range.lo, s.*view.range.hi, live > 0.0f ? std::round(live) : 0.0f))
            OpenEdit(view.editTitle, s, view.range);
        at.y += S(theme::kBarHeight + theme::kSpaceXl);
        PutLine(dl, at, left ? ExtrasLine(s, width) : ItemsLine(view.categories, mask), Type::Small,
                theme::kTextSecondary);
        at.y += S(theme::kSmallLine + theme::kSpaceS);
        if (!left)
            ChipRow(at, width, view.categories, mask);
        else if (Button("##more", at, {.label = T().more, .endIcon = pixels::kChevronDown, .width = width}))
            g_moreOpen = true;

        if (!enabled) Veil(dl, top, ImVec2(pos.x + width, at.y + S(theme::kControl)), theme::kCard);
        if (status.warning)
            Notice(dl, statusPos, width, status.text.c_str(), status.color);
        else
            PutLine(dl, statusPos, status.text, Type::Small, status.color);
    }

    struct SwitchSpec {
        const char*                id      = nullptr;
        const char*                label   = nullptr;
        const char*                hint    = nullptr;
        bool*                      value   = nullptr;
        bool                       blocked = false;
        std::optional<std::string> amount  = std::nullopt;
        const char*                tip     = T().clickToType;
    };

    bool SwitchRow(ImVec2 pos, float width, const SwitchSpec& spec) {
        ImDrawList*  dl     = ImGui::GetWindowDrawList();
        const ImVec2 toggle = ToggleSize();
        const float  height = S(theme::kSwitchRow);
        const float  top    = pos.y + std::round((height - S(theme::kTextLine + theme::kSmallLine)) * 0.5f);
        PutLine(dl, ImVec2(pos.x, top), spec.label, Type::Strong, theme::kText);
        PutLine(dl, ImVec2(pos.x, top + S(theme::kTextLine)), spec.blocked ? T().needsLink : spec.hint, Type::Small,
                spec.blocked ? theme::kWarning : theme::kTextSecondary);

        ImGui::PushID(spec.id);
        float right = pos.x + width;
        if (spec.value) {
            right -= toggle.x;
            Toggle("##toggle", ImVec2(right, pos.y + std::round((height - toggle.y) * 0.5f)), spec.value);
            right -= S(theme::kSpaceM);
        }
        bool edit = false;
        if (spec.amount) {
            const ButtonSpec amount{.label = *spec.amount};
            edit = Button("##amount",
                          ImVec2(right - ButtonWidth(amount), pos.y + std::round((height - S(theme::kControl)) * 0.5f)),
                          amount);
            Tip(spec.tip);
        }
        ImGui::PopID();
        return edit;
    }

    void ColumnBack(Settings& s, ImVec2 pos, float width, bool linked) {
        const strings::Text& t  = T();
        ImDrawList*          dl = ImGui::GetWindowDrawList();
        ImVec2               at = pos;
        if (IconButton("##back", at, pixels::kChevronLeft, t.fewer)) g_moreOpen = false;
        PutText(dl, at + V(theme::kControl + theme::kSpaceM, 0.0f), S(theme::kControl), t.leftSettings, Type::Title,
                theme::kText);
        at.y += S(theme::kControl + theme::kSpaceXs);

        if (!linked && s.leftItemMask != 0)
            Notice(dl, at, width, t.filterBlocks, theme::kWarning);
        else
            PutLine(dl, at, ItemsLine(items::kLeftCategories, s.leftItemMask), Type::Small, theme::kTextSecondary);
        at.y += S(theme::kSmallLine + theme::kSpaceXs);
        ChipRow(at, width, items::kLeftCategories, s.leftItemMask);
        at.y += S(theme::kControl + theme::kSpaceM);

        SwitchRow(at, width, {"##breakblocks", t.breakBlocks, t.breakBlocksHint, &s.allowBreakingBlocks, !linked});
        at.y += S(theme::kSwitchRow);
        SwitchRow(at, width, {"##inventory", t.inventory, t.inventoryHint, &s.inventory, !linked});
        at.y += S(theme::kSwitchRow);
        if (SwitchRow(at, width, {"##jitter", t.jitter, t.jitterHint, &s.jitter, false, FormatValue(s.jitterStrength)}))
            OpenEdit(t.editJitter, s, {&Settings::jitterStrength, nullptr, limits::kMinJitter, limits::kMaxJitter});
        at.y += S(theme::kSwitchRow);
        if (SwitchRow(at, width,
                      {"##limit", t.cpsLimit, t.cpsLimitHint, nullptr, false, FormatValue(s.cpsLimit) + " CPS",
                       t.cpsLimitTip}))
            OpenEdit(t.cpsLimit, s, {&Settings::cpsLimit, nullptr, limits::kMinLimit, limits::kMaxCps});
    }

    std::string SpikesHint(const Settings& s) {
        const SpikeConfig spikes = ColumnParams(s, true).spikes;
        const auto        high   = static_cast<float>(spikes.maxCps);
        char              text[160];
        std::snprintf(text, sizeof(text), T().spikesHint,
                      FormatRange(static_cast<float>(spikes.minCps), &high).c_str());
        return text;
    }

    struct SlotSpec {
        Art         art;
        const char* name = nullptr;
        std::string hint;
        bool Settings::*           value  = nullptr;
        std::optional<std::string> amount = std::nullopt;
    };

    std::vector<SlotSpec> CombatSlots(const Settings& s) {
        const strings::Text& t = T();
        return {{pixels::kHitReset, t.hitReset, t.hitResetHint, &Settings::hitReset},
                {pixels::kWTap, t.wTap, t.wTapHint, &Settings::sprintReset},
                {pixels::kJumpReset, t.jumpReset, t.jumpResetHint, &Settings::jumpReset},
                {pixels::kSpikes, t.spikes, SpikesHint(s), &Settings::leftSpikes,
                 "+" + FormatRange(s.spikeMinBoost, &s.spikeMaxBoost)}};
    }

    ImVec4 Faded(char letter) {
        const ImVec4 color = pixels::Ink(letter);
        const float  gray  = color.x * 0.213f + color.y * 0.715f + color.z * 0.072f;
        return {gray, gray, gray, kOffIconAlpha};
    }

    bool SlotButton(Settings& s, const SlotSpec& slot, ImVec2 pos, bool linked, bool current) {
        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        const ImVec2 box = V(theme::kSlotWidth, theme::kSlotHeight);
        const ImVec2 end = pos + box;
        const Hit    hit = Press("##slot", pos, ImVec2(box.x, S(theme::kHotbarHeight)));
        if (hit.clicked) s.*slot.value = !(s.*slot.value);

        const bool   on     = s.*slot.value;
        const float  border = g_pixel * 2.0f;
        const ImVec4 lit    = linked ? theme::kAccent : theme::kEdge;
        if (current) {
            Rim(dl, pos, end, 2.0f, theme::kText);
            Rim(dl, pos, end, 1.0f, theme::kDeep);
        }
        Fill(dl, pos, end, on ? lit : theme::kRaised);
        Fill(dl, pos + ImVec2(border, border), end - ImVec2(border, border), theme::kDeep);

        const float  cell = g_pixel * 2.0f;
        const float  art  = cell * static_cast<float>(slot.art.size());
        const ImVec2 at(std::round(pos.x + (box.x - art) * 0.5f),
                        std::round(pos.y + (box.y - S(theme::kSpaceL) - art) * 0.5f) + (hit.Pressed() ? cell : 0.0f));
        DrawArt(dl, at, slot.art, cell, on ? pixels::Ink : Faded);
        const std::string mark = slot.amount.value_or("ON");
        PutRight(dl, end - ImVec2(border + g_pixel * 3.0f, border + S(theme::kTitleLine)), on ? mark : "OFF",
                 Type::Title, on && linked ? theme::kAccentText : theme::kTextSecondary);
        PutCentered(dl, ImVec2(pos.x, end.y + S(theme::kSpaceS)), ImVec2(end.x, pos.y + S(theme::kHotbarHeight)),
                    slot.name, Type::Body, theme::kText);
        return hit.hovered;
    }

    void CombatTip(Settings& s, ImVec2 pos, float width, const SlotSpec* slot, bool linked) {
        const strings::Text& t   = T();
        ImDrawList*          dl  = ImGui::GetWindowDrawList();
        const ImVec2         end = pos + ImVec2(width, S(theme::kHotbarHeight));
        Fill(dl, pos, end, theme::kEdge);
        Fill(dl, pos + ImVec2(g_pixel, g_pixel), end - ImVec2(g_pixel, g_pixel), theme::kDeep);

        ImVec2      at    = pos + V(theme::kSpaceL, theme::kSpaceM);
        const float inner = width - S(theme::kSpaceL) * 2.0f;
        if (!slot && !linked) {
            Notice(dl, at, inner, t.combatNoLink, theme::kWarning);
            return;
        }
        PutLine(dl, at, slot ? slot->name : t.combat, Type::Title, theme::kText);
        if (slot && slot->amount) {
            const ButtonSpec amount{.label = *slot->amount};
            if (Button("##boost", ImVec2(at.x + inner - ButtonWidth(amount), at.y), amount))
                OpenEdit(t.editSpikes, s,
                         {&Settings::spikeMinBoost, &Settings::spikeMaxBoost, limits::kMinBoost, limits::kMaxBoost});
            Tip(t.clickToType);
        }
        at.y += S(theme::kTitleLine + theme::kSpaceXs);
        WrapText(dl, at, inner, slot ? slot->hint.c_str() : t.combatHint, Type::Small, theme::kTextSecondary);
    }

    void CombatBar(Settings& s, ImVec2 pos, float width, bool linked) {
        const std::vector<SlotSpec> slots = CombatSlots(s);
        ImDrawList*                 dl    = ImGui::GetWindowDrawList();
        const float                 step  = S(theme::kSlotWidth) - g_pixel * 2.0f;
        const std::optional<int>    shown = g_slotShown;
        dl->ChannelsSplit(3);
        for (int i = 0; i < static_cast<int>(slots.size()); ++i) {
            const bool current = shown == i;
            ImGui::PushID(i);
            dl->ChannelsSetCurrent(current ? 2 : static_cast<int>(s.*slots[i].value));
            if (SlotButton(s, slots[i], pos + ImVec2(step * static_cast<float>(i), 0.0f), linked, current))
                g_slotShown = i;
            ImGui::PopID();
        }
        dl->ChannelsMerge();
        const float used = step * static_cast<float>(slots.size()) + g_pixel * 2.0f + S(theme::kSpaceXl);
        CombatTip(s, pos + ImVec2(used, 0.0f), width - used, shown ? &slots[*shown] : nullptr, linked);
        if (!s.leftEnabled) Veil(dl, pos, pos + ImVec2(width, S(theme::kHotbarHeight)), theme::kPanel);
    }

    void ClickerPage(Settings& s, ImVec2 origin, float width, bool linked) {
        ImDrawList*  dl = ImGui::GetWindowDrawList();
        const ImVec2 size(std::floor((width - S(theme::kSpaceL)) * 0.5f), S(theme::kColumnHeight));
        const float  inner = size.x - S(theme::kSpaceL) * 2.0f;
        for (const bool left : {true, false}) {
            const ImVec2 at(left ? origin.x : origin.x + width - size.x, origin.y);
            ImGui::PushID(left ? "left" : "right");
            const ImVec2 content = Card(dl, at, size);
            if (left && g_moreOpen)
                ColumnBack(s, content, inner, linked);
            else
                ColumnFront(s, left, content, inner, linked);
            ImGui::PopID();
        }
        CombatBar(s, ImVec2(origin.x, origin.y + size.y + S(theme::kPanelPad)), width, linked);
    }

    enum class Mark { None, Bar, Heart };

    struct TileSpec {
        std::string value;
        const char* label;
        Mark        mark = Mark::None;
    };

    void Tiles(ImDrawList* dl, ImVec2 pos, float width, std::span<const TileSpec> tiles) {
        const float step = std::floor(width / static_cast<float>(tiles.size()));
        for (size_t i = 0; i < tiles.size(); ++i) {
            const TileSpec& tile = tiles[i];
            ImVec2          at   = pos + ImVec2(step * static_cast<float>(i), 0.0f);
            PutLine(dl, at, tile.value, Type::Large, theme::kText);
            at.y += S(theme::kLargeLine + theme::kSpaceS);
            if (tile.mark == Mark::Bar) {
                Fill(dl, at + ImVec2(0.0f, g_pixel), at + ImVec2(g_pixel * 2.0f, S(theme::kSpaceL)), theme::kText);
                at.x += g_pixel * 2.0f + S(theme::kSpaceXs);
            } else if (tile.mark == Mark::Heart) {
                DrawIcon(dl, pixels::kHeart, at + V(0.0f, theme::kIconNudge), theme::kHeart);
                at.x += IconSize() + S(theme::kSpaceXs);
            }
            PutLine(dl, at, tile.label, Type::Small, theme::kTextSecondary);
        }
    }

    TestTarget HeldTarget(const Hit& pad) {
        if (!pad.active) return TestTarget::None;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) return TestTarget::Left;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right)) return TestTarget::Right;
        return TestTarget::None;
    }

    void EmptyPad(ImDrawList* dl, ImVec2 a, ImVec2 b) {
        const strings::Text& t     = T();
        const float          cell  = g_pixel * 2.0f;
        const float          art   = cell * static_cast<float>(std::size(pixels::kSymbol));
        const float          lines = S(theme::kSpaceM + theme::kTextLine + theme::kSmallLine);
        const float          top   = std::round((a.y + b.y - art - lines) * 0.5f);
        DrawArt(dl, ImVec2(std::round((a.x + b.x - art) * 0.5f), top), pixels::kSymbol, cell, pixels::Ink);
        const float  textY = top + art + S(theme::kSpaceM);
        const ImVec2 next(0.0f, S(theme::kTextLine));
        PutCentered(dl, ImVec2(a.x, textY), ImVec2(b.x, textY) + next, t.holdHere, Type::Strong, theme::kText);
        PutCentered(dl, ImVec2(a.x, textY) + next, ImVec2(b.x, textY) + next * 2.0f, t.holdHint, Type::Small,
                    theme::kTextSecondary);
    }

    ClickSeries TestPad(const Settings& s, ImVec2 a, ImVec2 b) {
        const Hit pad = Press("##pad", a, b - a, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const TestTarget target = HeldTarget(pad);
        state::testing          = target;
        if (target != TestTarget::None) g_testShown = target;

        ImDrawList* dl = ImGui::GetWindowDrawList();
        Well(dl, a, b, pad.hovered || target != TestTarget::None);
        const bool         left   = g_testShown == TestTarget::Left;
        const RhythmParams range  = ColumnParams(s, left);
        const ImVec2       inset  = V(theme::kSpaceM, theme::kSpaceS);
        const ClickSeries  series = LastBurst(left, GraphSamples(b.x - a.x - inset.x * 2.0f));
        if (series.cps.size() < 2 && target == TestTarget::None)
            EmptyPad(dl, a, b);
        else
            DrawGraph(dl, a + inset, b - inset, series, static_cast<float>(range.minCps),
                      static_cast<float>(range.maxCps));
        return series;
    }

    void TestCard(const Settings& s, ImVec2 pos, ImVec2 size) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        const ImVec2         at    = Card(dl, pos, size);
        const float          inner = size.x - S(theme::kSpaceL) * 2.0f;
        PutLine(dl, at, t.clickTest, Type::Title, theme::kText);
        const float introY = at.y + S(theme::kTitleLine + theme::kSpaceXs);
        PutLine(dl, ImVec2(at.x, introY), t.clickTestIntro, Type::Small, theme::kTextSecondary);
        const ImVec2 a(at.x + g_pixel, introY + S(theme::kSmallLine + theme::kSpaceM));
        const ImVec2 b(at.x + inner - g_pixel, a.y + S(theme::kPadHeight));

        const ClickSeries series = TestPad(s, a, b);
        const bool        none   = series.clicks == 0;
        char              average[16];
        std::snprintf(average, sizeof(average), "%.1f", series.average);
        auto           count   = [&](int value) { return none ? std::string("–") : std::to_string(value); };
        const TileSpec tiles[] = {{none ? "–" : average, t.avgCps},
                                  {count(series.clicks), t.clicks},
                                  {count(series.spikeClicks), t.inBursts, Mark::Bar},
                                  {count(series.hits), t.hits, Mark::Heart}};
        const float    tilesH  = S(theme::kLargeLine + theme::kSpaceS + theme::kSmallLine);
        Tiles(dl, ImVec2(at.x, pos.y + size.y - S(theme::kSpaceL) - tilesH), inner, tiles);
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

    struct StatRow {
        const char* label;
        std::string value;
    };

    std::vector<StatRow> StatRows(const FightStats& f, bool linked) {
        const strings::Text& t    = T();
        const std::string    none = "–";
        char                 gap[16];
        std::snprintf(gap, sizeof(gap), "%.0f ms", f.hitGapTotalMs / std::max(f.hitGaps, 1));
        return {{t.hits, linked ? std::to_string(f.hits) : none},
                {t.betweenHits, linked && f.hitGaps > 0 ? gap : none},
                {t.bestCombo, linked ? std::to_string(f.bestCombo) : none}};
    }

    void LatencyText(ImDrawList* dl, const FightStats& f, float x, float bottom, float width) {
        const strings::Text& t     = T();
        const char*          hint  = LatencyHint(f.latencyOrigin);
        const bool           known = f.latencyOrigin != LatencyOrigin::Default;
        char                 text[64];
        std::snprintf(text, sizeof(text), known ? t.latencyValue : t.latencyDefault,
                      static_cast<int>(std::lround(f.latencyMs)));
        const float hintY = bottom - WrapText(nullptr, {}, width, hint, Type::Small, theme::kTextSecondary);
        PutLine(dl, ImVec2(x, hintY - S(theme::kTextLine)), text, Type::Strong, theme::kText);
        WrapText(dl, ImVec2(x, hintY), width, hint, Type::Small, theme::kTextSecondary);
    }

    void StatsCard(ImVec2 pos, ImVec2 size, bool linked) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        ImVec2               at    = Card(dl, pos, size);
        const float          inner = size.x - S(theme::kSpaceL) * 2.0f;
        const float          row   = S(theme::kStatRow);
        const FightStats     stats = state::GetFightStats();
        PutLine(dl, at, t.fightStats, Type::Title, theme::kText);
        at.y += S(theme::kTitleLine + theme::kSpaceXs);
        at.y += linked ? WrapText(dl, at, inner, t.fightStatsIntro, Type::Small, theme::kTextSecondary)
                       : Notice(dl, at, inner, t.statsNoLink, theme::kWarning);
        at.y += S(theme::kSpaceM);
        const ImVec2 rows = at;
        for (const StatRow& stat : StatRows(stats, linked)) {
            Fill(dl, at, at + ImVec2(inner, g_pixel), theme::kPanel);
            PutText(dl, at, row, stat.label, Type::Body, theme::kText);
            PutText(dl, at + ImVec2(inner - TextWidth(stat.value, Type::Title), 0.0f), row, stat.value, Type::Title,
                    theme::kText);
            at.y += row;
        }
        if (!linked) Veil(dl, rows, at + ImVec2(inner, 0.0f), theme::kCard);
        const float buttonY = pos.y + size.y - S(theme::kSpaceL + theme::kControl);
        if (linked) LatencyText(dl, stats, at.x, buttonY - S(theme::kSpaceM), inner);
        if (Button("##reset", ImVec2(at.x, buttonY), {.label = t.reset, .width = inner, .disabled = !linked}))
            state::fightStatsReset = true;
    }

    void ArenaPage(const Settings& s, ImVec2 origin, ImVec2 size, bool linked) {
        const float testW = S(theme::kTestWidth);
        const float statX = testW + S(theme::kSpaceL);
        TestCard(s, origin, ImVec2(testW, size.y));
        StatsCard(origin + ImVec2(statX, 0.0f), ImVec2(size.x - statX, size.y), linked);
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

    struct FieldSpec {
        const char*            id    = nullptr;
        const char*            label = nullptr;
        std::span<char>        buffer;
        const char*            placeholder = nullptr;
        const char*            action      = nullptr;
        const char*            error       = nullptr;
        bool*                  focus       = nullptr;
        ImGuiInputTextCallback filter      = nullptr;
    };

    Choice FieldPanel(ImDrawList* dl, ImVec2& at, float width, const FieldSpec& spec) {
        Choice choice;
        at.y += Inset(dl, at, width, [&](ImVec2 in, float inner) {
            const ButtonSpec action{.label = spec.action, .look = Look::Primary};
            const float      gap    = S(theme::kChipGap);
            const float      crossX = in.x + inner - S(theme::kControl);
            const float      okX    = crossX - gap - ButtonWidth(action);
            const float      labelH = WrapText(dl, in, inner, spec.label, Type::Small, theme::kTextSecondary);
            const float      y      = in.y + labelH + S(theme::kSpaceS);
            int              flags  = ImGuiInputTextFlags_EnterReturnsTrue;
            if (spec.filter) flags |= ImGuiInputTextFlags_CallbackCharFilter;
            const bool entered = TextField(spec.id, ImVec2(in.x, y), okX - gap - in.x, spec.buffer, spec.placeholder,
                                           flags, *spec.focus, spec.filter);
            choice.confirmed   = Button("##ok", ImVec2(okX, y), action) || entered;
            choice.cancelled   = IconButton("##cancel", ImVec2(crossX, y), pixels::kCross, T().cancel) ||
                               ImGui::IsKeyPressed(ImGuiKey_Escape);
            float bottom = y + S(theme::kControl);
            if (spec.error)
                bottom += S(theme::kSpaceS) +
                          Notice(dl, ImVec2(in.x, bottom + S(theme::kSpaceS)), inner, spec.error, theme::kErrorText);
            return bottom - in.y;
        });
        return choice;
    }

    void ImportPanel(ImDrawList* dl, ImVec2& at, float width) {
        const strings::Text& t = T();
        ImGui::PushID("import");
        const std::string before = g_importBuffer;
        const Choice      choice = FieldPanel(
            dl, at, width,
            {"##code", t.importLabel, g_importBuffer, "JAAJ1-…", t.importButton, g_importError, &g_focusImport});
        ImGui::PopID();
        if (before != g_importBuffer) g_importError = nullptr;
        if (choice.confirmed) DoImport();
        if (choice.cancelled) g_importOpen = false;
    }

    void EmptyProfiles(ImDrawList* dl, ImVec2 pos, ImVec2 size) {
        const strings::Text& t = T();
        const ButtonSpec     create{.label = t.createProfile, .look = Look::Primary, .icon = pixels::kPlus};
        const float          textW = size.x - S(theme::kSpaceXl) * 2.0f;
        const float          textH = WrapText(nullptr, {}, textW, t.noProfileYet, Type::Body, theme::kText, true);
        const float          gap   = S(theme::kSpaceL);
        const float          top   = std::round(pos.y + (size.y - textH - gap - S(theme::kControl)) * 0.5f);
        WrapText(dl, ImVec2(pos.x + S(theme::kSpaceXl), top), textW, t.noProfileYet, Type::Body, theme::kText, true);
        const ImVec2 button(std::round(pos.x + (size.x - ButtonWidth(create)) * 0.5f), top + textH + gap);
        if (Button("##create", button, create)) NewProfile();
    }

    Settings ProfileSettings(int index) {
        int                                  active = profiles::kNone;
        const std::vector<profiles::Profile> list   = profiles::Snapshot(active);
        if (index == active) return state::GetSettings();
        return index < static_cast<int>(list.size()) ? list[index].settings : state::GetSettings();
    }

    void RenameRow(int index, ImDrawList* dl, ImVec2& at, float width) {
        const strings::Text& t      = T();
        const Choice         choice = FieldPanel(dl, at, width,
                                                 {"##name", t.renameHint, g_nameBuffer, nullptr, t.save,
                                                  NameErrorText(g_nameError), &g_focusName, FilterNameChar});
        if (choice.confirmed) {
            g_nameError = profiles::Rename(index, g_nameBuffer);
            if (g_nameError == profiles::NameError::None) g_rowMode = RowMode::Normal;
        }
        if (choice.cancelled) g_rowMode = RowMode::Normal;
    }

    void DeleteRow(int index, const std::string& name, ImDrawList* dl, ImVec2& at, float width) {
        const strings::Text& t = T();
        Choice               choice;
        at.y += Inset(dl, at, width, [&](ImVec2 in, float inner) {
            char title[96];
            std::snprintf(title, sizeof(title), t.deleteTitle, name.c_str());
            float y = in.y + WrapText(dl, in, inner, title, Type::Strong, theme::kText);
            y += WrapText(dl, ImVec2(in.x, y), inner, t.deleteBody, Type::Small, theme::kTextSecondary);
            y += S(theme::kSpaceS);
            choice = DialogButtons(ImVec2(in.x, y), inner, t.cancel,
                                   {.label = t.remove, .look = Look::Danger, .icon = pixels::kTrash});
            return y + S(theme::kControl) - in.y;
        });
        if (choice.cancelled) g_rowMode = RowMode::Normal;
        if (!choice.confirmed) return;
        profiles::Remove(index);
        char message[96];
        std::snprintf(message, sizeof(message), t.deleted, name.c_str());
        ShowToast(message);
        g_rowMode  = RowMode::Normal;
        g_rowIndex = -1;
    }

    void SharePanel(int index, const std::string& name, ImDrawList* dl, ImVec2& at, float width) {
        const strings::Text& t    = T();
        const std::string    code = profilecode::Encode({name, ProfileSettings(index), {}});
        std::snprintf(g_codeBuffer, sizeof(g_codeBuffer), "%s", code.c_str());
        at.y += Inset(dl, at, width, [&](ImVec2 in, float inner) {
            const ButtonSpec copy{.label = t.copy, .look = Look::Primary};
            const float      copyX = in.x + inner - ButtonWidth(copy);
            const float      y =
                in.y + WrapText(dl, in, inner, t.shareHint, Type::Small, theme::kTextSecondary) + S(theme::kSpaceS);
            bool focus = false;
            TextField("##code", ImVec2(in.x, y), copyX - S(theme::kChipGap) - in.x, g_codeBuffer, nullptr,
                      ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AutoSelectAll, focus);
            if (Button("##copy", ImVec2(copyX, y), copy)) {
                ImGui::SetClipboardText(g_codeBuffer);
                ShowToast(t.copied);
            }
            return y + S(theme::kControl) - in.y;
        });
    }

    const char* ServerText(bool bound, bool onServer) {
        if (bound) return T().serverLinked;
        return onServer ? T().serverHint : T().serverNone;
    }

    void ServerPanel(int index, ImDrawList* dl, ImVec2& at, float width) {
        const strings::Text& t     = T();
        const bool           bound = !profiles::Server(index).empty();
        std::string          current;
        if (gamelink::GetStatus() == gamelink::Status::Active) current = gamelink::ServerAddress().value_or("");
        Choice choice;
        at.y += Inset(dl, at, width, [&](ImVec2 in, float inner) {
            const float textH =
                WrapText(dl, in, inner, ServerText(bound, !current.empty()), Type::Small, theme::kTextSecondary);
            const float y = in.y + textH + S(theme::kSpaceS);
            choice        = DialogButtons(ImVec2(in.x, y), inner, t.cancel,
                                          {.label    = bound ? t.serverUnlink : t.serverLink,
                                           .look     = bound ? Look::Normal : Look::Primary,
                                           .disabled = !bound && current.empty()});
            return y + S(theme::kControl) - in.y;
        });
        if (choice.confirmed) profiles::SetServer(index, bound ? std::string() : current);
        if (choice.confirmed || choice.cancelled) g_rowMode = RowMode::Normal;
    }

    void SelectRowMode(int index, RowMode mode) {
        const bool alreadyOpen = g_rowIndex == index && g_rowMode == mode;
        g_rowMode              = alreadyOpen ? RowMode::Normal : mode;
        g_rowIndex             = index;
        g_revealRow            = g_rowMode != RowMode::Normal;
    }

    void NameButton(int index, const std::string& name, bool isActive, ImVec2 pos, ImVec2 size) {
        const strings::Text& t    = T();
        ImDrawList*          dl   = ImGui::GetWindowDrawList();
        const Hit            pick = Press("##pick", pos, size);
        if (pick.clicked && !isActive) profiles::Activate(index);
        if (isActive || pick.hovered) Fill(dl, pos, pos + size, pick.hovered ? theme::kRaised : theme::kPanel);

        const std::string server = profiles::Server(index);
        const float       textX  = pos.x + IconSize() + S(theme::kSpaceS * 2.0f);
        const float       edge   = pos.x + size.x - S(theme::kSpaceS);
        const float       lines  = S(server.empty() ? theme::kTextLine : theme::kTextLine + theme::kSmallLine);
        const float       textY  = pos.y + std::round((size.y - lines) * 0.5f);
        float             right  = edge;
        if (isActive) {
            DrawIcon(dl, pixels::kCheck,
                     ImVec2(pos.x + S(theme::kSpaceS), std::round(pos.y + (size.y - IconSize()) * 0.5f)),
                     theme::kAccent);
            right -= TextWidth(t.active, Type::Small);
            PutText(dl, ImVec2(right, textY), S(theme::kTextLine), t.active, Type::Small, theme::kAccentText);
            right -= S(theme::kSpaceS);
        }
        PutLine(dl, ImVec2(textX, textY), FitText(name, right - textX, Type::Body), Type::Body, theme::kText);
        PutLine(dl, ImVec2(textX, textY + S(theme::kTextLine)), FitText(server, edge - textX, Type::Small), Type::Small,
                theme::kTextSecondary);
    }

    void NormalRow(int index, const std::string& name, bool isActive, ImDrawList* dl, ImVec2& at, float width) {
        const strings::Text& t    = T();
        const float          step = S(theme::kControl + theme::kSpaceS);
        const float          rowH = S(theme::kProfileRow);
        const float          y    = at.y + std::round((rowH - S(theme::kControl)) * 0.5f);
        float                x    = at.x + width - step * 4.0f;
        NameButton(index, name, isActive, at, ImVec2(x - at.x, rowH));
        x += S(theme::kSpaceS);
        if (IconButton("##share", ImVec2(x, y), pixels::kShare, t.share)) SelectRowMode(index, RowMode::Share);
        x += step;
        if (IconButton("##server", ImVec2(x, y), pixels::kServer, t.server)) SelectRowMode(index, RowMode::Server);
        x += step;
        if (IconButton("##rename", ImVec2(x, y), pixels::kPencil, t.rename)) StartRename(index);
        x += step;
        if (IconButton("##delete", ImVec2(x, y), pixels::kTrash, t.remove)) SelectRowMode(index, RowMode::Delete);
        at.y += rowH;
        if (g_rowIndex != index || (g_rowMode != RowMode::Share && g_rowMode != RowMode::Server)) return;
        at.y += S(theme::kSpaceXs);
        if (g_rowMode == RowMode::Share)
            SharePanel(index, name, dl, at, width);
        else
            ServerPanel(index, dl, at, width);
    }

    void ProfileList(ImVec2 pos, ImVec2 size, const std::vector<std::string>& names) {
        const ImVec2 margin = V(theme::kSpaceXs, theme::kSpaceXs);
        const int    active = profiles::ActiveIndex();
        ImGui::SetCursorScreenPos(pos - margin);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        const bool visible =
            ImGui::BeginChild("##profiles", size + margin * 2.0f, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        ImGui::PopStyleVar();
        if (visible) {
            ImDrawList*  dl    = ImGui::GetWindowDrawList();
            const ImVec2 start = ImGui::GetCursorScreenPos();
            const float  width = ImGui::GetContentRegionAvail().x - margin.x * 2.0f;
            ImVec2       at    = start + margin;
            for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                const RowMode mode = g_rowIndex == i ? g_rowMode : RowMode::Normal;
                const float   top  = at.y;
                ImGui::PushID(i);
                if (mode == RowMode::Rename)
                    RenameRow(i, dl, at, width);
                else if (mode == RowMode::Delete)
                    DeleteRow(i, names[i], dl, at, width);
                else
                    NormalRow(i, names[i], i == active, dl, at, width);
                if (g_revealRow && mode != RowMode::Normal) {
                    ImGui::SetCursorScreenPos(ImVec2(at.x, top));
                    ImGui::Dummy(ImVec2(1.0f, at.y - top + margin.y));
                    ImGui::SetScrollHereY(1.0f);
                    g_revealRow = false;
                }
                ImGui::PopID();
                at.y += S(theme::kSpaceXs);
            }
            ImGui::SetCursorScreenPos(start);
            ImGui::Dummy(ImVec2(1.0f, at.y - start.y));
        }
        ImGui::EndChild();
    }

    void ProfilesCard(ImVec2 pos, ImVec2 size) {
        const strings::Text&           t     = T();
        ImDrawList*                    dl    = ImGui::GetWindowDrawList();
        ImVec2                         at    = Card(dl, pos, size);
        const float                    inner = size.x - S(theme::kSpaceL) * 2.0f;
        const std::vector<std::string> names = profiles::Names();
        const ButtonSpec               create{
                          .label = t.newShort, .look = names.empty() ? Look::Normal : Look::Primary, .icon = pixels::kPlus};
        const ButtonSpec import{.label = t.importButton};

        PutLine(dl, at, t.profiles, Type::Title, theme::kText);
        const float newX = at.x + inner - ButtonWidth(create);
        if (Button("##new", ImVec2(newX, at.y), create)) NewProfile();
        if (Button("##import", ImVec2(newX - S(theme::kSpaceM) - ButtonWidth(import), at.y), import)) {
            g_importOpen      = !g_importOpen;
            g_importError     = nullptr;
            g_importBuffer[0] = '\0';
            g_focusImport     = g_importOpen;
        }
        at.y += S(theme::kControl + theme::kSpaceXs);
        PutLine(dl, at, t.profilesIntro, Type::Small, theme::kTextSecondary);
        at.y += S(theme::kSmallLine + theme::kSpaceM);
        if (g_importOpen) {
            ImportPanel(dl, at, inner);
            at.y += S(theme::kSpaceM);
        }

        if (g_rowIndex >= static_cast<int>(names.size())) {
            g_rowMode  = RowMode::Normal;
            g_rowIndex = -1;
        }
        const ImVec2 rest(inner, pos.y + size.y - S(theme::kSpaceL) - at.y);
        if (names.empty())
            EmptyProfiles(dl, at, rest);
        else
            ProfileList(at, rest, names);
    }

    void SoundsToggle(ImDrawList* dl, ImVec2 topRight) {
        const strings::Text& t      = T();
        const ImVec2         size   = ToggleSize();
        const ImVec2         toggle = topRight - ImVec2(size.x, 0.0f);
        const float          labelX = toggle.x - S(theme::kSpaceS) - TextWidth(t.sounds, Type::Body);
        bool                 on     = state::sounds;
        PutText(dl, ImVec2(labelX, toggle.y), size.y, t.sounds, Type::Body, theme::kText);
        Toggle("##sounds", toggle, &on, t.soundsHint);
        state::sounds = on;
    }

    void KeysCard(ImVec2 pos, ImVec2 size) {
        const strings::Text& t     = T();
        ImDrawList*          dl    = ImGui::GetWindowDrawList();
        ImVec2               at    = Card(dl, pos, size);
        const float          inner = size.x - S(theme::kSpaceL) * 2.0f;
        const float          row   = S(theme::kKeyRow);
        PutLine(dl, at, t.keys, Type::Title, theme::kText);
        SoundsToggle(dl, ImVec2(at.x + inner, at.y));
        at.y += S(theme::kTitleLine + theme::kSpaceXs);
        WrapText(dl, at, inner, t.keysIntro, Type::Small, theme::kTextSecondary);
        at.y = pos.y + size.y - S(theme::kSpaceM) - row * 3.0f;

        const std::pair<const char*, KeySlot> rows[] = {
            {t.keyLeft, {BindTarget::Left, state::leftKey, true}},
            {t.keyRight, {BindTarget::Right, state::rightKey, true}},
            {t.keyProfile, {BindTarget::Profile, state::profileKey, true}},
        };
        for (const auto& [label, slot] : rows) {
            ImGui::PushID(static_cast<int>(slot.target));
            PutText(dl, at, row, label, Type::Body, theme::kText);
            KeyCap("##key",
                   ImVec2(at.x + inner - S(theme::kKeyCapWide), at.y + std::round((row - S(theme::kKeyCap)) * 0.5f)),
                   slot);
            ImGui::PopID();
            at.y += row;
        }
    }

    void LanguageCard(ImVec2 pos, ImVec2 size) {
        ImDrawList*  dl = ImGui::GetWindowDrawList();
        const ImVec2 at = Card(dl, pos, size);
        PutLine(dl, at, T().language, Type::Title, theme::kText);

        const ImVec2 rim(g_pixel * 2.0f, g_pixel * 2.0f);
        const ImVec2 a(at.x + rim.x, pos.y + size.y - S(theme::kSpaceL + theme::kSmallControl) - rim.y);
        const ImVec2 b(pos.x + size.x - S(theme::kSpaceL) - rim.x, a.y + S(theme::kSmallControl));
        Rim(dl, a, b, 2.0f, theme::kRaised);
        Rim(dl, a, b, 1.0f, theme::kDeep);
        Fill(dl, a, b, theme::kDeep);
        const std::pair<const char*, Language> languages[] = {{"English", Language::English},
                                                              {"Français", Language::French}};
        const float                            half        = std::round((b.x - a.x) * 0.5f);
        float                                  x           = a.x;
        for (const auto& [label, language] : languages) {
            const bool   on = state::language == language;
            const ImVec2 from(x, a.y);
            const ImVec2 to(x == a.x ? a.x + half : b.x, b.y);
            const Hit    hit = Press(label, from, to - from);
            if (hit.clicked) state::language = language;
            if (on || hit.hovered) Fill(dl, from, to, on ? theme::kAccent : theme::kRaised);
            const ImVec4 ink = hit.hovered ? theme::kText : theme::kTextSecondary;
            PutCentered(dl, from, to, label, on ? Type::Strong : Type::Body, on ? theme::kDeep : ink);
            x = to.x;
        }
    }

    void SavingCard(ImVec2 pos, ImVec2 size) {
        const strings::Text&        t  = T();
        ImDrawList*                 dl = ImGui::GetWindowDrawList();
        const ImVec2                at = Card(dl, pos, size);
        const ButtonSpec            open{.label = t.openFolder};
        const float                 openX  = pos.x + size.x - S(theme::kSpaceL) - ButtonWidth(open);
        const float                 textW  = openX - S(theme::kSpaceL) - at.x;
        const float                 textH  = WrapText(nullptr, {}, textW, t.autoSaveHint, Type::Small, theme::kText);
        const float                 textY  = std::round(at.y + (S(theme::kControl) - textH) * 0.5f);
        const std::filesystem::path folder = platform::ConfigPath().parent_path();
        WrapText(dl, ImVec2(at.x, textY), textW, t.autoSaveHint, Type::Small, theme::kTextSecondary);
        if (Button("##openfolder", ImVec2(openX, at.y), open)) {
            std::error_code error;
            std::filesystem::create_directories(folder, error);
            platform::OpenFolder(folder);
        }
        const std::u8string path = platform::ConfigPath().u8string();
        Tip(std::string(path.begin(), path.end()));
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

    void UpdatesCard(ImVec2 pos, ImVec2 size) {
        const strings::Text& t      = T();
        ImDrawList*          dl     = ImGui::GetWindowDrawList();
        const ImVec2         at     = Card(dl, pos, size);
        const float          right  = pos.x + size.x - S(theme::kSpaceL);
        const ImVec2         toggle = ToggleSize();
        bool                 check  = state::checkUpdates;
        PutText(dl, at, toggle.y, t.updates, Type::Title, theme::kText);
        Toggle("##checkupdates", ImVec2(right - toggle.x, at.y), &check, t.checkUpdatesHint);
        if (check != state::checkUpdates) {
            state::checkUpdates = check;
            if (check) updater::CheckNow();
        }

        const updater::Status status = updater::GetStatus();
        const ButtonSpec      now{.label = t.checkNow};
        const bool            found = UpdateFound(status.phase);
        const float           line  = S(theme::kControl);
        const ImVec2          next(at.x, pos.y + size.y - S(theme::kSpaceM) - line);
        const float           textW = (found ? right : right - ButtonWidth(now) - S(theme::kSpaceS)) - at.x;
        const std::string     text  = UpdateLine(status);
        const float           textH = WrapText(nullptr, {}, textW, text.c_str(), Type::Small, theme::kTextSecondary);
        WrapText(dl, ImVec2(next.x, std::round(next.y + (line - textH) * 0.5f)), textW, text.c_str(), Type::Small,
                 theme::kTextSecondary);
        if (!found && Button("##checknow", ImVec2(right - ButtonWidth(now), next.y), now) &&
            status.phase != updater::Phase::Checking)
            updater::CheckNow();
    }

    void SettingsPage(ImVec2 origin, ImVec2 size) {
        const float  gap    = S(theme::kStackGap);
        const float  rightW = S(theme::kSideWidth);
        const float  leftW  = size.x - rightW - S(theme::kSpaceL);
        const float  save   = S(theme::kControl + theme::kSpaceL * 2.0f);
        const float  lang   = S(theme::kLanguageCard);
        const float  update = S(theme::kUpdatesCard);
        const ImVec2 right  = origin + ImVec2(size.x - rightW, 0.0f);
        ProfilesCard(origin, ImVec2(leftW, size.y - save - gap));
        SavingCard(origin + ImVec2(0.0f, size.y - save), ImVec2(leftW, save));
        KeysCard(right, ImVec2(rightW, size.y - lang - update - gap * 2.0f));
        LanguageCard(right + ImVec2(0.0f, size.y - update - gap - lang), ImVec2(rightW, lang));
        UpdatesCard(right + ImVec2(0.0f, size.y - update), ImVec2(rightW, update));
    }

    void PageArea(Settings& s, bool linked) {
        const float  pad    = S(theme::kPanelPad);
        const ImVec2 origin = ImGui::GetWindowPos() + V(theme::kPanelX, theme::kPanelTop) + ImVec2(pad, pad);
        const ImVec2 size   = V(theme::kPanelWidth, theme::kPanelHeight) - ImVec2(pad, pad) * 2.0f;
        ImGui::PushID(static_cast<int>(g_page));
        switch (g_page) {
        case Page::Clicker:  ClickerPage(s, origin, size.x, linked); break;
        case Page::Arena:    ArenaPage(s, origin, size, linked); break;
        case Page::Settings: SettingsPage(origin, size); break;
        }
        ImGui::PopID();
    }

    float NotesBox(ImVec2 pos, float width, const std::string& notes) {
        const float pad    = S(theme::kSpaceM);
        const float textW  = width - pad * 2.0f - S(theme::kSpaceM);
        const float textH  = WrapText(nullptr, {}, textW, notes.c_str(), Type::Small, theme::kText);
        const float height = std::min(textH + pad * 2.0f, S(theme::kNotesHeight));
        Well(ImGui::GetWindowDrawList(), pos, pos + ImVec2(width, height), false);
        ImGui::SetCursorScreenPos(pos);
        if (ImGui::BeginChild("##notes", ImVec2(width, height), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground)) {
            WrapText(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos() + ImVec2(pad, pad), textW, notes.c_str(),
                     Type::Small, theme::kText);
            ImGui::Dummy(ImVec2(textW, textH + pad * 2.0f));
        }
        ImGui::EndChild();
        return height;
    }

    void ProgressBar(ImDrawList* dl, ImVec2 pos, float width, float progress) {
        char label[64];
        std::snprintf(label, sizeof(label), T().updateProgress, static_cast<int>(progress * 100.0f));
        const float  height = g_pixel * 6.0f;
        const float  pitch  = g_pixel * 6.0f;
        const ImVec2 a      = pos + ImVec2(g_pixel, g_pixel);
        const ImVec2 b(pos.x + width - g_pixel, a.y + height);
        Well(dl, a, b, false);
        const float end = a.x + (b.x - a.x) * std::clamp(progress, 0.0f, 1.0f);
        for (float x = a.x + g_pixel; x + pitch <= end; x += pitch)
            Fill(dl, ImVec2(x, a.y + g_pixel), ImVec2(x + pitch - g_pixel, b.y - g_pixel), theme::kAccent);
        PutLine(dl, ImVec2(pos.x, b.y + S(theme::kSpaceXs) + g_pixel), label, Type::Small, theme::kTextSecondary);
    }

    void UpdateFooter(const updater::Status& status, ImVec2 pos, float width) {
        const strings::Text& t  = T();
        ImDrawList*          dl = ImGui::GetWindowDrawList();
        switch (status.phase) {
        case updater::Phase::Downloading: ProgressBar(dl, pos, width, status.progress); return;
        case updater::Phase::Ready:
            PutText(dl, pos, S(theme::kControl), t.updateRestarting, Type::Body, theme::kTextSecondary);
            if (!g_restartAsked) {
                g_restartAsked = true;
                ImGui::CloseCurrentPopup();
                RestartForUpdate();
            }
            return;
        default: break;
        }

        const bool   failed = status.phase == updater::Phase::InstallFailed;
        const Choice choice = DialogButtons(pos, width, t.updateLater,
                                            {.label = failed ? t.updateRetry : t.updateInstall, .look = Look::Primary});
        if (choice.confirmed) updater::Install();
        if (choice.cancelled || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    }

    void UpdateDialog() {
        if (g_updateOpen) {
            ImGui::OpenPopup("##update");
            g_updateOpen = false;
        }
        constexpr float             kPad   = theme::kSpaceXl;
        const std::optional<ImVec2> origin = BeginPop({.id    = "##update",
                                                       .pos   = ImGui::GetMainViewport()->GetCenter(),
                                                       .pivot = {0.5f, 0.5f},
                                                       .width = theme::kUpdateWidth,
                                                       .pad   = kPad,
                                                       .modal = true});
        if (!origin) return;

        const strings::Text&  t      = T();
        const updater::Status status = updater::GetStatus();
        ImDrawList*           dl     = ImGui::GetWindowDrawList();
        const float           x      = origin->x;
        const float           width  = S(theme::kUpdateWidth - kPad * 2.0f);
        const float           gap    = S(theme::kSpaceM);
        float                 y      = origin->y;
        char                  text[256];

        std::snprintf(text, sizeof(text), t.updateTitle, status.version.c_str());
        y += WrapText(dl, *origin, width, text, Type::Title, theme::kText) + S(theme::kSpaceS);
        std::snprintf(text, sizeof(text), t.updateCurrent, updater::CurrentVersion());
        y += WrapText(dl, ImVec2(x, y), width, text, Type::Small, theme::kTextSecondary) + gap;
        if (!status.notes.empty()) y += NotesBox(ImVec2(x, y), width, status.notes) + gap;
        if (status.phase == updater::Phase::InstallFailed)
            y += Notice(dl, ImVec2(x, y), width, t.updateFailed, theme::kErrorText) + gap;
        UpdateFooter(status, ImVec2(x, y), width);
        EndPop(y + S(theme::kControl) - origin->y, kPad);
    }

    void SaveIfChanged() {
        const SavedState current = SavedState::Current();
        if (current == g_saved || current == g_failedSave || ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
        SaveNow(current);
    }
}

namespace gui {
    void Init(const Host& host, float dpiScale, const theme::Fonts& fonts) {
        g_host  = host;
        g_scale = dpiScale;
        g_pixel = ArtPixel(theme::kArtPixel);
        g_fonts = fonts;
        g_saved = SavedState::Current();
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
