#include "ui/Theme.h"

#include <filesystem>
#include <system_error>

#include "core/Resources.h"

namespace {
    constexpr float kBaseFontSize = 13.0f;

#if defined(_WIN32)
    constexpr const char* kFallbackFonts[] = {R"(C:\Windows\Fonts\segoeui.ttf)"};
#elif defined(__APPLE__)
    constexpr const char* kFallbackFonts[] = {"/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
                                              "/Library/Fonts/Arial Unicode.ttf"};
#else
    constexpr const char* kFallbackFonts[] = {
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"};
#endif

    void MergeFallbackFont() {
        for (const char* path : kFallbackFonts) {
            std::error_code error;
            if (!std::filesystem::exists(path, error)) continue;
            ImFontConfig fallback;
            fallback.MergeMode = true;
            if (ImGui::GetIO().Fonts->AddFontFromFileTTF(path, kBaseFontSize, &fallback)) return;
        }
    }

    ImFont* LoadEmbeddedFont(resources::Bytes data, bool pixelArt) {
        if (data.empty()) return nullptr;

        ImGuiIO&     io = ImGui::GetIO();
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        if (pixelArt) {
            cfg.OversampleH = 1;
            cfg.OversampleV = 1;
            cfg.PixelSnapH  = true;
        }
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data.data()),
                                                      static_cast<int>(data.size()), kBaseFontSize, &cfg);
        if (!font) return nullptr;

        MergeFallbackFont();
        return font;
    }
}

namespace theme {
    Fonts Apply(float dpiScale) {
        ImGuiStyle& st = ImGui::GetStyle();
        ImGui::StyleColorsDark(&st);

        st.WindowPadding     = ImVec2(kSpaceS, kSpaceS);
        st.ItemSpacing       = ImVec2(kSpaceS, kSpaceS);
        st.WindowRounding    = kRadius;
        st.ChildRounding     = kRadius;
        st.FrameRounding     = kRadius;
        st.PopupRounding     = kRadius;
        st.GrabRounding      = kRadius;
        st.ScrollbarRounding = kRadius;
        st.ScrollbarSize     = kSpaceS;
        st.ScrollbarPadding  = 0.0f;
        st.WindowBorderSize  = 0.0f;
        st.ChildBorderSize   = 0.0f;
        st.PopupBorderSize   = kArtPixel;
        st.FrameBorderSize   = 0.0f;

        ImVec4* c                        = st.Colors;
        c[ImGuiCol_Text]                 = kText;
        c[ImGuiCol_TextDisabled]         = kTextMuted;
        c[ImGuiCol_WindowBg]             = kPage;
        c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg]              = kDeep;
        c[ImGuiCol_Border]               = kEdge;
        c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg]              = kPage;
        c[ImGuiCol_FrameBgHovered]       = kPage;
        c[ImGuiCol_FrameBgActive]        = kPage;
        c[ImGuiCol_ScrollbarBg]          = kDeep;
        c[ImGuiCol_ScrollbarGrab]        = kEdge;
        c[ImGuiCol_ScrollbarGrabHovered] = kTextMuted;
        c[ImGuiCol_ScrollbarGrabActive]  = kTextSecondary;
        c[ImGuiCol_TextSelectedBg]       = kAccentDark;
        c[ImGuiCol_ModalWindowDimBg]     = Alpha(kDeep, 0.8f);
        c[ImGuiCol_InputTextCursor]      = kText;

        st.ScaleAllSizes(dpiScale);
        st.FontScaleDpi = dpiScale;
        st.FontSizeBase = kBaseFontSize * kFontEm;

        Fonts fonts;
        fonts.regular = LoadEmbeddedFont(resources::FontRegular(), false);
        fonts.medium  = LoadEmbeddedFont(resources::FontMedium(), false);
        fonts.pixel   = LoadEmbeddedFont(resources::FontPixel(), true);
        if (!fonts.regular) fonts.regular = ImGui::GetIO().Fonts->AddFontDefault();
        if (!fonts.medium) fonts.medium = fonts.regular;
        if (!fonts.pixel) fonts.pixel = fonts.medium;
        return fonts;
    }
}
