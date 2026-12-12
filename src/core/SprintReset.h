#pragma once
#include <algorithm>
#include <cstdint>
#include <random>

#include "core/State.h"
#include "core/Target.h"

struct TapWindow {
    double fromMs;
    double untilMs;
};

inline constexpr double kSprintRestartMs = 100.0;

inline TapWindow PlanTap(double hurtAtMs, double delayMs, double durationMs, double latencyMs) {
    const double latest = std::max(hurtAtMs, hurtAtMs + kVulnerableAfterMs - latencyMs - kSprintRestartMs);
    const double from   = std::min(hurtAtMs + delayMs, latest);
    return {from, std::min(from + durationMs, latest)};
}

class SprintReset {
public:
    void Observe(const Settings& s, const GameView& view, bool fighting, double latencyMs, std::mt19937& rng);

private:
    HurtWatch hurts_;
};
