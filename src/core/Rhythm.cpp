#include "core/Rhythm.h"

#include <algorithm>

namespace {
    constexpr double kHoldRatio         = 0.42;
    constexpr double kHoldSpread        = 0.05;
    constexpr double kMinHoldRatio      = 0.25;
    constexpr double kMaxHoldRatio      = 0.60;
    constexpr double kVulnerableAfterMs = 500.0;
    constexpr double kSyncLeadMs        = 40.0;
    constexpr double kSyncTailMs        = 160.0;
    constexpr double kSyncMinCps        = 20.0;
    constexpr double kOpenerRearmMs     = 500.0;
    constexpr double kMaxObserveStepMs  = 100.0;
    constexpr int    kNoTarget          = -1;

    double Uniform(double lo, double hi, std::mt19937& rng) {
        return std::uniform_real_distribution<double>(lo, std::max(lo, hi))(rng);
    }

    double Shortest() { return 1000.0 / limits::kMaxCps; }
}

RhythmParams RangeParams(float minCps, float maxCps) {
    RhythmParams p;
    p.minCps = std::min(minCps, maxCps);
    p.maxCps = std::max(minCps, maxCps);
    return p;
}

RhythmParams ColumnParams(const Settings& s, bool left) {
    if (!left) return RangeParams(s.rightMinCps, s.rightMaxCps);

    RhythmParams p = RangeParams(s.leftMinCps, s.leftMaxCps);
    SpikeConfig& c = p.spikes;
    c.enabled      = s.leftSpikes;
    if (s.spikeHeight == SpikeHeight::AboveMax) {
        c.minCps = p.maxCps + std::min(s.spikeMinBoost, s.spikeMaxBoost);
        c.maxCps = p.maxCps + std::max(s.spikeMinBoost, s.spikeMaxBoost);
    } else {
        c.minCps = std::min(s.spikeMinTarget, s.spikeMaxTarget);
        c.maxCps = std::max(s.spikeMinTarget, s.spikeMaxTarget);
    }
    c.minCps          = std::min(c.minCps, static_cast<double>(limits::kMaxCps));
    c.maxCps          = std::min(c.maxCps, static_cast<double>(limits::kMaxCps));
    c.minHoldMs       = std::min(s.spikeMinDuration, s.spikeMaxDuration);
    c.maxHoldMs       = std::max(s.spikeMinDuration, s.spikeMaxDuration);
    c.rampMs          = s.spikeRamp;
    c.minEveryMs      = std::min(s.spikeMinEvery, s.spikeMaxEvery) * 1000.0;
    c.maxEveryMs      = std::max(s.spikeMinEvery, s.spikeMaxEvery) * 1000.0;
    c.cooldownMs      = s.spikeCooldown;
    c.random          = s.spikeRandom;
    c.randomOnPlayers = s.spikesOnPlayers;
    c.opener          = s.spikeOpener;
    c.hitSync         = s.spikeHitSync;
    c.counter         = s.spikeCounter;
    c.syncOffsetMs    = s.spikeSyncOffset;
    return p;
}

double Rhythm::Burst::EndMs() const { return startMs + 2.0 * rampMs + holdMs; }

double Rhythm::Burst::Level(double timeMs) const {
    const double t = timeMs - startMs;
    if (t < 0.0 || timeMs > EndMs()) return 0.0;
    if (rampMs <= 0.0) return 1.0;
    if (t < rampMs) return t / rampMs;
    if (t <= rampMs + holdMs) return 1.0;
    return 1.0 - (t - rampMs - holdMs) / rampMs;
}

void Rhythm::Clear() {
    burst_.reset();
    syncStartMs_ = -1.0;
    syncEndMs_   = -1.0;
}

void Rhythm::PickRandomDue(const SpikeConfig& c, std::mt19937& rng) {
    eligibleMs_  = 0.0;
    randomDueMs_ = Uniform(c.minEveryMs, c.maxEveryMs, rng);
}

bool Rhythm::TryStart(const SpikeConfig& c, double nowMs, std::mt19937& rng) {
    if (burst_ && nowMs <= burst_->EndMs()) return false;
    if (nowMs < lastBurstEndMs_ + c.cooldownMs) return false;

    burst_          = Burst{nowMs, c.rampMs, Uniform(c.minHoldMs, c.maxHoldMs, rng)};
    lastBurstEndMs_ = burst_->EndMs();
    PickRandomDue(c, rng);
    return true;
}

void Rhythm::ScheduleSync(const SpikeConfig& c, double hurtAtMs, double nowMs, double latencyMs) {
    const double opensAt = hurtAtMs + kVulnerableAfterMs - latencyMs + c.syncOffsetMs;
    if (opensAt + kSyncTailMs < nowMs) return;
    syncStartMs_ = opensAt - kSyncLeadMs;
    syncEndMs_   = opensAt + kSyncTailMs;
}

Rhythm::CombatEvents Rhythm::TrackCombat(const CombatView& combat, double nowMs) {
    CombatEvents events;
    const bool   sameTarget = synced_ && combat.targetId == targetId_ && combat.targetId != kNoTarget;
    events.targetHurt       = sameTarget && combat.targetHurts != targetHurts_;
    events.selfHurt         = synced_ && combat.selfHurts != selfHurts_;
    synced_                 = true;
    targetId_               = combat.targetId;
    targetHurts_            = combat.targetHurts;
    selfHurts_              = combat.selfHurts;

    events.reachedPlayer = combat.onPlayer && !onPlayer_ && nowMs - leftPlayerAtMs_ >= kOpenerRearmMs;
    if (!combat.onPlayer && onPlayer_) leftPlayerAtMs_ = nowMs;
    onPlayer_ = combat.onPlayer;
    return events;
}

void Rhythm::ExpireWindows(double nowMs) {
    if (burst_ && nowMs > burst_->EndMs()) burst_.reset();
    if (syncEndMs_ >= 0.0 && nowMs > syncEndMs_) {
        syncStartMs_ = -1.0;
        syncEndMs_   = -1.0;
    }
}

void Rhythm::Observe(const RhythmParams& p, const CombatView& combat, double nowMs, double latencyMs, bool active,
                     std::mt19937& rng) {
    const SpikeConfig& c  = p.spikes;
    const double       dt = lastObserveMs_ < 0.0 ? 0.0 : std::clamp(nowMs - lastObserveMs_, 0.0, kMaxObserveStepMs);
    lastObserveMs_        = nowMs;

    const CombatEvents events = TrackCombat(combat, nowMs);
    if (!c.enabled || !active) {
        Clear();
        return;
    }
    burstTopCps_ = c.maxCps;
    ExpireWindows(nowMs);

    if (events.targetHurt && c.hitSync) ScheduleSync(c, combat.targetHurtAtMs, nowMs, latencyMs);
    if (events.selfHurt && c.counter) TryStart(c, nowMs, rng);
    if (events.reachedPlayer && c.opener) TryStart(c, nowMs, rng);

    if (c.random && (combat.onPlayer || !c.randomOnPlayers)) {
        if (randomDueMs_ < 0.0) PickRandomDue(c, rng);
        eligibleMs_ += dt;
        if (eligibleMs_ >= randomDueMs_) TryStart(c, nowMs, rng);
    }
}

double Rhythm::PullForward(double nextMs) const {
    double pulled = nextMs;
    if (syncStartMs_ >= 0.0 && syncStartMs_ > lastClickMs_)
        pulled = std::min(pulled, std::max(syncStartMs_, lastClickMs_ + Shortest()));
    if (burst_ && burst_->rampMs <= 0.0 && burst_->startMs > lastClickMs_) {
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

    if (c.enabled) {
        const bool inSync = syncStartMs_ >= 0.0 && nowMs >= syncStartMs_ - 1.0 && nowMs <= syncEndMs_;
        double     level  = 0.0;
        if (inSync)
            level = 1.0;
        else if (burst_)
            level = burst_->Level(nowMs);
        if (level > 0.0) {
            double top = Uniform(c.minCps, c.maxCps, rng);
            if (inSync) top = std::max(top, kSyncMinCps);
            top = std::max(top, cps);
            cps += (top - cps) * level;
            spike = true;
        }
    }

    double interval = std::clamp(1000.0 / cps, Shortest(), 1000.0 / minCps);
    if (c.enabled && syncStartMs_ > nowMs && syncStartMs_ < nowMs + interval)
        interval = std::max(syncStartMs_ - nowMs, Shortest());
    lastClickMs_ = nowMs;
    return {interval, spike};
}

double Rhythm::HoldRatio(std::mt19937& rng) {
    return std::clamp(std::normal_distribution<double>(kHoldRatio, kHoldSpread)(rng), kMinHoldRatio, kMaxHoldRatio);
}
