#pragma once
#include <cstdint>
#include <optional>
#include <random>

#include "core/Combat.h"
#include "core/State.h"

struct SpikeConfig {
    bool   enabled = false;
    double minCps  = 0.0;
    double maxCps  = 0.0;
};

struct RhythmParams {
    double      minCps   = 10.0;
    double      maxCps   = 14.0;
    double      capCps   = limits::kMaxCps;
    bool        hitReset = false;
    SpikeConfig spikes;
};

struct Beat {
    double intervalMs;
    bool   spike;
};

RhythmParams RangeParams(float minCps, float maxCps);
RhythmParams ColumnParams(const Settings& s, bool left);

class Rhythm {
public:
    void          Observe(const RhythmParams& p, const CombatView& combat, double nowMs, double latencyMs, bool active,
                          std::mt19937& rng);
    double        PullForward(double nextMs) const;
    Beat          Next(const RhythmParams& p, double nowMs, std::mt19937& rng);
    static double HoldRatio(std::mt19937& rng);

private:
    struct Burst {
        double startMs;
        double endMs;
    };

    struct CombatEvents {
        bool targetHurt    = false;
        bool targetChanged = false;
        bool reachedPlayer = false;
    };

    CombatEvents TrackCombat(const CombatView& combat, double nowMs);
    void         TryStart(double nowMs, std::mt19937& rng);
    void         PickRandomDue(std::mt19937& rng);
    void         Clear();

    std::optional<Burst> burst_;
    double               lastBurstEndMs_ = -1e9;
    double               syncStartMs_    = -1.0;
    double               lastObserveMs_  = -1.0;
    double               eligibleMs_     = 0.0;
    double               randomDueMs_    = -1.0;
    bool                 onPlayer_       = false;
    double               leftPlayerAtMs_ = -1e9;
    HurtWatch            hurts_;
    double               lastClickMs_ = -1e9;
    double               burstTopCps_ = 0.0;
    double               capCps_      = limits::kMaxCps;
};
