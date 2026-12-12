#pragma once
#include <cstdint>

#include "core/GameLinkChannel.h"

inline constexpr double kVulnerableAfterMs = 500.0;

struct CombatView {
    bool     onPlayer       = false;
    int      targetId       = gamelink::kNoTarget;
    uint32_t targetHurts    = 0;
    double   targetHurtAtMs = 0.0;
    uint32_t selfHurts      = 0;
    double   selfHurtAtMs   = 0.0;
    double   pingMs         = 0.0;
};

struct HurtEvents {
    bool targetHurt    = false;
    bool selfHurt      = false;
    bool targetChanged = false;
};

class HurtWatch {
public:
    HurtEvents Update(const CombatView& combat) {
        HurtEvents events;
        events.targetChanged = synced_ && combat.targetId != targetId_;
        events.targetHurt    = synced_ && !events.targetChanged && combat.targetId != gamelink::kNoTarget &&
                            combat.targetHurts != targetHurts_;
        events.selfHurt = synced_ && combat.selfHurts != selfHurts_;
        synced_         = true;
        targetId_       = combat.targetId;
        targetHurts_    = combat.targetHurts;
        selfHurts_      = combat.selfHurts;
        return events;
    }

private:
    bool     synced_      = false;
    int      targetId_    = gamelink::kNoTarget;
    uint32_t targetHurts_ = 0;
    uint32_t selfHurts_   = 0;
};
