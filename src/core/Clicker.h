#pragma once
#include <deque>
#include <optional>
#include <random>
#include <stop_token>
#include <thread>

#include "core/Rhythm.h"
#include "core/State.h"
#include "core/Target.h"

enum class MouseButton { Left, Right };

class Clicker {
public:
    explicit Clicker(MouseButton button) : button_(button) {}

    void Start();
    void Stop();

private:
    class Loop;

    void                        Run(const std::stop_token& stop);
    bool                        IsLeft() const { return button_ == MouseButton::Left; }
    bool                        IsHeld() const;
    bool                        IsTesting() const;
    bool                        ShouldClick(const Settings& s, const GameView& view) const;
    bool                        HoldsForBlock(const Settings& s, const GameView& view) const;
    std::optional<RhythmParams> PlanClicks(const Settings& s, const GameView& view, bool testing) const;
    void                        PublishMeasuredCps(std::deque<double>& clicks) const;

    MouseButton  button_;
    std::jthread thread_;
};
