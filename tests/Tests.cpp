#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <utility>

#include "config/Clicks.h"
#include "config/Ini.h"
#include "core/FightTracker.h"
#include "core/ProfileCode.h"
#include "core/Profiles.h"
#include "core/Release.h"
#include "core/Rhythm.h"
#include "core/Sha256.h"
#include "core/Simulation.h"
#include "core/SprintReset.h"

namespace {
    constexpr char kGoldenCode[] = "JAAJ1-AQZHb2xkZW5zAJYAFABGANIA9QDcBZQRkAEPACgAuAvU_h4ARgBfAIIAqgAZACgAqwoFAnfa";
    constexpr char kGoldenCodeV2[] =
        "JAAJ1-AghHb2xkZW4gMnMAlgAUAEYA0gD1ANwFlBGQAQ8AKAC4C9T-HgBGAF8AggCqABkANwBeAbUEWAIeAFIDgj8FAgY-Dw";
    constexpr char kGoldenCodeV3[] =
        "JAAJ1-AwhHb2xkZW4gM3MAlgAUAEYA0gD1ANwFlBGQAQ8AKAC4C9T-HgBGAF8AggCqAAAAAABeAbUEWAIeAFIDoj8FAnxy";
    constexpr char kGoldenCodeV4[] =
        "JAAJ1-BAhHb2xkZW4gNHMAlgAUAEYA0gD1ANwFlBGQAQ8AKAC4CwAAHgBGAF8AggCqAAAAAABeAbUEWAIeAFIDon8FAiRZ";
    constexpr char kGoldenCodeV5[] =
        "JAAJ1-BQhHb2xkZW4gNXMAlgA8AF8AAAAAAAAAAAAAAAAAAAAAAAAAHgAAAAAAggCqAAAAAAAAAAAAAAAAAAAA-gCCNQUCSIU";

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
        Check(s.spikeMinBoost == 6.0f && s.spikeMaxBoost == 9.5f, "golden target becomes a boost above the max");
        Check(s.jitterStrength == 3.0f, "golden jitter");
        Check(s.rightMinCps == 13.0f && s.rightMaxCps == 17.0f, "golden right range");
        Check(s.leftEnabled && s.leftSpikes && s.hitReset && s.jitter, "golden flags 1");
        Check(!s.inventory && s.allowBreakingBlocks && !s.rightEnabled, "golden flags 2");
        Check(s.leftItemMask == 5 && s.rightItemMask == 2, "golden item masks");
        Check(!s.sprintReset && !s.jumpReset, "golden code keeps the resets off");
    }

    void CodeRoundTrips() {
        profiles::Profile profile;
        profile.name                                = "Round trip";
        profile.settings.leftMinCps                 = 12.5f;
        profile.settings.rightMaxCps                = 25.5f;
        profile.settings.hitReset                   = true;
        profile.settings.rightItemMask              = 4;
        profile.settings.sprintReset                = true;
        profile.settings.spikeMinBoost              = 5.0f;
        profile.settings.spikeMaxBoost              = 7.0f;
        profile.settings.jumpReset                  = true;
        profile.settings.cpsLimit                   = 15.0f;
        const std::optional<profiles::Profile> back = profilecode::Decode(profilecode::Encode(profile));
        Check(back && back->name == profile.name, "round trip name");
        Check(back && back->settings.leftMinCps == 12.5f && back->settings.rightMaxCps == 25.5f, "round trip values");
        Check(back && back->settings.hitReset && !back->settings.leftSpikes && back->settings.rightItemMask == 4,
              "round trip flags");
        Check(back && back->settings.sprintReset, "round trip sprint reset");
        Check(back && back->settings.spikeMinBoost == 5.0f && back->settings.spikeMaxBoost == 7.0f, "round trip boost");
        Check(back && back->settings.jumpReset, "round trip jump reset");
        Check(back && back->settings.cpsLimit == 15.0f, "round trip CPS limit");
    }

    void BrokenCodesAreRefused() {
        std::string damaged = kGoldenCode;
        damaged[20]         = damaged[20] == 'A' ? 'B' : 'A';
        Check(!profilecode::Decode(damaged), "damaged code refused");
        Check(!profilecode::Decode(std::string(kGoldenCode).substr(6)), "code without prefix refused");
        Check(!profilecode::Decode("JAAJ1-"), "empty code refused");
        Check(!profilecode::Decode("JAAJ1-not*base64"), "invalid characters refused");
    }

    Settings EveryValueChanged() {
        Settings s;
        s.leftEnabled         = false;
        s.leftMinCps          = 11.5f;
        s.leftMaxCps          = 15.0f;
        s.cpsLimit            = 25.0f;
        s.leftSpikes          = true;
        s.spikeMinBoost       = 6.0f;
        s.spikeMaxBoost       = 9.5f;
        s.hitReset            = false;
        s.jitter              = true;
        s.jitterStrength      = 3.0f;
        s.inventory           = true;
        s.allowBreakingBlocks = false;
        s.sprintReset         = true;
        s.jumpReset           = true;
        s.leftItemMask        = 5;
        s.rightEnabled        = true;
        s.rightMinCps         = 13.0f;
        s.rightMaxCps         = 17.0f;
        s.rightItemMask       = 2;
        return s;
    }

    void SettingsSurviveTheConfig() {
        const Settings      changed = EveryValueChanged();
        const config::Place base{"Left", "Right", "", ""};
        const config::Place profile{"Profile1", "Profile1", "Left", "Right"};
        config::Ini         ini(std::filesystem::temp_directory_path() / "JAAJTests-none.ini");
        config::WriteClicks(ini, base, changed);
        config::WriteClicks(ini, profile, Settings{});
        Check(config::ReadClicks(ini, base, Settings{}) == changed, "every setting is read back from the config");
        Check(config::ReadClicks(ini, profile, changed) == Settings{}, "profile settings are read back");
    }

    void GoldenCodeV2StillDecodes() {
        const std::optional<profiles::Profile> profile  = profilecode::Decode(kGoldenCodeV2);
        Settings                               expected = EveryValueChanged();
        expected.allowBreakingBlocks                    = true;
        expected.cpsLimit                               = 30.0f;
        Check(profile && profile->name == "Golden 2", "golden v2 name");
        Check(profile && profile->settings == expected, "golden v2 settings");
    }

    void GoldenCodeV3StillDecodes() {
        const std::optional<profiles::Profile> profile  = profilecode::Decode(kGoldenCodeV3);
        Settings                               expected = EveryValueChanged();
        expected.allowBreakingBlocks                    = true;
        expected.cpsLimit                               = 30.0f;
        expected.hitReset                               = true;
        Check(profile && profile->name == "Golden 3", "golden v3 name");
        Check(profile && profile->settings == expected, "golden v3 settings");
    }

    void GoldenCodeV4StillDecodes() {
        const std::optional<profiles::Profile> profile  = profilecode::Decode(kGoldenCodeV4);
        Settings                               expected = EveryValueChanged();
        expected.allowBreakingBlocks                    = true;
        expected.cpsLimit                               = 30.0f;
        expected.hitReset                               = true;
        Check(profile && profile->name == "Golden 4", "golden v4 name");
        Check(profile && profile->settings == expected, "golden v4 settings");
    }

    void GoldenCodeV5StillDecodes() {
        const std::optional<profiles::Profile> profile = profilecode::Decode(kGoldenCodeV5);
        Check(profile && profile->name == "Golden 5", "golden v5 name");
        Check(profile && profile->settings == EveryValueChanged(), "golden v5 settings");
    }

    void OldHitSyncKeyFollowsSpikes() {
        config::Ini         ini(std::filesystem::temp_directory_path() / "JAAJTests-none.ini");
        const config::Place base{"Left", "Right", "", ""};
        ini.Set("Left", "Spikes", "1");
        ini.Set("Left", "SpikeHitSync", "1");
        Check(config::ReadClicks(ini, base, Settings{}).hitReset, "old hit sync with spikes turns hit reset on");
        ini.Set("Left", "Spikes", "0");
        Check(!config::ReadClicks(ini, base, Settings{}).hitReset, "old hit sync without spikes stays off");
    }

    void OldSettingsMoveToTheNewOnes() {
        const std::filesystem::path none = std::filesystem::temp_directory_path() / "JAAJTests-none.ini";
        const config::Place         base{"Left", "Right", "", ""};
        const auto                  load = [&](const config::Ini& ini) {
            return config::UpgradeDefaults(ini, base, config::ReadClicks(ini, base, Settings{}));
        };
        Check(load(config::Ini(none)) == Settings{}, "a new player gets the defaults");

        config::Ini old(none);
        for (const char* key : {"Spikes", "SpikeHeight", "AllowBreakingBlocks"}) old.Set("Left", key, "0");
        old.Set("Left", "SpikeHitSync", "1");
        old.Set("Left", "MinCps", "10.0");
        Check(load(old) == Settings{}, "an untouched old config gets the new defaults");
        old.Set("Left", "MinCps", "9.0");
        Check(!load(old).hitReset && !load(old).allowBreakingBlocks, "a changed old config keeps its choices");

        config::Ini strike(none);
        config::WriteClicks(strike, base, Settings{});
        strike.Set("Left", "HitReset", "0");
        strike.Set("Left", "StrikeBack", "1");
        Settings merged = load(strike);
        Check(merged.hitReset, "strike back turns hit reset on");
        merged.hitReset = false;
        config::WriteClicks(strike, base, merged);
        Check(!load(strike).hitReset, "hit reset stays off once turned off");

        config::Ini target(none);
        config::WriteClicks(target, base, Settings{});
        target.Set("Left", "SpikeHeight", "1");
        target.Set("Left", "SpikeMinTarget", "19.0");
        target.Set("Left", "SpikeMaxTarget", "21.0");
        Settings boosted = load(target);
        Check(boosted.spikeMinBoost == 5.0f && boosted.spikeMaxBoost == 7.0f, "exact CPS becomes a boost");
        boosted.spikeMinBoost = 2.0f;
        config::WriteClicks(target, base, boosted);
        Check(load(target).spikeMinBoost == 2.0f, "the boost is not converted twice");
    }

    void RemovingAnotherProfileKeepsLiveSettings() {
        profiles::Replace({{"A", Settings{}, {}}, {"B", Settings{}, {}}}, 1);
        Settings live   = state::GetSettings();
        live.leftMinCps = 12.5f;
        state::SetSettings(live);
        profiles::Remove(0);
        Check(profiles::ActiveIndex() == 0 && state::GetSettings().leftMinCps == 12.5f,
              "removing another profile keeps the live settings");

        Settings other;
        other.leftMinCps = 7.0f;
        profiles::Replace({{"A", other, {}}, {"B", Settings{}, {}}}, 1);
        profiles::Remove(1);
        Check(profiles::ActiveIndex() == 0 && state::GetSettings().leftMinCps == 7.0f,
              "removing the active profile applies the next one");
        profiles::Replace({}, profiles::kNone);
    }

    void LatencyPrefersMeasuredHits() {
        FightTracker tracker;
        CombatView   combat;
        combat.onPlayer = true;
        combat.targetId = 7;

        const auto latency = [&](double nowMs) {
            tracker.Observe(combat, nowMs);
            const FightStats stats = state::GetFightStats();
            return std::pair{stats.latencyMs, stats.latencyOrigin};
        };
        Check(latency(0.0) == std::pair{100.0, LatencyOrigin::Default}, "unknown ping uses the default");
        combat.pingMs = 80.0;
        Check(latency(1.0) == std::pair{80.0, LatencyOrigin::Ping}, "the ping comes before measured hits");

        for (int i = 0; i < 3; ++i) {
            const double clickAt = 1000.0 * (i + 1);
            tracker.OnClick(combat, clickAt);
            ++combat.targetHurts;
            combat.targetHurtAtMs = clickAt + 40.0;
            tracker.Observe(combat, clickAt + 50.0);
        }
        Check(latency(4000.0) == std::pair{40.0, LatencyOrigin::Hits}, "three measured hits replace the ping");
    }

    double HitsPerSecond(const RhythmParams& params, double latencyMs = 100.0, double knownLatencyMs = 100.0) {
        constexpr double kDurationMs = 20000.0;
        std::mt19937     rng{7919};
        Rhythm           rhythm;
        FightSimulator   target(latencyMs);
        CombatView       combat;
        double           next = 0.0;
        int              hits = 0;
        for (double t = 0.0; t <= kDurationMs; t += 1.0) {
            target.Update(t, combat);
            rhythm.Observe(params, combat, t, knownLatencyMs, true, rng);
            next = std::max(t, rhythm.PullForward(next));
            if (t < next) continue;
            next = t + rhythm.Next(params, t, rng).intervalMs;
            hits += target.OnClick(t) ? 1 : 0;
        }
        return hits * 1000.0 / kDurationMs;
    }

    void HitResetLandsEveryReset() {
        const RhythmParams plain  = RangeParams(10.0f, 14.0f);
        RhythmParams       synced = plain;
        synced.hitReset           = true;
        Check(HitsPerSecond(synced) >= 1.99, "hit reset reaches 2 hits per second without spikes");
        Check(HitsPerSecond(plain) < 1.99, "without hit reset the simulator misses some resets");
        Check(HitsPerSecond(synced, 160.0, 100.0) >= 1.99, "hit reset survives a latency guessed 60 ms too low");
        Check(HitsPerSecond(synced, 40.0, 160.0) >= 1.99, "hit reset survives a latency guessed 120 ms too high");
    }

    void HitResetWaitsForTheNextHit() {
        RhythmParams params = RangeParams(5.0f, 5.0f);
        params.hitReset     = true;
        std::mt19937 rng{7919};
        Rhythm       rhythm;
        CombatView   combat;
        combat.onPlayer = true;
        combat.targetId = 7;

        const auto interval = [&](double nowMs) {
            rhythm.Observe(params, combat, nowMs, 100.0, true, rng);
            return rhythm.Next(params, nowMs, rng).intervalMs;
        };
        Check(interval(1000.0) == 200.0, "hit reset waits for a first hit");
        ++combat.targetHurts;
        combat.targetHurtAtMs = 1010.0;
        Check(interval(1010.0) == 200.0, "hit reset keeps the range while the target is invulnerable");
        Check(interval(1400.0) == 50.0, "hit reset opens before the target can be hit");
        Check(interval(2500.0) == 50.0, "hit reset stays open until the next hit");
        ++combat.targetHurts;
        combat.targetHurtAtMs = 2510.0;
        Check(interval(2510.0) == 200.0, "the next hit closes the window");
        interval(3000.0);
        combat.targetId = 8;
        Check(interval(3010.0) == 200.0, "another target closes the window");
    }

    void NothingGoesAboveTheLimit() {
        Settings s;
        s.leftSpikes              = true;
        s.cpsLimit                = 12.0f;
        s.leftMaxCps              = 14.0f;
        const RhythmParams params = ColumnParams(s, true);
        Check(params.maxCps == 12.0 && params.spikes.maxCps == 12.0, "the limit caps the range and the spikes");

        std::mt19937   rng{7919};
        Rhythm         rhythm;
        FightSimulator target(60.0);
        CombatView     combat;
        double         last     = -1000.0;
        double         shortest = 1000.0;
        double         next     = 0.0;
        for (double t = 0.0; t <= 20000.0; t += 1.0) {
            target.Update(t, combat);
            rhythm.Observe(params, combat, t, 60.0, true, rng);
            next = std::max(t, rhythm.PullForward(next));
            if (t < next) continue;
            next = t + rhythm.Next(params, t, rng).intervalMs;
            target.OnClick(t);
            shortest = std::min(shortest, t - last);
            last     = t;
        }
        Check(shortest >= 1000.0 / 12.0, "no click comes faster than the limit");
    }

    void ServersPickTheirProfile() {
        Settings other;
        other.leftMinCps = 7.0f;
        profiles::Replace({{"A", Settings{}, {}}, {"B", other, {}}}, 0);
        profiles::SetServer(1, "Play.Example.net:25565");
        Check(profiles::Server(1) == "play.example.net", "a server address is cleaned");
        Check(!profiles::ActivateForServer("") && !profiles::ActivateForServer("example.org"),
              "unknown servers do nothing");
        Check(profiles::ActivateForServer("play.example.net.") && state::GetSettings().leftMinCps == 7.0f,
              "joining a server applies its profile");
        profiles::SetServer(0, "play.example.net");
        Check(profiles::Server(1).empty(), "a server belongs to one profile");
        profiles::Replace({}, profiles::kNone);
    }

    void ConfigWithAByteOrderMarkLoads() {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / "JAAJTests-bom.ini";
        std::ofstream(path, std::ios::binary) << "\xEF\xBB\xBF[Left]\nMinCps=12\n";
        Check(config::Ini(path).Get("Left", "MinCps") == "12", "a UTF-8 mark does not hide the first section");
        std::filesystem::remove(path);
    }

    void SpikesClickAboveTheMax() {
        Settings s;
        s.leftMinCps              = 12.0f;
        s.leftMaxCps              = 12.0f;
        s.hitReset                = false;
        s.leftSpikes              = true;
        s.spikeMinBoost           = 5.0f;
        s.spikeMaxBoost           = 7.0f;
        const RhythmParams params = ColumnParams(s, true);
        Check(params.spikes.minCps == 17.0 && params.spikes.maxCps == 19.0, "a boost counts from the max CPS");

        std::mt19937 rng{7919};
        Rhythm       rhythm;
        CombatView   combat;
        const auto   cps = [&](double nowMs) {
            rhythm.Observe(params, combat, nowMs, 100.0, true, rng);
            return 1000.0 / rhythm.Next(params, nowMs, rng).intervalMs;
        };
        const auto isBase  = [](double value) { return value > 11.9 && value < 12.1; };
        const auto isBurst = [](double value) { return value > 16.9 && value < 19.1; };
        for (double t = 0.0; t < 5000.0; t += 50.0) Check(isBase(cps(t)), "no burst without a player");
        combat.onPlayer = true;
        Check(isBurst(cps(5000.0)), "a burst starts when the aim reaches a player");
        Check(isBase(cps(5401.0)), "the burst ends after 400 ms at most");
        int bursts = 0;
        for (double t = 5450.0; t < 15000.0; t += 50.0) bursts += isBurst(cps(t)) ? 1 : 0;
        Check(bursts > 0 && bursts < 96, "bursts come back while the aim stays on the player");
    }

    void TapEndsBeforeTheNextHit() {
        const TapWindow brief = PlanTap(1000.0, 60.0);
        Check(brief.fromMs == 1000.0 && brief.untilMs == 1300.0, "a tap lasts 300 ms at most");
        const TapWindow capped = PlanTap(1000.0, 200.0);
        Check(capped.untilMs == 1200.0, "a tap stops two ticks before the next hit");
        const TapWindow late = PlanTap(1000.0, 450.0);
        Check(late.fromMs == 1000.0 && late.untilMs == 1000.0, "with a huge latency the tap starts at once");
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
        GoldenCodeV2StillDecodes();
        GoldenCodeV3StillDecodes();
        GoldenCodeV4StillDecodes();
        GoldenCodeV5StillDecodes();
        OldHitSyncKeyFollowsSpikes();
        SettingsSurviveTheConfig();
        OldSettingsMoveToTheNewOnes();
        RemovingAnotherProfileKeepsLiveSettings();
        LatencyPrefersMeasuredHits();
        HitResetLandsEveryReset();
        HitResetWaitsForTheNextHit();
        NothingGoesAboveTheLimit();
        ServersPickTheirProfile();
        ConfigWithAByteOrderMarkLoads();
        SpikesClickAboveTheMax();
        TapEndsBeforeTheNextHit();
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
