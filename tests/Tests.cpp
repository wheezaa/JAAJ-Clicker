#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "config/Ini.h"
#include "core/ProfileCode.h"
#include "core/Release.h"
#include "core/Rhythm.h"
#include "core/Sha256.h"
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
        Check(!s.sprintReset && s.tapMode == TapMode::WTap && s.latencySource == LatencySource::Auto,
              "golden code keeps the new defaults");
        Check(s.tapDelay == 0.0f && s.tapDuration == 0.0f && s.tapChance == 100.0f && s.tapRange == 2.8f &&
                  !s.jumpReset && s.jumpChance == 100.0f,
              "golden code keeps the tap values");
    }

    void CodeRoundTrips() {
        profiles::Profile profile;
        profile.name                                = "Round trip";
        profile.settings.leftMinCps                 = 12.5f;
        profile.settings.rodMaxCps                  = 5.5f;
        profile.settings.spikeHitSync               = false;
        profile.settings.rightItemMask              = 4;
        profile.settings.sprintReset                = true;
        profile.settings.tapMode                    = TapMode::BlockHit;
        profile.settings.tapDelay                   = 35.0f;
        profile.settings.tapDuration                = 120.5f;
        profile.settings.tapChance                  = 60.0f;
        profile.settings.tapRange                   = 3.0f;
        profile.settings.jumpReset                  = true;
        profile.settings.jumpChance                 = 85.0f;
        profile.settings.latencySource              = LatencySource::Ping;
        const std::optional<profiles::Profile> back = profilecode::Decode(profilecode::Encode(profile));
        Check(back && back->name == profile.name, "round trip name");
        Check(back && back->settings.leftMinCps == 12.5f && back->settings.rodMaxCps == 5.5f, "round trip values");
        Check(back && !back->settings.spikeHitSync && back->settings.rightItemMask == 4, "round trip flags");
        Check(back && back->settings.sprintReset && back->settings.tapMode == TapMode::BlockHit &&
                  back->settings.latencySource == LatencySource::Ping,
              "round trip sprint reset and latency source");
        Check(back && back->settings.tapDelay == 35.0f && back->settings.tapDuration == 120.5f &&
                  back->settings.tapChance == 60.0f && back->settings.tapRange == 3.0f,
              "round trip tap values");
        Check(back && back->settings.jumpReset && back->settings.jumpChance == 85.0f, "round trip jump reset");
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

    constexpr char kLatestJson[] = R"({
        "url": "https://api.github.com/repos/wheezaa/JAAJ-Clicker/releases/1",
        "tag_name": "v3.1.0",
        "draft": false,
        "author": {"login": "wheezaa", "id": 1, "site_admin": false, "extra": [1, 2.5e3, null, {"a": [true]}]},
        "body": "## What\u2019s new\r\n- **Updater** \ud83d\ude80\r\n- Fixes \"quoted\"",
        "assets": [
            {"name": "jaaj-clicker", "size": 10, "digest": "sha256:0000000000000000000000000000000000000000000000000000000000000000",
             "browser_download_url": "https://github.com/wheezaa/JAAJ-Clicker/releases/download/v3.1.0/jaaj-clicker"},
            {"name": "JAAJ-Clicker.exe", "size": 2345678, "uploader": {"login": "wheezaa"},
             "digest": "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
             "browser_download_url": "https://github.com/wheezaa/JAAJ-Clicker/releases/download/v3.1.0/JAAJ-Clicker.exe"}
        ]
    })";

    void VersionsCompare() {
        const auto current = release::ParseVersion("3.0.0");
        const auto next    = release::ParseVersion("v3.0.10");
        Check(current && next && *current < *next, "3.0.10 is newer than 3.0.0");
        Check(release::ParseVersion("V4.2.1") == release::Version{4, 2, 1}, "tag with a capital V");
        Check(!release::ParseVersion("3.0") && !release::ParseVersion("3.0.0-beta") && !release::ParseVersion("v"),
              "incomplete or prerelease versions refused");
    }

    void LatestReleaseParses() {
        const auto latest = release::ParseLatest(kLatestJson, "JAAJ-Clicker.exe");
        Check(latest && latest->version == release::Version{3, 1, 0} && latest->tag == "v3.1.0", "release version");
        Check(latest && latest->asset && latest->asset->size == 2345678, "release asset size");
        Check(latest && latest->asset &&
                  latest->asset->sha256 == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "release asset digest");
        Check(latest && latest->asset && latest->asset->url.ends_with("/v3.1.0/JAAJ-Clicker.exe"), "release asset url");
        Check(latest &&
                  latest->notes ==
                      "What\xE2\x80\x99s new\n\xE2\x80\xA2 Updater \xF0\x9F\x9A\x80\n\xE2\x80\xA2 Fixes \"quoted\"",
              "release notes decoded and cleaned");
        const auto mac = release::ParseLatest(kLatestJson, "JAAJ-Clicker-macOS.zip");
        Check(mac && !mac->asset, "missing asset leaves no download");
    }

    void BrokenReleasesAreRefused() {
        Check(!release::ParseLatest(R"({"tag_name": "v3.1.0")", "x"), "truncated json refused");
        Check(!release::ParseLatest(R"({"tag_name": "latest"})", "x"), "tag without version refused");
        Check(!release::ParseLatest(R"({"tag_name": "v3.1.0"} trailing)", "x"), "trailing data refused");
        Check(!release::ParseLatest(std::string(200, '[') + std::string(200, ']'), "x"), "deep nesting refused");
        const auto noDigest = release::ParseLatest(
            R"({"tag_name": "v3.1.0", "body": null, "assets": [{"name": "x", "size": 3, "digest": null,
                "browser_download_url": "https://github.com/x"}]})",
            "x");
        Check(noDigest && !noDigest->asset, "asset without digest is not offered");
    }

    void Sha256Matches() {
        Check(sha256::Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
              "sha256 of nothing");
        Check(sha256::Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "sha256 of abc");
        Check(sha256::Hex(std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3",
              "sha256 across blocks");
    }

}

int main() {
    try {
        GoldenCodeStillDecodes();
        CodeRoundTrips();
        BrokenCodesAreRefused();
        HitResetLandsEveryReset();
        OldConfigMovesOnce();
        VersionsCompare();
        LatestReleaseParses();
        BrokenReleasesAreRefused();
        Sha256Matches();
    } catch (const std::exception& error) {
        std::printf("FAIL: unexpected exception: %s\n", error.what());
        return 1;
    }
    if (g_failures == 0) std::printf("All tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
