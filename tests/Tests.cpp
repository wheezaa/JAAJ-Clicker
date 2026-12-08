#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "config/Ini.h"
#include "core/ProfileCode.h"
#include "core/Rhythm.h"
#include "core/Simulation.h"

namespace {
    constexpr char kGoldenCode[] = "JAAJ1-AQZHb2xkZW5zAJYAFABGANIA9QDcBZQRkAEPACgAuAvU_h4ARgBfAIIAqgAZACgAqwoFAnfa";

    int g_failures = 0;

    void Check(bool ok, const char* what) {
        if (ok) return;
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }

    void GoldenCodeStillDecodes() {
        const std::optional<profiles::Profile> profile = profilecode::Decode(kGoldenCode);
        Check(profile.has_value(), "golden code decodes");
        if (!profile) return;
        const Settings& s = profile->settings;
        Check(profile->name == "Golden", "golden name");
        Check(s.leftMinCps == 11.5f && s.leftMaxCps == 15.0f, "golden left range");
        Check(s.spikeMinBoost == 2.0f && s.spikeMaxBoost == 7.0f, "golden boost");
        Check(s.spikeMinTarget == 21.0f && s.spikeMaxTarget == 24.5f, "golden target");
        Check(s.spikeMinDuration == 150.0f && s.spikeMaxDuration == 450.0f, "golden duration");
        Check(s.spikeRamp == 40.0f && s.spikeCooldown == 300.0f, "golden ramp and cooldown");
        Check(s.spikeMinEvery == 1.5f && s.spikeMaxEvery == 4.0f, "golden frequency");
        Check(s.spikeSyncOffset == -30.0f && s.jitterStrength == 3.0f, "golden offset and jitter");
        Check(s.inventoryMinCps == 7.0f && s.inventoryMaxCps == 9.5f, "golden inventory range");
        Check(s.rightMinCps == 13.0f && s.rightMaxCps == 17.0f, "golden right range");
        Check(s.rodMinCps == 2.5f && s.rodMaxCps == 4.0f, "golden rod range");
        Check(s.leftEnabled && s.leftSpikes && !s.spikeRandom && s.spikesOnPlayers, "golden flags 1");
        Check(!s.spikeOpener && s.spikeHitSync && !s.spikeCounter && s.jitter, "golden flags 2");
        Check(!s.inventory && s.allowBreakingBlocks && !s.rightEnabled, "golden flags 3");
        Check(s.spikeHeight == SpikeHeight::Target, "golden height");
        Check(s.leftItemMask == 5 && s.rightItemMask == 2, "golden item masks");
    }

    void CodeRoundTrips() {
        profiles::Profile profile;
        profile.name                                = "Round trip";
        profile.settings.leftMinCps                 = 12.5f;
        profile.settings.rodMaxCps                  = 5.5f;
        profile.settings.spikeHitSync               = false;
        profile.settings.rightItemMask              = 4;
        const std::optional<profiles::Profile> back = profilecode::Decode(profilecode::Encode(profile));
        Check(back && back->name == profile.name, "round trip name");
        Check(back && back->settings.leftMinCps == 12.5f && back->settings.rodMaxCps == 5.5f, "round trip values");
        Check(back && !back->settings.spikeHitSync && back->settings.rightItemMask == 4, "round trip flags");
    }

    void BrokenCodesAreRefused() {
        std::string damaged = kGoldenCode;
        damaged[20]         = damaged[20] == 'A' ? 'B' : 'A';
        Check(!profilecode::Decode(damaged), "damaged code refused");
        Check(!profilecode::Decode(std::string(kGoldenCode).substr(6)), "code without prefix refused");
        Check(!profilecode::Decode("JAAJ1-"), "empty code refused");
        Check(!profilecode::Decode("JAAJ1-not*base64"), "invalid characters refused");
    }

    double HitsPerSecond(const RhythmParams& params) {
        constexpr double kDurationMs = 20000.0;
        return static_cast<double>(SimulateFight(params, 100.0, kDurationMs, 7919).hits.size()) * 1000.0 / kDurationMs;
    }

    void HitResetLandsEveryReset() {
        const RhythmParams plain  = RangeParams(10.0f, 14.0f);
        RhythmParams       synced = plain;
        synced.spikes.enabled     = true;
        synced.spikes.minCps      = 17.0;
        synced.spikes.maxCps      = 20.0;
        synced.spikes.random      = false;
        synced.spikes.opener      = false;
        synced.spikes.counter     = false;
        synced.spikes.hitSync     = true;
        Check(HitsPerSecond(synced) >= 1.99, "hit reset reaches 2 hits per second");
        Check(HitsPerSecond(plain) < 1.99, "without spikes the simulator misses some resets");
    }
    void OldConfigMovesOnce() {
        const std::filesystem::path root = std::filesystem::temp_directory_path() / "JAAJTests-migration";
        std::filesystem::remove_all(root);
        const std::filesystem::path legacy = root / "exe" / "config.ini";
        const std::filesystem::path target = root / "appdata" / "JAAJ Clicker" / "config.ini";
        std::filesystem::create_directories(legacy.parent_path());
        std::ofstream(legacy) << "[Left]\nMinCps=12\n";

        Check(config::MoveFileIfMissing(legacy, target), "old config moves");
        Check(!std::filesystem::exists(legacy) && config::Ini(target).Get("Left", "MinCps") == "12",
              "moved config keeps its values");

        std::ofstream(legacy) << "[Left]\nMinCps=5\n";
        Check(!config::MoveFileIfMissing(legacy, target), "existing config is never replaced");
        Check(config::Ini(target).Get("Left", "MinCps") == "12", "existing config keeps its values");
        Check(!config::MoveFileIfMissing({}, target), "no legacy path does nothing");
        std::filesystem::remove_all(root);
    }

}

int main() {
    try {
        GoldenCodeStillDecodes();
        CodeRoundTrips();
        BrokenCodesAreRefused();
        HitResetLandsEveryReset();
        OldConfigMovesOnce();
    } catch (const std::exception& error) {
        std::printf("FAIL: unexpected exception: %s\n", error.what());
        return 1;
    }
    if (g_failures == 0) std::printf("All tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
