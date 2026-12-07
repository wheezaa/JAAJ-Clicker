#include "ui/Theme.h"

#include <filesystem>
#include <system_error>

#include "core/Resources.h"

namespace {
    constexpr float kBaseFontSize = 13.0f;

#if defined(_WIN32)
    constexpr const char* kFallbackFonts[] = {"C:\\Windows\\Fonts\\segoeui.ttf"};
#elif defined(__APPLE__)
    constexpr const char* kFallbackFonts[] = {"/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
                                              "/Library/Fonts/Arial Unicode.ttf"};
#else
    constexpr const char* kFallbackFonts[] = {"/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
                                              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                              "/usr/share/fonts/TTF/DejaVuSans.ttf",
                                              "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",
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

    ImFont* LoadEmbeddedFont(resources::Bytes data) {
        if (data.empty()) return nullptr;

        ImGuiIO&     io = ImGui::GetIO();
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data.data()), static_cast<int>(data.size()),
                                                      kBaseFontSize, &cfg);
        if (!font) return nullptr;

        MergeFallbackFont();
        return font;
    }
}

namespace theme {
    Fonts Apply(float dpiScale) {
        ImGuiStyle& st = ImGui::GetStyle();
        ImGui::StyleColorsDark(&st);

        st.WindowPadding     = ImVec2(8, 6);
        st.FramePadding      = ImVec2(12, 9);
        st.ItemSpacing       = ImVec2(8, 8);
        st.ItemInnerSpacing  = ImVec2(8, 8);
        st.WindowRounding    = 0.0f;
        st.ChildRounding     = 0.0f;
        st.FrameRounding     = 8.0f;
        st.PopupRounding     = 12.0f;
        st.GrabRounding      = 4.0f;
        st.ScrollbarRounding = 4.0f;
        st.ScrollbarSize     = 8.0f;
        st.WindowBorderSize  = 0.0f;
        st.ChildBorderSize   = 0.0f;
        st.PopupBorderSize   = 1.0f;
        st.FrameBorderSize   = 1.0f;
        st.DisabledAlpha     = 0.4f;

        ImVec4* c = st.Colors;
        c[ImGuiCol_Text]                 = kText;
        c[ImGuiCol_TextDisabled]         = kTextMuted;
        c[ImGuiCol_WindowBg]             = kPage;
        c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg]              = kRaised;
        c[ImGuiCol_Border]               = Line(kLineStrong);
        c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg]              = kPage;
        c[ImGuiCol_FrameBgHovered]       = kPage;
        c[ImGuiCol_FrameBgActive]        = kPage;
        c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab]        = Line(0.10f);
        c[ImGuiCol_ScrollbarGrabHovered] = Line(0.16f);
        c[ImGuiCol_ScrollbarGrabActive]  = Line(0.22f);
        c[ImGuiCol_TextSelectedBg]       = Alpha(kAccent, 0.35f);
        c[ImGuiCol_ModalWindowDimBg]     = Alpha(kDeep, 0.72f);
        c[ImGuiCol_NavCursor]            = kAccent;
        c[ImGuiCol_InputTextCursor]      = kText;
        c[ImGuiCol_Separator]            = Line(kLine);
        c[ImGuiCol_Button]               = kRaised;
        c[ImGuiCol_ButtonHovered]        = kRaisedHover;
        c[ImGuiCol_ButtonActive]         = kRaisedHover;

        st.ScaleAllSizes(dpiScale);
        st.FontScaleDpi = dpiScale;
        st.FontSizeBase = kBaseFontSize * kFontEm;

        Fonts fonts;
        fonts.medium   = LoadEmbeddedFont(resources::FontMedium());
        fonts.semibold = LoadEmbeddedFont(resources::FontSemibold());
        if (!fonts.medium) fonts.medium = ImGui::GetIO().Fonts->AddFontDefault();
        if (!fonts.semibold) fonts.semibold = fonts.medium;
        return fonts;
    }
}
