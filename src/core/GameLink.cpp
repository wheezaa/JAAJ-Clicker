#include "core/GameLink.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <map>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

#include "core/Injector.h"
#include "core/Resources.h"
#include "core/Timer.h"

namespace {
    constexpr auto     kPoll          = std::chrono::milliseconds(500);
    constexpr uint64_t kRetryInjectMs = 10000;
    constexpr uint64_t kStateFreshMs  = 250;

    gamelink::Channel* g_channel = nullptr;
    std::jthread       g_thread;

    void SetStatus(gamelink::Status status) { g_channel->status = static_cast<uint32_t>(status); }

    void Run(std::stop_token stop) {
        const resources::Bytes       payload = resources::Payload();
        std::map<uint32_t, uint64_t> lastAttempt;
        std::mutex                   mutex;
        std::condition_variable_any  wake;
        std::unique_lock             lock(mutex);

        while (!wake.wait_for(lock, stop, kPoll, [&stop] { return stop.stop_requested(); })) {
            g_channel->noHitDelay = 1;
            g_channel->heartbeat  = TickMs();

            const std::vector<uint32_t> pids = platform::GameProcesses();
            std::erase_if(lastAttempt, [&](const auto& entry) {
                return std::find(pids.begin(), pids.end(), entry.first) == pids.end();
            });
            if (pids.empty()) {
                SetStatus(gamelink::Status::Waiting);
                continue;
            }

            for (const uint32_t pid : pids) {
                if (injector::IsLoaded(pid)) continue;
                const uint64_t now = TickMs();
                if (auto it = lastAttempt.find(pid); it != lastAttempt.end() && now - it->second < kRetryInjectMs)
                    continue;
                lastAttempt[pid] = now;

                if (payload.empty() || !injector::Inject(pid, payload)) SetStatus(gamelink::Status::InjectFailed);
                g_channel->heartbeat = TickMs();
            }
        }
    }
}

namespace gamelink {
    bool Start() {
        g_channel = injector::OpenChannel();
        if (!g_channel) return false;

        g_channel->unload     = 0;
        g_channel->noHitDelay = 1;
        g_channel->heartbeat  = TickMs();
        g_channel->stateTick  = 0;
        SetStatus(Status::Waiting);
        g_thread = std::jthread(Run);
        return true;
    }

    void Stop() {
        if (g_thread.joinable()) {
            g_thread.request_stop();
            g_thread.join();
        }
        if (g_channel) {
            g_channel->tap               = static_cast<uint32_t>(Tap::None);
            g_channel->jumpResetPermille = 0;
            g_channel->strikeBack        = 0;
            g_channel->noHitDelay        = 0;
            g_channel->unload            = 1;
            g_channel                    = nullptr;
            injector::CloseChannel();
        }
    }

    void RequestTap(double fromMs, double untilMs, double rangeBlocks) {
        if (!g_channel) return;
        g_channel->tap        = static_cast<uint32_t>(Tap::None);
        g_channel->tapFromUs  = static_cast<uint64_t>(fromMs * 1000.0);
        g_channel->tapUntilUs = static_cast<uint64_t>(untilMs * 1000.0);
        g_channel->tapRangeMm = static_cast<uint32_t>(std::lround(std::max(rangeBlocks, 0.0) * 1000.0));
        g_channel->tap        = static_cast<uint32_t>(Tap::ReleaseForward);
    }

    void ArmJumpReset(double chancePercent) {
        if (!g_channel) return;
        g_channel->jumpResetPermille = static_cast<uint32_t>(std::lround(std::clamp(chancePercent, 0.0, 100.0) * 10.0));
    }

    void ArmStrikeBack(bool armed) {
        if (g_channel) g_channel->strikeBack = armed ? 1u : 0u;
    }

    Status GetStatus() { return g_channel ? static_cast<Status>(g_channel->status.load()) : Status::Idle; }

    std::optional<GameState> LiveState(const platform::GameWindow& minecraft) {
        if (!g_channel || !minecraft || minecraft.pid == 0) return std::nullopt;
        g_channel->foregroundPid = minecraft.pid;
        if (g_channel->gamePid != minecraft.pid) return std::nullopt;
        const uint64_t updated = g_channel->stateTick;
        if (TickMs() - updated > kStateFreshMs) return std::nullopt;
        GameState state{};
        state.inMenu          = g_channel->inMenu != 0;
        state.inContainer     = g_channel->inContainer != 0;
        state.heldItemId      = g_channel->heldItemId;
        state.lookingAtBlock  = g_channel->lookingAtBlock != 0;
        state.lookingAtPlayer = g_channel->lookingAtPlayer != 0;
        state.targetHurts     = g_channel->targetHurts.load(std::memory_order_acquire);
        state.targetHurtAtMs  = static_cast<double>(g_channel->targetHurtAtUs) / 1000.0;
        state.targetId        = g_channel->targetId;
        state.selfHurts       = g_channel->selfHurts.load(std::memory_order_acquire);
        state.selfHurtAtMs    = static_cast<double>(g_channel->selfHurtAtUs) / 1000.0;
        state.pingMs          = std::max(0, g_channel->pingMs.load());
        return state;
    }
}
