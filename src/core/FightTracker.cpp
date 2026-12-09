#include "core/FightTracker.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
    constexpr double kDefaultLatencyMs = 100.0;
    constexpr size_t kMaxSamples       = 15;
    constexpr size_t kMinSamples       = 3;
    constexpr double kMinSampleMs      = 15.0;
    constexpr double kMaxSampleMs      = 500.0;
    constexpr double kPingChangeMs     = 1.0;
    constexpr double kFreshTargetMs    = 600.0;
    constexpr double kEngagedMs        = 700.0;
    constexpr double kComboGapMs       = 1500.0;
    constexpr int    kNoTarget         = -1;
}

FightTracker::FightTracker() { Reset(); }

LatencyOrigin FightTracker::Origin() const {
    const bool measured  = samples_.size() >= kMinSamples;
    const bool pingKnown = pingMs_ > 0.0;
    switch (source_) {
    case LatencySource::Hits: return measured ? LatencyOrigin::Hits : LatencyOrigin::Default;
    case LatencySource::Ping:
        if (pingKnown) return LatencyOrigin::Ping;
        return measured ? LatencyOrigin::Hits : LatencyOrigin::Default;
    case LatencySource::Auto: break;
    }
    if (measured) return LatencyOrigin::Hits;
    return pingKnown ? LatencyOrigin::Ping : LatencyOrigin::Default;
}

double FightTracker::LatencyMs() const {
    switch (Origin()) {
    case LatencyOrigin::Ping:    return pingMs_;
    case LatencyOrigin::Hits:    return HitLatencyMs();
    case LatencyOrigin::Default: break;
    }
    return kDefaultLatencyMs;
}

double FightTracker::HitLatencyMs() const {
    if (samples_.empty()) return kDefaultLatencyMs;
    std::vector<double> sorted(samples_.begin(), samples_.end());
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() / 2), sorted.end());
    return sorted[sorted.size() / 2];
}

void FightTracker::Reset() {
    stats_     = FightStats{};
    lastHitMs_ = -1e9;
    Publish();
}

void FightTracker::AddLatencySample(double ms) {
    if (ms < kMinSampleMs || ms > kMaxSampleMs) return;
    samples_.push_back(ms);
    while (samples_.size() > kMaxSamples) samples_.pop_front();
}

void FightTracker::Publish() {
    stats_.latencyMs     = LatencyMs();
    stats_.latencyOrigin = Origin();
    state::SetFightStats(stats_);
}

void FightTracker::Observe(const CombatView& combat, double nowMs, LatencySource source) {
    if (state::fightStatsReset.exchange(false)) Reset();

    const double ping    = std::min(combat.pingMs, kMaxSampleMs);
    bool         changed = source != source_ || std::abs(ping - pingMs_) >= kPingChangeMs;
    source_              = source;
    if (changed) pingMs_ = ping;

    const bool targetChanged = synced_ && combat.targetId != targetId_;
    const bool sameTarget    = synced_ && !targetChanged && combat.targetId != kNoTarget;
    const bool newTargetHurt = sameTarget && combat.targetHurts != targetHurts_;
    const bool newSelfHurt   = synced_ && combat.selfHurts != selfHurts_;
    synced_                  = true;
    targetId_                = combat.targetId;
    targetHurts_             = combat.targetHurts;
    selfHurts_               = combat.selfHurts;

    if (targetChanged || newSelfHurt) {
        changed      = changed || stats_.combo != 0;
        stats_.combo = 0;
        if (targetChanged) freshClickMs_ = -1.0;
    }

    if (newTargetHurt) {
        const double hurtAt = combat.targetHurtAtMs;
        if (freshClickMs_ >= 0.0) {
            AddLatencySample(hurtAt - freshClickMs_);
            freshClickMs_ = -1.0;
        }
        if (nowMs - lastClickOnTargetMs_ < kEngagedMs) {
            ++stats_.hits;
            if (hurtAt - lastHitMs_ < kComboGapMs) {
                stats_.hitGapTotalMs += hurtAt - lastHitMs_;
                ++stats_.hitGaps;
            }
            lastHitMs_ = hurtAt;
            ++stats_.combo;
            stats_.bestCombo = std::max(stats_.bestCombo, stats_.combo);
        }
        lastTargetHurtMs_ = hurtAt;
        changed           = true;
    }

    if (freshClickMs_ >= 0.0 && nowMs - freshClickMs_ > kFreshTargetMs) freshClickMs_ = -1.0;
    if (changed) Publish();
}

void FightTracker::OnClick(const CombatView& combat, double nowMs) {
    if (!combat.onPlayer) return;
    ++stats_.clicksOnTarget;
    lastClickOnTargetMs_ = nowMs;
    if (freshClickMs_ < 0.0 && nowMs - lastTargetHurtMs_ > kFreshTargetMs) freshClickMs_ = nowMs;
    Publish();
}
