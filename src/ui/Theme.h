#pragma once

#include "imgui.h"

namespace theme {
    inline const ImVec4 kDeep{0.110f, 0.071f, 0.063f, 1.0f};
    inline const ImVec4 kPage{0.169f, 0.122f, 0.110f, 1.0f};
    inline const ImVec4 kCard{0.200f, 0.145f, 0.122f, 1.0f};
    inline const ImVec4 kTab{0.220f, 0.157f, 0.141f, 1.0f};
    inline const ImVec4 kPanel{0.290f, 0.212f, 0.188f, 1.0f};
    inline const ImVec4 kRaised{0.369f, 0.275f, 0.243f, 1.0f};
    inline const ImVec4 kRaisedHover{0.435f, 0.329f, 0.290f, 1.0f};
    inline const ImVec4 kCardEdge{0.420f, 0.318f, 0.282f, 1.0f};
    inline const ImVec4 kEdge{0.541f, 0.416f, 0.369f, 1.0f};
    inline const ImVec4 kText{0.984f, 0.945f, 0.863f, 1.0f};
    inline const ImVec4 kTextSecondary{0.827f, 0.745f, 0.612f, 1.0f};
    inline const ImVec4 kTextMuted{0.659f, 0.537f, 0.482f, 1.0f};
    inline const ImVec4 kAccent{0.247f, 0.757f, 0.659f, 1.0f};
    inline const ImVec4 kAccentHover{0.373f, 0.839f, 0.753f, 1.0f};
    inline const ImVec4 kAccentLight{0.616f, 0.922f, 0.863f, 1.0f};
    inline const ImVec4 kAccentDark{0.137f, 0.502f, 0.435f, 1.0f};
    inline const ImVec4 kAccentText{0.435f, 0.878f, 0.788f, 1.0f};
    inline const ImVec4 kHeart{0.914f, 0.314f, 0.247f, 1.0f};
    inline const ImVec4 kHeartHover{1.000f, 0.416f, 0.345f, 1.0f};
    inline const ImVec4 kHeartLight{1.000f, 0.635f, 0.576f, 1.0f};
    inline const ImVec4 kHeartDark{0.639f, 0.173f, 0.149f, 1.0f};
    inline const ImVec4 kHeartShade{0.710f, 0.196f, 0.184f, 1.0f};
    inline const ImVec4 kErrorText{1.000f, 0.608f, 0.541f, 1.0f};
    inline const ImVec4 kWarning{0.949f, 0.745f, 0.361f, 1.0f};
    inline const ImVec4 kWarningDark{0.710f, 0.506f, 0.165f, 1.0f};
    inline const ImVec4 kEarth{0.659f, 0.384f, 0.227f, 1.0f};
    inline const ImVec4 kEarthLight{0.816f, 0.541f, 0.333f, 1.0f};
    inline const ImVec4 kWhite{1.000f, 1.000f, 1.000f, 1.0f};

    inline constexpr float kRadius = 0.0f;

    inline constexpr float kArtPixel    = 2.0f;
    inline constexpr float kLargePixel  = 3.0f;
    inline constexpr float kHugePixel   = 4.0f;
    inline constexpr float kPixelFontEm = 20.0f;

    inline constexpr float kFontEm    = 1.185f;
    inline constexpr float kTextSize  = 14.0f;
    inline constexpr float kTextLine  = 20.0f;
    inline constexpr float kSmallSize = 13.0f;
    inline constexpr float kSmallLine = 18.0f;
    inline constexpr float kTitleLine = 32.0f;
    inline constexpr float kLargeLine = 40.0f;
    inline constexpr float kHugeLine  = 56.0f;

    inline constexpr float kIconNudge = 1.0f;
    inline constexpr float kSpaceXs   = 4.0f;
    inline constexpr float kSpaceS    = 8.0f;
    inline constexpr float kSpaceM    = 12.0f;
    inline constexpr float kSpaceL    = 16.0f;
    inline constexpr float kSpaceXl   = 20.0f;

    inline constexpr float kHeaderHeight = 60.0f;
    inline constexpr float kPanelTop     = 104.0f;
    inline constexpr float kPanelX       = 20.0f;
    inline constexpr float kPanelWidth   = 720.0f;
    inline constexpr float kPanelHeight  = 500.0f;
    inline constexpr float kPanelPad     = 18.0f;
    inline constexpr float kTabHeight    = 38.0f;
    inline constexpr float kTabSelected  = 44.0f;

    inline constexpr float kControl      = 32.0f;
    inline constexpr float kSmallControl = 28.0f;
    inline constexpr float kKeyCap       = 30.0f;
    inline constexpr float kKeyCapWide   = 88.0f;
    inline constexpr float kKeyCapMax    = 58.0f;
    inline constexpr float kKeyRow       = 36.0f;
    inline constexpr float kTightRow     = 26.0f;
    inline constexpr float kProfileRow   = 40.0f;
    inline constexpr float kSwitchRow    = 44.0f;
    inline constexpr float kChipGap      = 10.0f;
    inline constexpr float kNameWidth    = 130.0f;
    inline constexpr float kRangeWidth   = 170.0f;
    inline constexpr float kLanguageCard = 104.0f;
    inline constexpr float kUpdatesCard  = 108.0f;
    inline constexpr float kToggleWidth  = 74.0f;
    inline constexpr float kToggleKnob   = 24.0f;
    inline constexpr float kToggleHeight = 28.0f;
    inline constexpr float kBarHeight    = 30.0f;
    inline constexpr float kThumbWidth   = 12.0f;

    inline constexpr float kColumnHeight = 288.0f;
    inline constexpr float kSlotWidth    = 110.0f;
    inline constexpr float kSlotHeight   = 114.0f;
    inline constexpr float kHotbarHeight = 142.0f;
    inline constexpr float kTestWidth    = 416.0f;
    inline constexpr float kPadHeight    = 264.0f;
    inline constexpr float kStatRow      = 44.0f;
    inline constexpr float kSideWidth    = 284.0f;
    inline constexpr float kStackGap     = 14.0f;

    inline constexpr float kMenuWidth   = 326.0f;
    inline constexpr float kLinkWidth   = 300.0f;
    inline constexpr float kDialogWidth = 380.0f;
    inline constexpr float kUpdateWidth = 460.0f;
    inline constexpr float kNotesHeight = 180.0f;

    inline constexpr float kDisabledAlpha = 0.5f;

    inline ImVec4 Alpha(const ImVec4& c, float a) { return {c.x, c.y, c.z, c.w * a}; }

    struct Fonts {
        ImFont* regular = nullptr;
        ImFont* medium  = nullptr;
        ImFont* pixel   = nullptr;
    };

    Fonts Apply(float dpiScale);
}
