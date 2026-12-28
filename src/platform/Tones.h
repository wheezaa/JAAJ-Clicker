#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "platform/Platform.h"

namespace platform {
    inline constexpr int kToneRate = 44100;

    inline double ToneHz(Tone tone) {
        switch (tone) {
        case Tone::On:      return 880.0;
        case Tone::Off:     return 587.0;
        case Tone::Profile: break;
        }
        return 1175.0;
    }

    inline std::vector<int16_t> ToneSamples(Tone tone) {
        constexpr double kSeconds = 0.08;
        constexpr double kFadeIn  = 0.008;
        constexpr double kFadeOut = 0.04;
        constexpr double kVolume  = 0.12 * 32767.0;

        const double         turn = 2.0 * std::numbers::pi * ToneHz(tone);
        std::vector<int16_t> samples(static_cast<size_t>(kSeconds * kToneRate));
        for (size_t i = 0; i < samples.size(); ++i) {
            const double at   = static_cast<double>(i) / kToneRate;
            const double fade = std::min({1.0, at / kFadeIn, (kSeconds - at) / kFadeOut});
            samples[i]        = static_cast<int16_t>(std::lround(std::sin(turn * at) * fade * kVolume));
        }
        return samples;
    }
}
