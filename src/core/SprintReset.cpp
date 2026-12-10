#include "core/SprintReset.h"

#include "core/GameLink.h"

namespace {
    constexpr double kLongestTapMs = 300.0;
    constexpr double kPercent      = 100.0;
}

void SprintReset::Observe(const Settings& s, const GameView& view, bool fighting, std::mt19937& rng) {
    const CombatView& combat = view.combat;
    if (!hurts_.Update(combat).targetHurt || !s.sprintReset || !fighting) return;
    if (std::uniform_real_distribution<double>(0.0, kPercent)(rng) >= s.tapChance) return;

    const double from = combat.targetHurtAtMs + s.tapDelay;
    if (s.tapDuration > 0.0f)
        gamelink::RequestTap(from, from + s.tapDuration, 0.0);
    else
        gamelink::RequestTap(from, from + kLongestTapMs, s.tapRange);
}
