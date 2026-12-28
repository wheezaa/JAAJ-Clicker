#include "core/Rhythm.h"

#include <algorithm>

namespace {
    constexpr double kHoldRatio        = 0.42;
    constexpr double kHoldSpread       = 0.05;
    constexpr double kMinHoldRatio     = 0.25;
    constexpr double kMaxHoldRatio     = 0.60;
    constexpr double kSyncLeadMs       = 80.0;
    constexpr double kSyncMinCps       = 20.0;
    constexpr double kOpenerRearmMs    = 500.0;
    constexpr double kMaxObserveStepMs = 100.0;
    constexpr double kMinBurstMs       = 200.0;
    constexpr double kMaxBurstMs       = 400.0;
    constexpr double kMinEveryMs       = 1000.0;
    constexpr double kMaxEveryMs       = 3000.0;
    constexpr double kCooldownMs       = 400.0;

    double Uniform(double lo, double hi, std::mt19937& rng) {
        return std::uniform_real_distribution<double>(lo, std::max(lo, hi))(rng);
    }

    double Shortest(double capCps) { return 1000.0 / capCps; }
}

RhythmParams RangeParams(float minCps, float maxCps) {
    RhythmParams p;
    p.minCps = std::min(minCps, maxCps);
    p.maxCps = std::max(minCps, maxCps);
    return p;
}

RhythmParams ColumnParams(const Settings& s, bool left) {
    if (!left) return RangeParams(s.rightMinCps, s.rightMaxCps);

    RhythmParams p = RangeParams(std::min(s.leftMinCps, s.cpsLimit), std::min(s.leftMaxCps, s.cpsLimit));
    p.capCps       = s.cpsLimit;
    p.hitReset     = s.hitReset;
    p.spikes       = {s.leftSpikes, std::min(p.maxCps + s.spikeMinBoost, p.capCps),
                      std::min(p.maxCps + s.spikeMaxBoost, p.capCps)};
    return p;
}

void Rhythm::Clear() {
    burst_.reset();
    syncStartMs_ = -1.0;
}

void Rhythm::PickRandomDue(std::mt19937& rng) {
    eligibleMs_  = 0.0;
    randomDueMs_ = Uniform(kMinEveryMs, kMaxEveryMs, rng);
}

void Rhythm::TryStart(double nowMs, std::mt19937& rng) {
    if (nowMs < lastBurstEndMs_ + kCooldownMs) return;
    lastBurstEndMs_ = nowMs + Uniform(kMinBurstMs, kMaxBurstMs, rng);
    burst_          = Burst{nowMs, lastBurstEndMs_};
    PickRandomDue(rng);
}

Rhythm::CombatEvents Rhythm::TrackCombat(const CombatView& combat, double nowMs) {
    const HurtEvents hurts = hurts_.Update(combat);
    CombatEvents     events;
    events.targetHurt    = hurts.targetHurt;
    events.targetChanged = hurts.targetChanged;
    events.reachedPlayer = combat.onPlayer && !onPlayer_ && nowMs - leftPlayerAtMs_ >= kOpenerRearmMs;
    if (!combat.onPlayer && onPlayer_) leftPlayerAtMs_ = nowMs;
    onPlayer_ = combat.onPlayer;
    return events;
}

void Rhythm::Observe(const RhythmParams& p, const CombatView& combat, double nowMs, double latencyMs, bool active,
                     std::mt19937& rng) {
    const SpikeConfig& c  = p.spikes;
    const double       dt = lastObserveMs_ < 0.0 ? 0.0 : std::clamp(nowMs - lastObserveMs_, 0.0, kMaxObserveStepMs);
    lastObserveMs_        = nowMs;
    capCps_               = p.capCps;

    const CombatEvents events = TrackCombat(combat, nowMs);
    if (!active || (!c.enabled && !p.hitReset)) {
        Clear();
        return;
    }
    if (burst_ && nowMs > burst_->endMs) burst_.reset();
    if (events.targetChanged || !p.hitReset) syncStartMs_ = -1.0;
    if (events.targetHurt && p.hitReset)
        syncStartMs_ = combat.targetHurtAtMs + kVulnerableAfterMs - latencyMs - kSyncLeadMs;
    if (!c.enabled) {
        burst_.reset();
        return;
    }
    burstTopCps_ = c.maxCps;

    if (events.reachedPlayer) TryStart(nowMs, rng);
    if (!combat.onPlayer) return;
    if (randomDueMs_ < 0.0) PickRandomDue(rng);
    eligibleMs_ += dt;
    if (eligibleMs_ >= randomDueMs_) TryStart(nowMs, rng);
}

double Rhythm::PullForward(double nextMs) const {
    double pulled = nextMs;
    if (syncStartMs_ >= 0.0 && syncStartMs_ > lastClickMs_)
        pulled = std::min(pulled, std::max(syncStartMs_, lastClickMs_ + Shortest(capCps_)));
    if (burst_ && burst_->startMs > lastClickMs_) {
        const double earliest = lastClickMs_ + 1000.0 / std::max(burstTopCps_, 1.0);
        pulled                = std::min(pulled, std::max(earliest, burst_->startMs));
    }
    return pulled;
}

Beat Rhythm::Next(const RhythmParams& p, double nowMs, std::mt19937& rng) {
    const SpikeConfig& c      = p.spikes;
    const double       minCps = std::max(p.minCps, 1.0);
    double             cps    = Uniform(minCps, std::max(p.maxCps, minCps), rng);
    bool               spike  = false;

    const bool inSync = syncStartMs_ >= 0.0 && nowMs >= syncStartMs_ - 1.0;
    if (inSync || (burst_ && nowMs <= burst_->endMs)) {
        if (c.enabled) cps = std::max(cps, Uniform(c.minCps, c.maxCps, rng));
        if (inSync) cps = std::max(cps, std::min(kSyncMinCps, p.capCps));
        spike = true;
    }

    double interval = std::clamp(1000.0 / cps, Shortest(p.capCps), 1000.0 / minCps);
    if (syncStartMs_ > nowMs && syncStartMs_ < nowMs + interval)
        interval = std::max(syncStartMs_ - nowMs, Shortest(p.capCps));
    lastClickMs_ = nowMs;
    return {interval, spike};
}

double Rhythm::HoldRatio(std::mt19937& rng) {
    return std::clamp(std::normal_distribution<double>(kHoldRatio, kHoldSpread)(rng), kMinHoldRatio, kMaxHoldRatio);
}
