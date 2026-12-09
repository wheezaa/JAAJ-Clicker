#include "config/Config.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "config/Ini.h"
#include "core/Items.h"
#include "core/Profiles.h"
#include "core/State.h"
#include "platform/Platform.h"

namespace {
    using config::Ini;

    struct Place {
        std::string left;
        std::string right;
        std::string leftPrefix;
        std::string rightPrefix;
    };

    const Place kBasePlace{"Left", "Right", "", ""};

    std::string ProfileSection(int index) { return "Profile" + std::to_string(index + 1); }

    Place ProfilePlace(int index) {
        const std::string section = ProfileSection(index);
        return {section, section, "Left", "Right"};
    }

    std::string ReadText(const Ini& ini, const std::string& section, const std::string& key) {
        return ini.Get(section, key).value_or("");
    }

    int ReadInt(const Ini& ini, const std::string& section, const std::string& key, int def, int lo, int hi) {
        const std::string text  = ReadText(ini, section, key);
        char*             end   = nullptr;
        const long        value = std::strtol(text.c_str(), &end, 10);
        if (end == text.c_str()) return std::clamp(def, lo, hi);
        return static_cast<int>(std::clamp<long>(value, lo, hi));
    }

    uint8_t ReadMask(const Ini& ini, const std::string& section, const std::string& key, uint8_t def, int limit) {
        return static_cast<uint8_t>(ReadInt(ini, section, key, def, 0, 0xFF) & limit);
    }

    void SortRange(float& lo, float& hi) {
        if (hi < lo) std::swap(lo, hi);
    }

    bool ReadBool(const Ini& ini, const std::string& section, const std::string& key, bool def) {
        return ReadInt(ini, section, key, def, 0, 1) != 0;
    }

    void WriteText(Ini& ini, const std::string& section, const std::string& key, std::string value) {
        ini.Set(section, key, std::move(value));
    }

    void WriteInt(Ini& ini, const std::string& section, const std::string& key, int value) {
        WriteText(ini, section, key, std::to_string(value));
    }

    float ReadFloat(const Ini& ini, const std::string& section, const std::string& key, float def, float lo, float hi) {
        const std::string text  = ReadText(ini, section, key);
        char*             end   = nullptr;
        const float       value = std::strtof(text.c_str(), &end);
        if (end == text.c_str() || !std::isfinite(value)) return def;
        return limits::Snap(value, lo, hi);
    }

    void WriteFloat(Ini& ini, const std::string& section, const std::string& key, float value) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(value));
        WriteText(ini, section, key, text);
    }

    std::string Printable(const std::string& text) {
        std::string clean;
        for (const char c : text) clean += static_cast<unsigned char>(c) < 0x80 ? c : '?';
        return clean;
    }

    void ReadResets(const Ini& ini, const std::string& section, const std::string& prefix, const Settings& d,
                    Settings& s) {
        using namespace limits;
        s.sprintReset = ReadBool(ini, section, prefix + "SprintReset", d.sprintReset);
        s.tapMode     = static_cast<TapMode>(ReadInt(ini, section, prefix + "TapMode", static_cast<int>(d.tapMode), 0,
                                                     static_cast<int>(TapMode::BlockHit)));
        s.tapDelay    = ReadFloat(ini, section, prefix + "TapDelay", d.tapDelay, kMinTapDelay, kMaxTapDelay);
        s.tapDuration =
            ReadFloat(ini, section, prefix + "TapDuration", d.tapDuration, kMinTapDuration, kMaxTapDuration);
        s.tapChance  = ReadFloat(ini, section, prefix + "TapChance", d.tapChance, kMinTapChance, kMaxTapChance);
        s.tapRange   = ReadFloat(ini, section, prefix + "TapRange", d.tapRange, kMinTapRange, kMaxTapRange);
        s.jumpReset  = ReadBool(ini, section, prefix + "JumpReset", d.jumpReset);
        s.jumpChance = ReadFloat(ini, section, prefix + "JumpChance", d.jumpChance, kMinTapChance, kMaxTapChance);
    }

    Settings ReadClicks(const Ini& ini, const Place& at, const Settings& d) {
        using namespace limits;
        const std::string& leftSection    = at.left;
        const std::string& rightSection   = at.right;
        const std::string& lp             = at.leftPrefix;
        const std::string& rp             = at.rightPrefix;
        const int          leftMaskLimit  = items::MaskLimit(items::kLeftCategories);
        const int          rightMaskLimit = items::MaskLimit(items::kRightCategories);

        Settings s    = d;
        s.leftEnabled = ReadBool(ini, leftSection, lp + "Enabled", d.leftEnabled);
        s.leftMinCps  = ReadFloat(ini, leftSection, lp + "MinCps", d.leftMinCps, kMinCps, kMaxCps);
        s.leftMaxCps  = ReadFloat(ini, leftSection, lp + "MaxCps", d.leftMaxCps, kMinCps, kMaxCps);
        s.leftSpikes  = ReadBool(ini, leftSection, lp + "Spikes", d.leftSpikes);
        s.spikeHeight =
            static_cast<SpikeHeight>(ReadInt(ini, leftSection, lp + "SpikeHeight", static_cast<int>(d.spikeHeight), 0,
                                             static_cast<int>(SpikeHeight::Target)));
        s.spikeMinBoost  = ReadFloat(ini, leftSection, lp + "SpikeMinBoost", d.spikeMinBoost, kMinBoost, kMaxBoost);
        s.spikeMaxBoost  = ReadFloat(ini, leftSection, lp + "SpikeMaxBoost", d.spikeMaxBoost, kMinBoost, kMaxBoost);
        s.spikeMinTarget = ReadFloat(ini, leftSection, lp + "SpikeMinTarget", d.spikeMinTarget, kMinCps, kMaxCps);
        s.spikeMaxTarget = ReadFloat(ini, leftSection, lp + "SpikeMaxTarget", d.spikeMaxTarget, kMinCps, kMaxCps);
        s.spikeMinDuration =
            ReadFloat(ini, leftSection, lp + "SpikeMinDuration", d.spikeMinDuration, kMinDuration, kMaxDuration);
        s.spikeMaxDuration =
            ReadFloat(ini, leftSection, lp + "SpikeMaxDuration", d.spikeMaxDuration, kMinDuration, kMaxDuration);
        s.spikeRamp     = ReadFloat(ini, leftSection, lp + "SpikeRamp", d.spikeRamp, kMinRamp, kMaxRamp);
        s.spikeMinEvery = ReadFloat(ini, leftSection, lp + "SpikeMinEvery", d.spikeMinEvery, kMinEvery, kMaxEvery);
        s.spikeMaxEvery = ReadFloat(ini, leftSection, lp + "SpikeMaxEvery", d.spikeMaxEvery, kMinEvery, kMaxEvery);
        s.spikeCooldown =
            ReadFloat(ini, leftSection, lp + "SpikeCooldown", d.spikeCooldown, kMinCooldown, kMaxCooldown);
        s.spikeRandom     = ReadBool(ini, leftSection, lp + "SpikeRandom", d.spikeRandom);
        s.spikesOnPlayers = ReadBool(ini, leftSection, lp + "SpikesOnPlayers", d.spikesOnPlayers);
        s.spikeOpener     = ReadBool(ini, leftSection, lp + "SpikeOpener", d.spikeOpener);
        s.spikeHitSync    = ReadBool(ini, leftSection, lp + "SpikeHitSync", d.spikeHitSync);
        s.spikeCounter    = ReadBool(ini, leftSection, lp + "SpikeCounter", d.spikeCounter);
        s.spikeSyncOffset =
            ReadFloat(ini, leftSection, lp + "SpikeSyncOffset", d.spikeSyncOffset, kMinSyncOffset, kMaxSyncOffset);
        s.jitter         = ReadBool(ini, leftSection, lp + "Jitter", d.jitter);
        s.jitterStrength = ReadFloat(ini, leftSection, lp + "JitterStrength", d.jitterStrength, kMinJitter, kMaxJitter);
        s.inventory      = ReadBool(ini, leftSection, lp + "Inventory", d.inventory);
        s.inventoryMinCps = ReadFloat(ini, leftSection, lp + "InventoryMinCps", d.inventoryMinCps, kMinCps, kMaxCps);
        s.inventoryMaxCps = ReadFloat(ini, leftSection, lp + "InventoryMaxCps", d.inventoryMaxCps, kMinCps, kMaxCps);
        s.allowBreakingBlocks = ReadBool(ini, leftSection, lp + "AllowBreakingBlocks", d.allowBreakingBlocks);
        ReadResets(ini, leftSection, lp, d, s);
        s.latencySource = static_cast<LatencySource>(ReadInt(ini, leftSection, lp + "LatencySource",
                                                             static_cast<int>(d.latencySource), 0,
                                                             static_cast<int>(LatencySource::Hits)));
        s.leftItemMask  = ReadMask(ini, leftSection, lp + "ItemMask", d.leftItemMask, leftMaskLimit);

        s.rightEnabled  = ReadBool(ini, rightSection, rp + "Enabled", d.rightEnabled);
        s.rightMinCps   = ReadFloat(ini, rightSection, rp + "MinCps", d.rightMinCps, kMinCps, kMaxCps);
        s.rightMaxCps   = ReadFloat(ini, rightSection, rp + "MaxCps", d.rightMaxCps, kMinCps, kMaxCps);
        s.rodMinCps     = ReadFloat(ini, rightSection, rp + "RodMinCps", d.rodMinCps, kMinCps, kMaxCps);
        s.rodMaxCps     = ReadFloat(ini, rightSection, rp + "RodMaxCps", d.rodMaxCps, kMinCps, kMaxCps);
        s.rightItemMask = ReadMask(ini, rightSection, rp + "ItemMask", d.rightItemMask, rightMaskLimit);

        if (!ReadBool(ini, leftSection, lp + "ItemFilter", true)) s.leftItemMask = 0;
        if (!ReadBool(ini, rightSection, rp + "ItemFilter", true)) s.rightItemMask = 0;

        SortRange(s.leftMinCps, s.leftMaxCps);
        SortRange(s.spikeMinBoost, s.spikeMaxBoost);
        SortRange(s.spikeMinTarget, s.spikeMaxTarget);
        SortRange(s.spikeMinDuration, s.spikeMaxDuration);
        SortRange(s.spikeMinEvery, s.spikeMaxEvery);
        SortRange(s.inventoryMinCps, s.inventoryMaxCps);
        SortRange(s.rightMinCps, s.rightMaxCps);
        SortRange(s.rodMinCps, s.rodMaxCps);
        return s;
    }

    void WriteClicks(Ini& ini, const Place& at, const Settings& s) {
        const std::string& leftSection  = at.left;
        const std::string& rightSection = at.right;
        const std::string& lp           = at.leftPrefix;
        const std::string& rp           = at.rightPrefix;

        WriteInt(ini, leftSection, lp + "Enabled", s.leftEnabled);
        WriteFloat(ini, leftSection, lp + "MinCps", s.leftMinCps);
        WriteFloat(ini, leftSection, lp + "MaxCps", s.leftMaxCps);
        WriteInt(ini, leftSection, lp + "Spikes", s.leftSpikes);
        WriteInt(ini, leftSection, lp + "SpikeHeight", static_cast<int>(s.spikeHeight));
        WriteFloat(ini, leftSection, lp + "SpikeMinBoost", s.spikeMinBoost);
        WriteFloat(ini, leftSection, lp + "SpikeMaxBoost", s.spikeMaxBoost);
        WriteFloat(ini, leftSection, lp + "SpikeMinTarget", s.spikeMinTarget);
        WriteFloat(ini, leftSection, lp + "SpikeMaxTarget", s.spikeMaxTarget);
        WriteFloat(ini, leftSection, lp + "SpikeMinDuration", s.spikeMinDuration);
        WriteFloat(ini, leftSection, lp + "SpikeMaxDuration", s.spikeMaxDuration);
        WriteFloat(ini, leftSection, lp + "SpikeRamp", s.spikeRamp);
        WriteFloat(ini, leftSection, lp + "SpikeMinEvery", s.spikeMinEvery);
        WriteFloat(ini, leftSection, lp + "SpikeMaxEvery", s.spikeMaxEvery);
        WriteFloat(ini, leftSection, lp + "SpikeCooldown", s.spikeCooldown);
        WriteInt(ini, leftSection, lp + "SpikeRandom", s.spikeRandom);
        WriteInt(ini, leftSection, lp + "SpikesOnPlayers", s.spikesOnPlayers);
        WriteInt(ini, leftSection, lp + "SpikeOpener", s.spikeOpener);
        WriteInt(ini, leftSection, lp + "SpikeHitSync", s.spikeHitSync);
        WriteInt(ini, leftSection, lp + "SpikeCounter", s.spikeCounter);
        WriteFloat(ini, leftSection, lp + "SpikeSyncOffset", s.spikeSyncOffset);
        WriteInt(ini, leftSection, lp + "Jitter", s.jitter);
        WriteFloat(ini, leftSection, lp + "JitterStrength", s.jitterStrength);
        WriteInt(ini, leftSection, lp + "Inventory", s.inventory);
        WriteFloat(ini, leftSection, lp + "InventoryMinCps", s.inventoryMinCps);
        WriteFloat(ini, leftSection, lp + "InventoryMaxCps", s.inventoryMaxCps);
        WriteInt(ini, leftSection, lp + "AllowBreakingBlocks", s.allowBreakingBlocks);
        WriteInt(ini, leftSection, lp + "SprintReset", s.sprintReset);
        WriteInt(ini, leftSection, lp + "TapMode", static_cast<int>(s.tapMode));
        WriteFloat(ini, leftSection, lp + "TapDelay", s.tapDelay);
        WriteFloat(ini, leftSection, lp + "TapDuration", s.tapDuration);
        WriteFloat(ini, leftSection, lp + "TapChance", s.tapChance);
        WriteFloat(ini, leftSection, lp + "TapRange", s.tapRange);
        WriteInt(ini, leftSection, lp + "JumpReset", s.jumpReset);
        WriteFloat(ini, leftSection, lp + "JumpChance", s.jumpChance);
        WriteInt(ini, leftSection, lp + "LatencySource", static_cast<int>(s.latencySource));
        WriteInt(ini, leftSection, lp + "ItemMask", s.leftItemMask);

        WriteInt(ini, rightSection, rp + "Enabled", s.rightEnabled);
        WriteFloat(ini, rightSection, rp + "MinCps", s.rightMinCps);
        WriteFloat(ini, rightSection, rp + "MaxCps", s.rightMaxCps);
        WriteFloat(ini, rightSection, rp + "RodMinCps", s.rodMinCps);
        WriteFloat(ini, rightSection, rp + "RodMaxCps", s.rodMaxCps);
        WriteInt(ini, rightSection, rp + "ItemMask", s.rightItemMask);
    }

    void LoadProfiles(const Ini& ini) {
        const Settings                 defaults;
        std::vector<profiles::Profile> list;
        for (int i = 0; i < profiles::kMaxProfiles; ++i) {
            const std::string name = profiles::CleanName(Printable(ReadText(ini, ProfileSection(i), "Name")));
            if (name.empty()) break;
            list.push_back({name, ReadClicks(ini, ProfilePlace(i), defaults)});
        }
        const int active = ReadInt(ini, "Profiles", "Active", 0, 0, static_cast<int>(list.size())) - 1;
        profiles::Replace(std::move(list), active);
    }

    Language ReadLanguage(const Ini& ini) {
        const std::string code = ReadText(ini, "Interface", "Language");
        if (code == "fr") return Language::French;
        if (code == "en") return Language::English;
        return platform::PrefersFrench() ? Language::French : Language::English;
    }

    void SaveProfiles(Ini& ini) {
        int                                  active = profiles::kNone;
        const std::vector<profiles::Profile> list   = profiles::Snapshot(active);

        WriteInt(ini, "Profiles", "Key", state::profileKey);
        WriteInt(ini, "Profiles", "Active", active + 1);
        for (int i = 0; i < profiles::kMaxProfiles; ++i) ini.RemoveSection(ProfileSection(i));
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            WriteText(ini, ProfileSection(i), "Name", list[i].name);
            WriteClicks(ini, ProfilePlace(i), list[i].settings);
        }
    }
}

namespace config {
    void Load() {
        MoveFileIfMissing(platform::LegacyConfigPath(), platform::ConfigPath());
        const Ini      ini(platform::ConfigPath());
        const Settings d;

        state::leftKey      = ReadInt(ini, "Left", "Key", 0, 0, 0xFE);
        state::rightKey     = ReadInt(ini, "Right", "Key", 0, 0, 0xFE);
        state::profileKey   = ReadInt(ini, "Profiles", "Key", 0, 0, 0xFE);
        state::language     = ReadLanguage(ini);
        state::autoSave     = ReadBool(ini, "Interface", "AutoSave", true);
        state::checkUpdates = ReadBool(ini, "Interface", "CheckUpdates", true);

        state::SetSettings(ReadClicks(ini, kBasePlace, d));

        LoadProfiles(ini);
    }

    void Save() {
        Ini            ini(platform::ConfigPath());
        const Settings s = state::GetSettings();

        ini.RemoveSection("General");
        ini.Remove("Left", "NoHitDelay");
        ini.Remove("Right", "Slots");
        ini.Remove("Right", "SlotMask");
        ini.Remove("Left", "ItemFilter");
        ini.Remove("Right", "ItemFilter");
        ini.Remove("Right", "Spikes");
        ini.Remove("Right", "SpikeStrength");
        ini.Remove("Left", "Humanize");
        ini.Remove("Left", "SpikeStrength");
        ini.Remove("Right", "Humanize");
        ini.Remove("Left", "SpikeRate");

        WriteInt(ini, "Left", "Key", state::leftKey);
        WriteInt(ini, "Right", "Key", state::rightKey);
        WriteText(ini, "Interface", "Language", state::language == Language::French ? "fr" : "en");
        WriteInt(ini, "Interface", "AutoSave", state::autoSave ? 1 : 0);
        WriteInt(ini, "Interface", "CheckUpdates", state::checkUpdates ? 1 : 0);
        WriteClicks(ini, kBasePlace, s);

        SaveProfiles(ini);
        ini.Save();
    }
}
