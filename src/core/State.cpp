#include "core/State.h"

#include <deque>
#include <mutex>

namespace {
    constexpr size_t kTraceSize = 240;

    std::mutex g_mutex;
    Settings   g_settings;

    std::mutex            g_traceMutex;
    std::deque<ClickMark> g_leftTrace;
    std::deque<ClickMark> g_rightTrace;
    std::deque<double>    g_hitTrace;

    std::mutex g_fightMutex;
    FightStats g_fightStats;
}

namespace state {
    std::atomic<bool>       running{true};
    std::atomic<int>        leftKey{0};
    std::atomic<int>        rightKey{0};
    std::atomic<int>        profileKey{0};
    std::atomic<BindTarget> binding{BindTarget::None};
    std::atomic<BindTarget> bindRejected{BindTarget::None};
    std::atomic<TestTarget> testing{TestTarget::None};
    std::atomic<bool>       leftHeld{false};
    std::atomic<bool>       rightHeld{false};
    std::atomic<float>      leftMeasuredCps{0.0f};
    std::atomic<float>      rightMeasuredCps{0.0f};
    std::atomic<bool>       fightStatsReset{false};
    std::atomic<Language>   language{Language::English};
    std::atomic<bool>       autoSave{true};
    std::atomic<bool>       checkUpdates{true};

    Settings GetSettings() {
        const std::lock_guard lock(g_mutex);
        return g_settings;
    }

    void SetSettings(const Settings& s) {
        const std::lock_guard lock(g_mutex);
        g_settings = s;
    }

    void UpdateSettings(const std::function<void(Settings&)>& fn) {
        const std::lock_guard lock(g_mutex);
        fn(g_settings);
    }

    void RecordClick(bool left, ClickMark click) {
        const std::lock_guard  lock(g_traceMutex);
        std::deque<ClickMark>& trace = left ? g_leftTrace : g_rightTrace;
        trace.push_back(click);
        while (trace.size() > kTraceSize) trace.pop_front();
    }

    std::vector<ClickMark> RecentClicks(bool left) {
        const std::lock_guard        lock(g_traceMutex);
        const std::deque<ClickMark>& trace = left ? g_leftTrace : g_rightTrace;
        return {trace.begin(), trace.end()};
    }

    void RecordHit(double timeMs) {
        const std::lock_guard lock(g_traceMutex);
        g_hitTrace.push_back(timeMs);
        while (g_hitTrace.size() > kTraceSize) g_hitTrace.pop_front();
    }

    std::vector<double> RecentHits() {
        const std::lock_guard lock(g_traceMutex);
        return {g_hitTrace.begin(), g_hitTrace.end()};
    }

    FightStats GetFightStats() {
        const std::lock_guard lock(g_fightMutex);
        return g_fightStats;
    }

    void SetFightStats(const FightStats& stats) {
        const std::lock_guard lock(g_fightMutex);
        g_fightStats = stats;
    }
}
