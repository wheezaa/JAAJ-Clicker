#pragma once
#include <cstdint>
#include <deque>

#include "core/Combat.h"
#include "core/State.h"

class FightTracker {
public:
    FightTracker();

    double LatencyMs() const;
    void   Observe(const CombatView& combat, double nowMs);
    void   OnClick(const CombatView& combat, double nowMs);

private:
    LatencyOrigin Origin() const;
    double        HitLatencyMs() const;
    void          Reset();
    void          AddLatencySample(double ms);
    void          Publish();

    FightStats         stats_;
    std::deque<double> samples_;
    HurtWatch          hurts_;
    double             lastClickOnTargetMs_ = -1e9;
    double             lastHitMs_           = -1e9;
    double             lastTargetHurtMs_    = -1e9;
    double             freshClickMs_        = -1.0;
    double             pingMs_              = 0.0;
};
