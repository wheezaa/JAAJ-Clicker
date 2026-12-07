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

    std::string ProfileSection(int index) {
        return "Profile" + std::to_string(index + 1);
    }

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
        for (char c : text) clean += static_cast<unsigned char>(c) < 0x80 ? c : '?';
        return clean;
    }

    Settings ReadClicks(const Ini& ini, const Place& at, const Settings& d) {
        using namespace limits;
        const std::string& L  = at.left;
        const std::string& R  = at.right;
        const std::string& lp = at.leftPrefix;
        const std::string& rp = at.rightPrefix;
        const int leftMaskLimit  = items::MaskLimit(items::kLeftCategories);
        const int rightMaskLimit = items::MaskLimit(items::kRightCategories);

        Settings s            = d;
        s.leftEnabled         = ReadBool(ini, L, lp + "Enabled", d.leftEnabled);
        s.leftMinCps          = ReadFloat(ini, L, lp + "MinCps", d.leftMinCps, kMinCps, kMaxCps);
        s.leftMaxCps          = ReadFloat(ini, L, lp + "MaxCps", d.leftMaxCps, kMinCps, kMaxCps);
        s.leftSpikes          = ReadBool(ini, L, lp + "Spikes", d.leftSpikes);
        s.spikeHeight         = static_cast<SpikeHeight>(
            ReadInt(ini, L, lp + "SpikeHeight", static_cast<int>(d.spikeHeight), 0, static_cast<int>(SpikeHeight::Target)));
        s.spikeMinBoost       = ReadFloat(ini, L, lp + "SpikeMinBoost", d.spikeMinBoost, kMinBoost, kMaxBoost);
        s.spikeMaxBoost       = ReadFloat(ini, L, lp + "SpikeMaxBoost", d.spikeMaxBoost, kMinBoost, kMaxBoost);
        s.spikeMinTarget      = ReadFloat(ini, L, lp + "SpikeMinTarget", d.spikeMinTarget, kMinCps, kMaxCps);
        s.spikeMaxTarget      = ReadFloat(ini, L, lp + "SpikeMaxTarget", d.spikeMaxTarget, kMinCps, kMaxCps);
        s.spikeMinDuration    = ReadFloat(ini, L, lp + "SpikeMinDuration", d.spikeMinDuration, kMinDuration, kMaxDuration);
        s.spikeMaxDuration    = ReadFloat(ini, L, lp + "SpikeMaxDuration", d.spikeMaxDuration, kMinDuration, kMaxDuration);
        s.spikeRamp           = ReadFloat(ini, L, lp + "SpikeRamp", d.spikeRamp, kMinRamp, kMaxRamp);
        s.spikeMinEvery       = ReadFloat(ini, L, lp + "SpikeMinEvery", d.spikeMinEvery, kMinEvery, kMaxEvery);
        s.spikeMaxEvery       = ReadFloat(ini, L, lp + "SpikeMaxEvery", d.spikeMaxEvery, kMinEvery, kMaxEvery);
        s.spikeCooldown       = ReadFloat(ini, L, lp + "SpikeCooldown", d.spikeCooldown, kMinCooldown, kMaxCooldown);
        s.spikeRandom         = ReadBool(ini, L, lp + "SpikeRandom", d.spikeRandom);
        s.spikesOnPlayers     = ReadBool(ini, L, lp + "SpikesOnPlayers", d.spikesOnPlayers);
        s.spikeOpener         = ReadBool(ini, L, lp + "SpikeOpener", d.spikeOpener);
        s.spikeHitSync        = ReadBool(ini, L, lp + "SpikeHitSync", d.spikeHitSync);
        s.spikeCounter        = ReadBool(ini, L, lp + "SpikeCounter", d.spikeCounter);
        s.spikeSyncOffset     = ReadFloat(ini, L, lp + "SpikeSyncOffset", d.spikeSyncOffset, kMinSyncOffset, kMaxSyncOffset);
        s.jitter              = ReadBool(ini, L, lp + "Jitter", d.jitter);
        s.jitterStrength      = ReadFloat(ini, L, lp + "JitterStrength", d.jitterStrength, kMinJitter, kMaxJitter);
        s.inventory           = ReadBool(ini, L, lp + "Inventory", d.inventory);
        s.inventoryMinCps     = ReadFloat(ini, L, lp + "InventoryMinCps", d.inventoryMinCps, kMinCps, kMaxCps);
        s.inventoryMaxCps     = ReadFloat(ini, L, lp + "InventoryMaxCps", d.inventoryMaxCps, kMinCps, kMaxCps);
        s.allowBreakingBlocks = ReadBool(ini, L, lp + "AllowBreakingBlocks", d.allowBreakingBlocks);
        s.leftItemMask        = ReadMask(ini, L, lp + "ItemMask", d.leftItemMask, leftMaskLimit);

        s.rightEnabled        = ReadBool(ini, R, rp + "Enabled", d.rightEnabled);
        s.rightMinCps         = ReadFloat(ini, R, rp + "MinCps", d.rightMinCps, kMinCps, kMaxCps);
        s.rightMaxCps         = ReadFloat(ini, R, rp + "MaxCps", d.rightMaxCps, kMinCps, kMaxCps);
        s.rodMinCps           = ReadFloat(ini, R, rp + "RodMinCps", d.rodMinCps, kMinCps, kMaxCps);
        s.rodMaxCps           = ReadFloat(ini, R, rp + "RodMaxCps", d.rodMaxCps, kMinCps, kMaxCps);
        s.rightItemMask       = ReadMask(ini, R, rp + "ItemMask", d.rightItemMask, rightMaskLimit);

        if (!ReadBool(ini, L, lp + "ItemFilter", true)) s.leftItemMask  = 0;
        if (!ReadBool(ini, R, rp + "ItemFilter", true)) s.rightItemMask = 0;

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
        const std::string& L  = at.left;
        const std::string& R  = at.right;
        const std::string& lp = at.leftPrefix;
        const std::string& rp = at.rightPrefix;

        WriteInt(ini, L, lp + "Enabled", s.leftEnabled);
        WriteFloat(ini, L, lp + "MinCps", s.leftMinCps);
        WriteFloat(ini, L, lp + "MaxCps", s.leftMaxCps);
        WriteInt(ini, L, lp + "Spikes", s.leftSpikes);
        WriteInt(ini, L, lp + "SpikeHeight", static_cast<int>(s.spikeHeight));
        WriteFloat(ini, L, lp + "SpikeMinBoost", s.spikeMinBoost);
        WriteFloat(ini, L, lp + "SpikeMaxBoost", s.spikeMaxBoost);
        WriteFloat(ini, L, lp + "SpikeMinTarget", s.spikeMinTarget);
        WriteFloat(ini, L, lp + "SpikeMaxTarget", s.spikeMaxTarget);
        WriteFloat(ini, L, lp + "SpikeMinDuration", s.spikeMinDuration);
        WriteFloat(ini, L, lp + "SpikeMaxDuration", s.spikeMaxDuration);
        WriteFloat(ini, L, lp + "SpikeRamp", s.spikeRamp);
        WriteFloat(ini, L, lp + "SpikeMinEvery", s.spikeMinEvery);
        WriteFloat(ini, L, lp + "SpikeMaxEvery", s.spikeMaxEvery);
        WriteFloat(ini, L, lp + "SpikeCooldown", s.spikeCooldown);
        WriteInt(ini, L, lp + "SpikeRandom", s.spikeRandom);
        WriteInt(ini, L, lp + "SpikesOnPlayers", s.spikesOnPlayers);
        WriteInt(ini, L, lp + "SpikeOpener", s.spikeOpener);
        WriteInt(ini, L, lp + "SpikeHitSync", s.spikeHitSync);
        WriteInt(ini, L, lp + "SpikeCounter", s.spikeCounter);
        WriteFloat(ini, L, lp + "SpikeSyncOffset", s.spikeSyncOffset);
        WriteInt(ini, L, lp + "Jitter", s.jitter);
        WriteFloat(ini, L, lp + "JitterStrength", s.jitterStrength);
        WriteInt(ini, L, lp + "Inventory", s.inventory);
        WriteFloat(ini, L, lp + "InventoryMinCps", s.inventoryMinCps);
        WriteFloat(ini, L, lp + "InventoryMaxCps", s.inventoryMaxCps);
        WriteInt(ini, L, lp + "AllowBreakingBlocks", s.allowBreakingBlocks);
        WriteInt(ini, L, lp + "ItemMask", s.leftItemMask);

        WriteInt(ini, R, rp + "Enabled", s.rightEnabled);
        WriteFloat(ini, R, rp + "MinCps", s.rightMinCps);
        WriteFloat(ini, R, rp + "MaxCps", s.rightMaxCps);
        WriteFloat(ini, R, rp + "RodMinCps", s.rodMinCps);
        WriteFloat(ini, R, rp + "RodMaxCps", s.rodMaxCps);
        WriteInt(ini, R, rp + "ItemMask", s.rightItemMask);
    }

    void LoadProfiles(const Ini& ini) {
        const Settings defaults;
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
        int active = profiles::kNone;
        const std::vector<profiles::Profile> list = profiles::Snapshot(active);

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
        const Ini ini(platform::ConfigPath());
        const Settings d;

        state::leftKey    = ReadInt(ini, "Left", "Key", 0, 0, 0xFE);
        state::rightKey   = ReadInt(ini, "Right", "Key", 0, 0, 0xFE);
        state::profileKey = ReadInt(ini, "Profiles", "Key", 0, 0, 0xFE);
        state::language   = ReadLanguage(ini);

        state::SetSettings(ReadClicks(ini, kBasePlace, d));

        LoadProfiles(ini);
    }

    void Save() {
        Ini ini(platform::ConfigPath());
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
        WriteClicks(ini, kBasePlace, s);

        SaveProfiles(ini);
        ini.Save();
    }
}
