#pragma once

#include "imgui.h"

namespace theme {
    inline const ImVec4 kDeep{0.027f, 0.031f, 0.051f, 1.00f};
    inline const ImVec4 kPage{0.043f, 0.051f, 0.078f, 1.00f};
    inline const ImVec4 kCard{0.067f, 0.078f, 0.110f, 1.00f};
    inline const ImVec4 kRaised{0.102f, 0.118f, 0.157f, 1.00f};
    inline const ImVec4 kRaisedHover{0.125f, 0.141f, 0.184f, 1.00f};
    inline const ImVec4 kText{0.933f, 0.941f, 0.961f, 1.00f};
    inline const ImVec4 kTextSecondary{0.639f, 0.663f, 0.722f, 1.00f};
    inline const ImVec4 kTextMuted{0.478f, 0.510f, 0.588f, 1.00f};
    inline const ImVec4 kAccent{0.357f, 0.745f, 1.000f, 1.00f};
    inline const ImVec4 kSpike{1.000f, 0.624f, 0.200f, 1.00f};
    inline const ImVec4 kPositive{0.298f, 0.765f, 0.541f, 1.00f};
    inline const ImVec4 kNegative{0.898f, 0.282f, 0.302f, 1.00f};
    inline const ImVec4 kNegativeText{0.925f, 0.416f, 0.431f, 1.00f};
    inline const ImVec4 kWarning{0.898f, 0.694f, 0.290f, 1.00f};
    inline const ImVec4 kWarningText{0.890f, 0.761f, 0.498f, 1.00f};
    inline const ImVec4 kWhite{1.000f, 1.000f, 1.000f, 1.00f};
    inline const ImVec4 kShadow{0.000f, 0.000f, 0.000f, 1.00f};

    inline constexpr float kFontEm = 1.364f;

    inline constexpr float kCardLine   = 0.06f;
    inline constexpr float kLine       = 0.08f;
    inline constexpr float kLineStrong = 0.12f;
    inline constexpr float kChipLine   = 0.16f;

    inline ImVec4 Alpha(const ImVec4& c, float a) { return {c.x, c.y, c.z, c.w * a}; }

    inline ImVec4 Line(float a) { return Alpha(kText, a); }

    struct Fonts {
        ImFont* medium   = nullptr;
        ImFont* semibold = nullptr;
    };

    Fonts Apply(float dpiScale);
}
