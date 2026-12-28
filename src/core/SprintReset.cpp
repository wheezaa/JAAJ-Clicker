#include "core/SprintReset.h"

#include "core/GameLink.h"

void SprintReset::Observe(const Settings& s, const GameView& view, bool fighting, double latencyMs) {
    const CombatView& combat = view.combat;
    if (!hurts_.Update(combat).targetHurt || !s.sprintReset || !fighting) return;
    const TapWindow tap = PlanTap(combat.targetHurtAtMs, latencyMs);
    gamelink::RequestTap(tap.fromMs, tap.untilMs);
}
