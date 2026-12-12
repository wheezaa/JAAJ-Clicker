#pragma once
#include <cstdint>
#include <vector>

#include "core/Combat.h"
#include "core/Rhythm.h"
#include "core/State.h"

class FightSimulator {
public:
    explicit FightSimulator(double latencyMs);

    void Update(double nowMs, CombatView& combat);
    bool OnClick(double nowMs);

private:
    struct PendingHurt {
        double seenAtMs;
    };

    double                   latencyMs_;
    double                   startMs_        = -1.0;
    double                   vulnerableAtMs_ = 0.0;
    std::vector<PendingHurt> pending_;
    uint32_t                 targetHurts_    = 0;
    double                   targetHurtAtMs_ = 0.0;
};

struct SimulatedFight {
    std::vector<ClickMark> clicks;
    std::vector<double>    hits;
};

SimulatedFight SimulateFight(const RhythmParams& p, double latencyMs, double knownLatencyMs, double durationMs,
                             uint32_t seed);
