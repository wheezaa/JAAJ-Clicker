#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

enum class SpikeHeight : int { AboveMax, Target };
enum class LatencySource : int { Auto, Ping, Hits };
enum class LatencyOrigin : int { Default, Ping, Hits };
enum class TapMode : int { WTap, STap, BlockHit };

struct Settings {
    bool          leftEnabled         = true;
    float         leftMinCps          = 10.0f;
    float         leftMaxCps          = 14.0f;
    bool          leftSpikes          = false;
    SpikeHeight   spikeHeight         = SpikeHeight::AboveMax;
    float         spikeMinBoost       = 3.0f;
    float         spikeMaxBoost       = 6.0f;
    float         spikeMinTarget      = 16.0f;
    float         spikeMaxTarget      = 19.0f;
    float         spikeMinDuration    = 200.0f;
    float         spikeMaxDuration    = 400.0f;
    float         spikeRamp           = 0.0f;
    float         spikeMinEvery       = 1.0f;
    float         spikeMaxEvery       = 3.0f;
    float         spikeCooldown       = 400.0f;
    bool          spikeRandom         = true;
    bool          spikesOnPlayers     = true;
    bool          spikeOpener         = true;
    bool          spikeHitSync        = true;
    bool          spikeCounter        = true;
    float         spikeSyncOffset     = 0.0f;
    bool          jitter              = false;
    float         jitterStrength      = 2.0f;
    bool          inventory           = false;
    float         inventoryMinCps     = 8.0f;
    float         inventoryMaxCps     = 10.0f;
    bool          allowBreakingBlocks = false;
    LatencySource latencySource       = LatencySource::Auto;
    bool          sprintReset         = false;
    TapMode       tapMode             = TapMode::WTap;
    float         tapDelay            = 0.0f;
    float         tapDuration         = 0.0f;
    float         tapChance           = 100.0f;
    float         tapRange            = 2.8f;
    bool          jumpReset           = false;
    float         jumpChance          = 100.0f;
    uint8_t       leftItemMask        = 0;

    bool    rightEnabled  = false;
    float   rightMinCps   = 14.0f;
    float   rightMaxCps   = 18.0f;
    float   rodMinCps     = 3.0f;
    float   rodMaxCps     = 4.0f;
    uint8_t rightItemMask = 0;

    bool operator==(const Settings&) const = default;
};

namespace limits {
    constexpr float kMinCps         = 1.0f;
    constexpr float kMaxCps         = 30.0f;
    constexpr float kMinJitter      = 1.0f;
    constexpr float kMaxJitter      = 10.0f;
    constexpr float kMinBoost       = 1.0f;
    constexpr float kMaxBoost       = 10.0f;
    constexpr float kMinDuration    = 50.0f;
    constexpr float kMaxDuration    = 1000.0f;
    constexpr float kMinRamp        = 0.0f;
    constexpr float kMaxRamp        = 300.0f;
    constexpr float kMinEvery       = 0.5f;
    constexpr float kMaxEvery       = 10.0f;
    constexpr float kMinCooldown    = 0.0f;
    constexpr float kMaxCooldown    = 3000.0f;
    constexpr float kMinSyncOffset  = -100.0f;
    constexpr float kMaxSyncOffset  = 100.0f;
    constexpr float kMinTapDelay    = 0.0f;
    constexpr float kMaxTapDelay    = 150.0f;
    constexpr float kMinTapDuration = 0.0f;
    constexpr float kMaxTapDuration = 300.0f;
    constexpr float kMinTapChance   = 1.0f;
    constexpr float kMaxTapChance   = 100.0f;
    constexpr float kMinTapRange    = 2.0f;
    constexpr float kMaxTapRange    = 3.5f;
    constexpr float kValueStep      = 0.1f;

    inline float Snap(float value, float lo, float hi) {
        return std::clamp(std::round(value / kValueStep) * kValueStep, lo, hi);
    }
}

enum class BindTarget : int { None, Left, Right, Profile };
enum class TestTarget : int { None, Left, Right };
enum class Language : int { English, French };

struct ClickMark {
    double timeMs;
    bool   spike;
};

struct FightStats {
    int           hits           = 0;
    int           clicksOnTarget = 0;
    double        hitGapTotalMs  = 0.0;
    int           hitGaps        = 0;
    int           combo          = 0;
    int           bestCombo      = 0;
    double        latencyMs      = 0.0;
    LatencyOrigin latencyOrigin  = LatencyOrigin::Default;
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
    extern std::atomic<bool>       autoSave;
    extern std::atomic<bool>       checkUpdates;
}
