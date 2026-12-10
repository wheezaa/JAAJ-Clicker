#pragma once
#include <cstdint>
#include <random>
#include <vector>

#include "core/Combat.h"
#include "core/Rhythm.h"
#include "core/State.h"

class FightSimulator {
public:
    FightSimulator(double latencyMs, uint32_t seed);

    void Update(double nowMs, CombatView& combat);
    bool OnClick(double nowMs);

private:
    struct PendingHurt {
        double seenAtMs;
    };

    double                   latencyMs_;
    std::mt19937             rng_;
    double                   startMs_        = -1.0;
    double                   vulnerableAtMs_ = 0.0;
    std::vector<PendingHurt> pending_;
    uint32_t                 targetHurts_    = 0;
    double                   targetHurtAtMs_ = 0.0;
    uint32_t                 selfHurts_      = 0;
    double                   selfHurtAtMs_   = 0.0;
    double                   nextSelfHurtMs_ = 0.0;
};

struct SimulatedFight {
    std::vector<ClickMark> clicks;
    std::vector<double>    hits;
};

SimulatedFight SimulateFight(const RhythmParams& p, double latencyMs, double knownLatencyMs, double durationMs,
                             uint32_t seed);
