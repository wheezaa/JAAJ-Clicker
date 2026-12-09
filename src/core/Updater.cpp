#include "core/Updater.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

#include "core/Release.h"
#include "core/Sha256.h"
#include "core/State.h"
#include "platform/Platform.h"

namespace {
    constexpr const char* kLatestUrl      = "https://api.github.com/repos/wheezaa/JAAJ-Clicker/releases/latest";
    constexpr const char* kDownloadPrefix = "https://github.com/wheezaa/JAAJ-Clicker/releases/download/";
    constexpr size_t      kMaxReleaseJson = size_t{1} << 20;
    constexpr uint64_t    kMaxDownload    = uint64_t{64} << 20;
    constexpr auto        kCheckEvery     = std::chrono::hours(6);
    constexpr auto        kLeftoverRetry  = std::chrono::milliseconds(500);
    constexpr int         kLeftoverTries  = 20;

    std::mutex                      g_mutex;
    std::condition_variable_any     g_wake;
    updater::Status                 g_status;
    std::optional<release::Release> g_release;
    bool                            g_checkRequested   = false;
    bool                            g_installRequested = false;
    std::atomic<bool>               g_restart{false};
    std::jthread                    g_thread;

    void SetPhase(updater::Phase phase, float progress = 0.0f) {
        const std::scoped_lock lock(g_mutex);
        g_status.phase    = phase;
        g_status.progress = progress;
    }

    bool KnowsRelease() {
        const std::scoped_lock lock(g_mutex);
        return g_release.has_value();
    }

    void Check(const std::stop_token& stop) {
        const bool known = KnowsRelease();
        if (!known) SetPhase(updater::Phase::Checking);
        const auto json =
            platform::HttpGet(kLatestUrl, kMaxReleaseJson, [&](uint64_t) { return !stop.stop_requested(); });
        const std::optional<release::Version> current = release::ParseVersion(updater::CurrentVersion());
        std::optional<release::Release>       latest;
        if (json) latest = release::ParseLatest(*json, platform::UpdateAssetName());
        if (!latest || !current) {
            if (!known) SetPhase(updater::Phase::CheckFailed);
            return;
        }

        const bool usable =
            latest->asset && latest->asset->url.starts_with(kDownloadPrefix) && latest->asset->size <= kMaxDownload;
        const std::scoped_lock lock(g_mutex);
        if (latest->version <= *current || !usable) {
            g_status.phase = updater::Phase::UpToDate;
            return;
        }
        g_status.phase   = updater::Phase::Available;
        g_status.version = latest->tag.substr(latest->tag.front() == 'v' || latest->tag.front() == 'V' ? 1 : 0);
        g_status.notes   = latest->notes;
        g_release        = std::move(latest);
    }

    bool Download(const release::Asset& asset, const std::stop_token& stop) {
        const auto progress = [&](uint64_t done) {
            SetPhase(updater::Phase::Downloading,
                     static_cast<float>(static_cast<double>(done) / static_cast<double>(asset.size)));
            return !stop.stop_requested();
        };
        const std::optional<std::string> bytes = platform::HttpGet(asset.url, asset.size, progress);
        return bytes && bytes->size() == asset.size && sha256::Hex(*bytes) == asset.sha256 &&
               platform::InstallUpdate(*bytes);
    }

    void InstallLatest(const std::stop_token& stop) {
        std::optional<release::Asset> asset;
        {
            const std::scoped_lock lock(g_mutex);
            if (g_release) asset = g_release->asset;
        }
        if (!asset) return;
        SetPhase(updater::Phase::Downloading);
        SetPhase(Download(*asset, stop) ? updater::Phase::Ready : updater::Phase::InstallFailed);
    }

    void RemoveLeftovers(const std::stop_token& stop) {
        for (int i = 0; i < kLeftoverTries && !stop.stop_requested(); ++i) {
            if (platform::RemoveUpdateLeftovers()) return;
            std::this_thread::sleep_for(kLeftoverRetry);
        }
    }

    void Run(const std::stop_token& stop) {
        RemoveLeftovers(stop);
        auto             nextCheck = std::chrono::steady_clock::now();
        std::unique_lock lock(g_mutex);
        while (!stop.stop_requested()) {
            const bool ready = g_status.phase == updater::Phase::Ready;
            const auto now   = std::chrono::steady_clock::now();
            if (g_installRequested) {
                g_installRequested = false;
                lock.unlock();
                InstallLatest(stop);
                lock.lock();
                continue;
            }
            if (!ready && (g_checkRequested || (state::checkUpdates && now >= nextCheck))) {
                g_checkRequested = false;
                nextCheck        = now + kCheckEvery;
                lock.unlock();
                Check(stop);
                lock.lock();
                continue;
            }
            const auto deadline = state::checkUpdates && !ready ? nextCheck : now + kCheckEvery;
            g_wake.wait_until(lock, stop, deadline, [] { return g_checkRequested || g_installRequested; });
        }
    }
}

namespace updater {
    const char* CurrentVersion() { return JAAJ_VERSION; }

    void Start() {
        g_thread = std::jthread([](const std::stop_token& stop) { Run(stop); });
    }

    void Stop() {
        g_thread.request_stop();
        if (g_thread.joinable()) g_thread.join();
    }

    Status GetStatus() {
        const std::scoped_lock lock(g_mutex);
        return g_status;
    }

    void CheckNow() {
        {
            const std::scoped_lock lock(g_mutex);
            g_checkRequested = true;
        }
        g_wake.notify_all();
    }

    void Install() {
        {
            const std::scoped_lock lock(g_mutex);
            if (!g_release) return;
            g_installRequested = true;
        }
        g_wake.notify_all();
    }

    void SetRestart(bool restart) { g_restart = restart; }
    bool RestartRequested() { return g_restart; }
}
