#pragma once
#include <algorithm>
#include <cstdint>

#include "core/State.h"
#include "core/Target.h"

struct TapWindow {
    double fromMs;
    double untilMs;
};

inline constexpr double kSprintRestartMs = 100.0;
inline constexpr double kLongestTapMs    = 300.0;

inline TapWindow PlanTap(double hurtAtMs, double latencyMs) {
    const double latest = std::max(hurtAtMs, hurtAtMs + kVulnerableAfterMs - latencyMs - kSprintRestartMs);
    return {hurtAtMs, std::min(hurtAtMs + kLongestTapMs, latest)};
}

class SprintReset {
public:
    void Observe(const Settings& s, const GameView& view, bool fighting, double latencyMs);

private:
    HurtWatch hurts_;
};
