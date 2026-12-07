#include "core/Clicker.h"

#include <algorithm>
#include <deque>

#include "core/FightTracker.h"
#include "core/Items.h"
#include "core/Jitter.h"
#include "core/Simulation.h"
#include "core/Target.h"
#include "core/Timer.h"
#include "platform/Platform.h"

namespace {
    constexpr double kIdlePollMs    = 2.0;
    constexpr double kSliceMs       = 5.0;
    constexpr double kResumeGraceMs = 250.0;
    constexpr double kCpsWindowMs   = 1000.0;
}

void Clicker::Start() {
    thread_ = std::jthread([this](std::stop_token stop) { Run(stop); });
}

void Clicker::Stop() {
    if (!thread_.joinable()) return;
    thread_.request_stop();
    thread_.join();
}

bool Clicker::IsHeld() const {
    if (!(IsLeft() ? state::leftHeld : state::rightHeld)) return false;
    return platform::PhysicalButtonDown(IsLeft());
}

bool Clicker::IsTesting() const {
    return state::testing == (IsLeft() ? TestTarget::Left : TestTarget::Right) && IsHeld();
}

bool Clicker::ShouldClick(const Settings& s, const GameView& view) const {
    if (!IsHeld()) return false;

    if (IsLeft()) {
        if (!s.leftEnabled) return false;
        if (!view.inGame) return s.inventory && view.inContainer;
        return s.leftItemMask == 0 || items::Allows(items::kLeftCategories, s.leftItemMask, view.heldItemId);
    }

    if (!s.rightEnabled || !view.inGame || items::IsSingleUse(view.heldItemId)) return false;
    return s.rightItemMask == 0 || items::Allows(items::kRightCategories, s.rightItemMask, view.heldItemId);
}

bool Clicker::HoldsForBlock(const Settings& s, const GameView& view) const {
    return IsLeft() && s.allowBreakingBlocks && view.lookingAtBlock;
}

std::optional<RhythmParams> Clicker::PlanClicks(const Settings& s, const GameView& view, bool testing) const {
    if (testing) return ColumnParams(s, IsLeft());
    if (!ShouldClick(s, view)) return std::nullopt;

    if (IsLeft() && !view.inGame) return RangeParams(s.inventoryMinCps, s.inventoryMaxCps);
    if (!IsLeft() && items::IsFishingRod(view.heldItemId)) return RangeParams(s.rodMinCps, s.rodMaxCps);
    return ColumnParams(s, IsLeft());
}

void Clicker::PublishMeasuredCps(std::deque<double>& clicks) const {
    const double now = NowMs();
    while (!clicks.empty() && now - clicks.front() > kCpsWindowMs) clicks.pop_front();

    float cps = 0.0f;
    if (clicks.size() >= 2 && clicks.back() > clicks.front())
        cps = static_cast<float>((clicks.size() - 1) * 1000.0 / (clicks.back() - clicks.front()));
    (IsLeft() ? state::leftMeasuredCps : state::rightMeasuredCps) = cps;
}

void Clicker::Run(std::stop_token stop) {
    platform::PrioritizeCurrentThread();

    PreciseTimer                  timer;
    std::mt19937                  rng{std::random_device{}()};
    Rhythm                        rhythm;
    Jitter                        jitter;
    std::optional<FightTracker>   tracker;
    std::optional<FightSimulator> simulator;
    std::deque<double>            recentClicks;
    bool                          clicking  = false;
    bool                          holding   = false;
    bool                          gapSpike  = false;
    double                        next      = 0.0;
    double                        stoppedAt = -1e9;
    if (IsLeft()) tracker.emplace();

    while (state::running && !stop.stop_requested()) {
        PublishMeasuredCps(recentClicks);
        const Settings s       = state::GetSettings();
        const bool     testing = IsTesting();
        const double   latency = tracker ? tracker->LatencyMs() : 0.0;
        if (!testing) simulator.reset();
        else if (!simulator) simulator.emplace(latency, rng());

        const platform::GameWindow game   = testing ? platform::GameWindow{} : GetMinecraftWindow();
        const GameView             view   = game ? ObserveGame(game) : GameView{};
        CombatView                 combat = view.combat;
        if (simulator) simulator->Update(NowMs(), combat);
        else if (tracker) tracker->Observe(combat, NowMs());

        const std::optional<RhythmParams> plan = (testing || game) ? PlanClicks(s, view, testing) : std::nullopt;
        rhythm.Observe(plan ? *plan : ColumnParams(s, IsLeft()), combat, NowMs(), latency, plan.has_value(), rng);

        if (!plan) {
            holding = false;
            if (clicking) {
                clicking  = false;
                stoppedAt = NowMs();
                jitter.Reset();
            }
            timer.SleepMs(kIdlePollMs);
            continue;
        }

        if (!testing && HoldsForBlock(s, view)) {
            if (clicking) {
                clicking = false;
                jitter.Reset();
            }
            if (!holding) {
                platform::PostClick(game, IsLeft(), true);
                holding = true;
            }
            stoppedAt = NowMs();
            timer.SleepMs(kIdlePollMs);
            continue;
        }
        holding = false;

        if (!clicking) {
            clicking = true;
            const double now = NowMs();
            if (now - stoppedAt < kResumeGraceMs) {
                next = std::max(next, now);
            } else {
                const Beat first = rhythm.Next(*plan, now, rng);
                next     = now + first.intervalMs;
                gapSpike = first.spike;
            }
            continue;
        }

        const double now = NowMs();
        next = std::max(now, rhythm.PullForward(next));
        if (now < next) {
            timer.SleepUntil(std::min(next, now + kSliceMs));
            continue;
        }

        if (!testing && IsLeft() && s.jitter && view.inGame)
            jitter.Step(s.jitterStrength, rng);

        const Beat   beat = rhythm.Next(*plan, next, rng);
        const double hold = beat.intervalMs * rhythm.HoldRatio(rng);
        if (!testing) platform::PostClick(game, IsLeft(), true);
        const double pressedAt = NowMs();
        recentClicks.push_back(pressedAt);
        state::RecordClick(IsLeft(), {pressedAt, gapSpike});
        if (simulator) {
            if (simulator->OnClick(pressedAt) && IsLeft()) state::RecordHit(pressedAt);
        } else if (tracker) {
            tracker->OnClick(combat, pressedAt);
        }
        gapSpike = beat.spike;
        timer.SleepUntil(next + hold);
        if (!testing) platform::PostClick(game, IsLeft(), false);

        next += beat.intervalMs;
        if (next < NowMs()) next = NowMs();
    }
}
