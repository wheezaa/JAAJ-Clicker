#include "core/SprintReset.h"

#include "core/GameLink.h"
#include "core/Items.h"

namespace {
    constexpr double kLongestTapMs = 300.0;
    constexpr double kPercent      = 100.0;

    gamelink::Tap TapFor(TapMode mode) {
        switch (mode) {
        case TapMode::STap:     return gamelink::Tap::StepBack;
        case TapMode::BlockHit: return gamelink::Tap::Block;
        case TapMode::WTap:     break;
        }
        return gamelink::Tap::ReleaseForward;
    }
}

void SprintReset::Observe(const Settings& s, const GameView& view, bool fighting, std::mt19937& rng) {
    const CombatView& combat = view.combat;
    const bool        hurt   = synced_ && combat.targetId == targetId_ && combat.targetId != gamelink::kNoTarget &&
                      combat.targetHurts != targetHurts_;
    synced_      = true;
    targetId_    = combat.targetId;
    targetHurts_ = combat.targetHurts;

    if (!hurt || !s.sprintReset || !fighting) return;
    if (s.tapMode == TapMode::BlockHit && items::Categorize(view.heldItemId) != items::Category::Swords) return;
    if (std::uniform_real_distribution<double>(0.0, kPercent)(rng) >= s.tapChance) return;

    const double from = combat.targetHurtAtMs + s.tapDelay;
    if (s.tapDuration > 0.0f)
        gamelink::RequestTap(TapFor(s.tapMode), from, from + s.tapDuration, 0.0);
    else
        gamelink::RequestTap(TapFor(s.tapMode), from, from + kLongestTapMs, s.tapRange);
}
