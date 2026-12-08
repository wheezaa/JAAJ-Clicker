#pragma once
#include <cstdint>
#include <optional>
#include <random>

#include "core/Combat.h"
#include "core/State.h"

struct SpikeConfig {
    bool   enabled         = false;
    double minCps          = 0.0;
    double maxCps          = 0.0;
    double minHoldMs       = 200.0;
    double maxHoldMs       = 400.0;
    double rampMs          = 0.0;
    double minEveryMs      = 1000.0;
    double maxEveryMs      = 3000.0;
    double cooldownMs      = 400.0;
    bool   random          = true;
    bool   randomOnPlayers = true;
    bool   opener          = true;
    bool   hitSync         = true;
    bool   counter         = true;
    double syncOffsetMs    = 0.0;
};

struct RhythmParams {
    double      minCps = 10.0;
    double      maxCps = 14.0;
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
        double rampMs;
        double holdMs;

        double EndMs() const;
        double Level(double timeMs) const;
    };

    struct CombatEvents {
        bool targetHurt    = false;
        bool selfHurt      = false;
        bool reachedPlayer = false;
    };

    CombatEvents TrackCombat(const CombatView& combat, double nowMs);
    void         ExpireWindows(double nowMs);
    bool         TryStart(const SpikeConfig& c, double nowMs, std::mt19937& rng);
    void         PickRandomDue(const SpikeConfig& c, std::mt19937& rng);
    void         ScheduleSync(const SpikeConfig& c, double hurtAtMs, double nowMs, double latencyMs);
    void         Clear();

    std::optional<Burst> burst_;
    double               lastBurstEndMs_ = -1e9;
    double               syncStartMs_    = -1.0;
    double               syncEndMs_      = -1.0;
    double               lastObserveMs_  = -1.0;
    double               eligibleMs_     = 0.0;
    double               randomDueMs_    = -1.0;
    bool                 onPlayer_       = false;
    double               leftPlayerAtMs_ = -1e9;
    bool                 synced_         = false;
    int                  targetId_       = -1;
    uint32_t             targetHurts_    = 0;
    uint32_t             selfHurts_      = 0;
    double               lastClickMs_    = -1e9;
    double               burstTopCps_    = 0.0;
};
