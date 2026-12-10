#include "core/Simulation.h"

#include <algorithm>
#include <cmath>

namespace {
    constexpr double kTickMs            = 50.0;
    constexpr double kInvulnerableMs    = 500.0;
    constexpr double kMinSelfHurtGapMs  = 900.0;
    constexpr double kMaxSelfHurtGapMs  = 1700.0;
    constexpr int    kSimulatedTargetId = 1;
    constexpr double kSimulationStepMs  = 1.0;

    double Uniform(double lo, double hi, std::mt19937& rng) {
        return std::uniform_real_distribution<double>(lo, std::max(lo, hi))(rng);
    }
}

FightSimulator::FightSimulator(double latencyMs, uint32_t seed) : latencyMs_(latencyMs), rng_(seed) {}

void FightSimulator::Update(double nowMs, CombatView& combat) {
    if (startMs_ < 0.0) {
        startMs_        = nowMs;
        nextSelfHurtMs_ = nowMs + Uniform(kMinSelfHurtGapMs, kMaxSelfHurtGapMs, rng_);
    }

    std::erase_if(pending_, [&](const PendingHurt& hurt) {
        if (hurt.seenAtMs > nowMs) return false;
        ++targetHurts_;
        targetHurtAtMs_ = hurt.seenAtMs;
        return true;
    });

    if (nowMs >= nextSelfHurtMs_) {
        ++selfHurts_;
        selfHurtAtMs_   = nextSelfHurtMs_;
        nextSelfHurtMs_ = nowMs + Uniform(kMinSelfHurtGapMs, kMaxSelfHurtGapMs, rng_);
    }

    combat.onPlayer       = true;
    combat.targetId       = kSimulatedTargetId;
    combat.targetHurts    = targetHurts_;
    combat.targetHurtAtMs = targetHurtAtMs_;
    combat.selfHurts      = selfHurts_;
    combat.selfHurtAtMs   = selfHurtAtMs_;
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

SimulatedFight SimulateFight(const RhythmParams& p, double latencyMs, double knownLatencyMs, double durationMs,
                             uint32_t seed) {
    SimulatedFight result;
    std::mt19937   rng{seed};
    Rhythm         rhythm;
    FightSimulator target(latencyMs, seed + 1);
    CombatView     combat;
    double         next     = -1.0;
    bool           gapSpike = false;

    for (double t = 0.0; t <= durationMs; t += kSimulationStepMs) {
        target.Update(t, combat);
        rhythm.Observe(p, combat, t, knownLatencyMs, true, rng);
        if (next < 0.0) {
            const Beat first = rhythm.Next(p, t, rng);
            next             = t + first.intervalMs;
            gapSpike         = first.spike;
            continue;
        }
        next = std::max(t, rhythm.PullForward(next));
        if (t < next) continue;

        const Beat beat = rhythm.Next(p, t, rng);
        result.clicks.push_back({t, gapSpike});
        if (target.OnClick(t)) result.hits.push_back(t);
        gapSpike = beat.spike;
        next     = t + beat.intervalMs;
    }
    return result;
}
