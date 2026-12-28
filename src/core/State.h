#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

enum class LatencyOrigin : int { Default, Ping, Hits };

struct Settings {
    bool    leftEnabled         = true;
    float   leftMinCps          = 10.0f;
    float   leftMaxCps          = 14.0f;
    float   cpsLimit            = 30.0f;
    bool    hitReset            = true;
    bool    leftSpikes          = false;
    float   spikeMinBoost       = 3.0f;
    float   spikeMaxBoost       = 6.0f;
    bool    jitter              = false;
    float   jitterStrength      = 2.0f;
    bool    inventory           = false;
    bool    allowBreakingBlocks = true;
    bool    sprintReset         = false;
    bool    jumpReset           = false;
    uint8_t leftItemMask        = 0;

    bool    rightEnabled  = false;
    float   rightMinCps   = 14.0f;
    float   rightMaxCps   = 18.0f;
    uint8_t rightItemMask = 0;

    bool operator==(const Settings&) const = default;
};

namespace limits {
    constexpr float kMinCps    = 1.0f;
    constexpr float kMaxCps    = 30.0f;
    constexpr float kMinLimit  = 5.0f;
    constexpr float kMinJitter = 1.0f;
    constexpr float kMaxJitter = 10.0f;
    constexpr float kMinBoost  = 1.0f;
    constexpr float kMaxBoost  = 10.0f;
    constexpr float kValueStep = 0.1f;

    inline float Snap(float value, float lo, float hi) {
        return std::clamp(std::round(value / kValueStep) * kValueStep, lo, hi);
    }

    inline float BoostAbove(float maxCps, float targetCps) { return Snap(targetCps - maxCps, kMinBoost, kMaxBoost); }
}

enum class BindTarget : int { None, Left, Right, Profile };
enum class TestTarget : int { None, Left, Right };
enum class Language : int { English, French };

struct ClickMark {
    double timeMs;
    bool   spike;
};

struct FightStats {
    int           hits          = 0;
    double        hitGapTotalMs = 0.0;
    int           hitGaps       = 0;
    int           combo         = 0;
    int           bestCombo     = 0;
    double        latencyMs     = 0.0;
    LatencyOrigin latencyOrigin = LatencyOrigin::Default;
};

namespace state {
    Settings GetSettings();
    void     SetSettings(const Settings& s);
    void     UpdateSettings(const std::function<void(Settings&)>& fn);

    void                   RecordClick(bool left, ClickMark click);
    std::vector<ClickMark> RecentClicks(bool left);
    void                   RecordHit(double timeMs);
    std::vector<double>    RecentHits();

    FightStats GetFightStats();
    void       SetFightStats(const FightStats& stats);

    extern std::atomic<bool>       running;
    extern std::atomic<int>        leftKey;
    extern std::atomic<int>        rightKey;
    extern std::atomic<int>        profileKey;
    extern std::atomic<BindTarget> binding;
    extern std::atomic<BindTarget> bindRejected;
    extern std::atomic<TestTarget> testing;
    extern std::atomic<bool>       leftHeld;
    extern std::atomic<bool>       rightHeld;
    extern std::atomic<float>      leftMeasuredCps;
    extern std::atomic<float>      rightMeasuredCps;
    extern std::atomic<bool>       fightStatsReset;
    extern std::atomic<Language>   language;
    extern std::atomic<bool>       checkUpdates;
    extern std::atomic<bool>       sounds;
}
