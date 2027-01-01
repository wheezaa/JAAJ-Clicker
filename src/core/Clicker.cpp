#include "core/Clicker.h"

#include <algorithm>
#include <deque>

#include "core/FightTracker.h"
#include "core/GameLink.h"
#include "core/Items.h"
#include "core/Jitter.h"
#include "core/Simulation.h"
#include "core/SprintReset.h"
#include "core/Target.h"
#include "core/Timer.h"
#include "platform/Platform.h"

namespace {
    constexpr double kIdlePollMs         = 2.0;
    constexpr double kSliceMs            = 5.0;
    constexpr double kResumeGraceMs      = 250.0;
    constexpr double kCpsWindowMs        = 1000.0;
    constexpr float  kRodCps             = 4.0f;
    constexpr float  kGameTicksPerSecond = 20.0f;

    bool IsLimited(const Settings& s) { return s.cpsLimit < limits::kMaxCps; }
}

void Clicker::Start() {
    thread_ = std::jthread([this](const std::stop_token& stop) { Run(stop); });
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
        if (!view.inGame) return s.inventory && view.inContainer && platform::ShiftDown();
        return s.leftItemMask == 0 || items::Allows(items::kLeftCategories, s.leftItemMask, view.heldItemId);
    }

    if (!s.rightEnabled || !view.inGame || items::IsSingleUse(view.heldItemId)) return false;
    return s.rightItemMask == 0 || items::Allows(items::kRightCategories, s.rightItemMask, view.heldItemId);
}

bool Clicker::HoldsForBlock(const Settings& s, const GameView& view) const {
    return IsLeft() && s.leftEnabled && s.allowBreakingBlocks && view.lookingAtBlock && IsHeld();
}

std::optional<RhythmParams> Clicker::PlanClicks(const Settings& s, const GameView& view, bool testing) const {
    if (testing) return ColumnParams(s, IsLeft());
    if (!ShouldClick(s, view)) return std::nullopt;

    if (IsLeft() && !view.inGame)
        return RangeParams(std::min(s.leftMinCps, s.cpsLimit), std::min(s.leftMaxCps, s.cpsLimit));
    if (!IsLeft() && items::IsFishingRod(view.heldItemId)) return RangeParams(kRodCps, kRodCps);
    return ColumnParams(s, IsLeft());
}

void Clicker::PublishMeasuredCps(std::deque<double>& clicks) const {
    const double now = NowMs();
    while (!clicks.empty() && now - clicks.front() > kCpsWindowMs) clicks.pop_front();

    float cps = 0.0f;
    if (clicks.size() >= 2 && clicks.back() > clicks.front())
        cps = static_cast<float>(static_cast<double>(clicks.size() - 1) * 1000.0 / (clicks.back() - clicks.front()));
    (IsLeft() ? state::leftMeasuredCps : state::rightMeasuredCps) = cps;
}

class Clicker::Loop {
public:
    explicit Loop(const Clicker& clicker) : clicker_(clicker) {
        if (clicker_.IsLeft()) {
            tracker_.emplace();
            sprintReset_.emplace();
        }
    }

    void Tick();

private:
    struct Frame {
        Settings                    settings;
        bool                        testing = false;
        platform::GameWindow        game;
        GameView                    view;
        CombatView                  combat;
        std::optional<RhythmParams> plan;
    };

    Frame Observe();
    void  Idle();
    void  StopClicking();
    void  HoldForBlock(const Frame& frame);
    void  TrackPhysicalPress(bool inGame);
    void  Resume(const RhythmParams& plan);
    void  Click(const Frame& frame);
    bool  TooSoon(const Settings& s) const;

    const Clicker&                clicker_;
    PreciseTimer                  timer_;
    std::mt19937                  rng_{std::random_device{}()};
    Rhythm                        rhythm_;
    Jitter                        jitter_;
    std::optional<FightTracker>   tracker_;
    std::optional<SprintReset>    sprintReset_;
    std::optional<FightSimulator> simulator_;
    std::deque<double>            recentClicks_;
    bool                          clicking_  = false;
    bool                          gameDown_  = false;
    bool                          gapSpike_  = false;
    double                        next_      = 0.0;
    double                        stoppedAt_ = -1e9;
    bool                          released_  = true;
    double                        pressedAt_ = -1e9;
};

Clicker::Loop::Frame Clicker::Loop::Observe() {
    clicker_.PublishMeasuredCps(recentClicks_);
    Frame frame;
    frame.settings       = state::GetSettings();
    frame.testing        = clicker_.IsTesting();
    const double latency = tracker_ ? tracker_->LatencyMs() : 0.0;
    if (!frame.testing)
        simulator_.reset();
    else if (!simulator_)
        simulator_.emplace(latency);

    if (!frame.testing) frame.game = platform::ForegroundGame();
    if (frame.game) frame.view = ObserveGame(frame.game);
    frame.combat = frame.view.combat;
    if (simulator_)
        simulator_->Update(NowMs(), frame.combat);
    else if (tracker_)
        tracker_->Observe(frame.combat, NowMs());

    if (frame.testing || frame.game) frame.plan = clicker_.PlanClicks(frame.settings, frame.view, frame.testing);
    const RhythmParams params = frame.plan ? *frame.plan : ColumnParams(frame.settings, clicker_.IsLeft());
    rhythm_.Observe(params, frame.combat, NowMs(), latency, frame.plan.has_value(), rng_);
    if (sprintReset_) {
        const bool fighting = frame.plan.has_value() && !frame.testing && frame.view.live && frame.view.inGame;
        sprintReset_->Observe(frame.settings, frame.view, fighting, latency);
        gamelink::ArmJumpReset(fighting && frame.settings.jumpReset);
        gamelink::ArmStrikeBack(fighting && frame.settings.hitReset && frame.settings.cpsLimit >= kGameTicksPerSecond);
    }
    return frame;
}

void Clicker::Loop::Tick() {
    const Frame frame = Observe();
    TrackPhysicalPress(frame.view.inGame);
    if (!frame.testing && clicker_.HoldsForBlock(frame.settings, frame.view)) {
        HoldForBlock(frame);
        return;
    }
    if (!frame.plan) {
        Idle();
        return;
    }
    if (!clicking_) {
        Resume(*frame.plan);
        return;
    }

    const double now = NowMs();
    next_            = std::max(now, rhythm_.PullForward(next_));
    if (TooSoon(frame.settings)) next_ = std::max(next_, pressedAt_ + 1000.0 / frame.settings.cpsLimit);
    if (now < next_) {
        timer_.SleepUntil(std::min(next_, now + kSliceMs));
        return;
    }
    Click(frame);
}

bool Clicker::Loop::TooSoon(const Settings& s) const {
    return clicker_.IsLeft() && IsLimited(s) && NowMs() < pressedAt_ + 1000.0 / s.cpsLimit;
}

void Clicker::Loop::Idle() {
    if (clicking_) {
        StopClicking();
        stoppedAt_ = NowMs();
    }
    timer_.SleepMs(kIdlePollMs);
}

void Clicker::Loop::StopClicking() {
    clicking_ = false;
    jitter_.Reset();
}

void Clicker::Loop::HoldForBlock(const Frame& frame) {
    if (clicking_) StopClicking();
    if (!gameDown_ && !TooSoon(frame.settings)) {
        platform::PostClick(frame.game, clicker_.IsLeft(), true);
        gameDown_  = true;
        pressedAt_ = NowMs();
    }
    stoppedAt_ = NowMs();
    timer_.SleepMs(kIdlePollMs);
}

void Clicker::Loop::TrackPhysicalPress(bool inGame) {
    const bool held = clicker_.IsHeld();
    if (held && released_) {
        pressedAt_ = NowMs();
        gameDown_  = true;
    }
    released_ = !held;
    if (!inGame) gameDown_ = false;
}

void Clicker::Loop::Resume(const RhythmParams& plan) {
    clicking_        = true;
    const double now = NowMs();
    if (now - stoppedAt_ < kResumeGraceMs) {
        next_ = std::max(next_, now);
        return;
    }
    const Beat first = rhythm_.Next(plan, now, rng_);
    next_            = now + first.intervalMs;
    gapSpike_        = first.spike;
}

void Clicker::Loop::Click(const Frame& frame) {
    const bool      left = clicker_.IsLeft();
    const Settings& s    = frame.settings;
    if (!frame.testing && left && s.jitter && frame.view.inGame) jitter_.Step(s.jitterStrength, rng_);

    const Beat   beat = rhythm_.Next(*frame.plan, next_, rng_);
    const double hold = beat.intervalMs * Rhythm::HoldRatio(rng_);
    if (!frame.testing) platform::PostClick(frame.game, left, true);
    const double pressedAt = NowMs();
    pressedAt_             = pressedAt;
    recentClicks_.push_back(pressedAt);
    state::RecordClick(left, {pressedAt, gapSpike_});
    if (simulator_) {
        if (simulator_->OnClick(pressedAt) && left) state::RecordHit(pressedAt);
    } else if (tracker_) {
        tracker_->OnClick(frame.combat, pressedAt);
    }
    gapSpike_ = beat.spike;
    timer_.SleepUntil(next_ + hold);
    if (!frame.testing) platform::PostClick(frame.game, left, false);
    gameDown_ = false;
    next_     = std::max(next_ + beat.intervalMs, NowMs());
}

void Clicker::Run(const std::stop_token& stop) {
    platform::PrioritizeCurrentThread();
    Loop loop(*this);
    while (state::running && !stop.stop_requested()) loop.Tick();
}
