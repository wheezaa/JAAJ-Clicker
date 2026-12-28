#include "core/Simulation.h"

#include <algorithm>
#include <cmath>

namespace {
    constexpr double kTickMs            = 50.0;
    constexpr double kInvulnerableMs    = 500.0;
    constexpr int    kSimulatedTargetId = 1;
}

FightSimulator::FightSimulator(double latencyMs) : latencyMs_(latencyMs) {}

void FightSimulator::Update(double nowMs, CombatView& combat) {
    if (startMs_ < 0.0) startMs_ = nowMs;

    std::erase_if(pending_, [&](const PendingHurt& hurt) {
        if (hurt.seenAtMs > nowMs) return false;
        ++targetHurts_;
        targetHurtAtMs_ = hurt.seenAtMs;
        return true;
    });

    combat.onPlayer       = true;
    combat.targetId       = kSimulatedTargetId;
    combat.targetHurts    = targetHurts_;
    combat.targetHurtAtMs = targetHurtAtMs_;
}

bool FightSimulator::OnClick(double nowMs) {
    const double oneWay  = latencyMs_ * 0.5;
    const double arrival = nowMs + oneWay - startMs_;
    const double tick    = std::ceil(arrival / kTickMs) * kTickMs;
    if (tick < vulnerableAtMs_) return false;

    vulnerableAtMs_ = tick + kInvulnerableMs;
    pending_.push_back({startMs_ + tick + oneWay});
    return true;
}
