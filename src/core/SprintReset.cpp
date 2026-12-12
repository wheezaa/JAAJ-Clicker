#include "core/SprintReset.h"

#include "core/GameLink.h"

namespace {
    constexpr double kLongestTapMs = 300.0;
    constexpr double kPercent      = 100.0;
}

void SprintReset::Observe(const Settings& s, const GameView& view, bool fighting, double latencyMs, std::mt19937& rng) {
    const CombatView& combat = view.combat;
    if (!hurts_.Update(combat).targetHurt || !s.sprintReset || !fighting) return;
    if (std::uniform_real_distribution<double>(0.0, kPercent)(rng) >= s.tapChance) return;

    const bool      autoLength = s.tapDuration <= 0.0f;
    const TapWindow tap =
        PlanTap(combat.targetHurtAtMs, s.tapDelay, autoLength ? kLongestTapMs : s.tapDuration, latencyMs);
    gamelink::RequestTap(tap.fromMs, tap.untilMs, autoLength ? s.tapRange : 0.0);
}
