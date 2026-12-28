#include "config/Clicks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "core/Items.h"

namespace config {
    namespace {
        uint8_t ReadMask(const Ini& ini, const std::string& section, const std::string& key, uint8_t def, int limit) {
            return static_cast<uint8_t>(ReadInt(ini, section, key, def, 0, 0xFF) & limit);
        }

        void SortRange(float& lo, float& hi) {
            if (hi < lo) std::swap(lo, hi);
        }

        float ReadFloat(const Ini& ini, const std::string& section, const std::string& key, float def, float lo,
                        float hi) {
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

        void ReadSpikes(const Ini& ini, const std::string& section, const std::string& prefix, const Settings& d,
                        Settings& s) {
            using namespace limits;
            s.leftSpikes = ReadBool(ini, section, prefix + "Spikes", d.leftSpikes);
            if (ReadBool(ini, section, prefix + "SpikeHeight", false)) {
                const float lo  = ReadFloat(ini, section, prefix + "SpikeMinTarget", kMinCps, kMinCps, kMaxCps);
                const float hi  = ReadFloat(ini, section, prefix + "SpikeMaxTarget", kMinCps, kMinCps, kMaxCps);
                s.spikeMinBoost = BoostAbove(s.leftMaxCps, lo);
                s.spikeMaxBoost = BoostAbove(s.leftMaxCps, hi);
            } else {
                s.spikeMinBoost =
                    ReadFloat(ini, section, prefix + "SpikeMinBoost", d.spikeMinBoost, kMinBoost, kMaxBoost);
                s.spikeMaxBoost =
                    ReadFloat(ini, section, prefix + "SpikeMaxBoost", d.spikeMaxBoost, kMinBoost, kMaxBoost);
            }
            SortRange(s.spikeMinBoost, s.spikeMaxBoost);
        }

        bool HasClicks(const Ini& ini, const Place& at) {
            return ini.Get(at.left, at.leftPrefix + "MinCps").has_value();
        }

        bool ReadHitReset(const Ini& ini, const Place& at, const Settings& d, bool spikes) {
            const std::string& section  = at.left;
            const std::string& prefix   = at.leftPrefix;
            bool               fallback = d.hitReset && !HasClicks(ini, at);
            if (ini.Get(section, prefix + "SpikeHitSync"))
                fallback = spikes && ReadBool(ini, section, prefix + "SpikeHitSync", false);
            return ReadBool(ini, section, prefix + "HitReset", fallback) ||
                   ReadBool(ini, section, prefix + "StrikeBack", false);
        }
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

    bool ReadBool(const Ini& ini, const std::string& section, const std::string& key, bool def) {
        return ReadInt(ini, section, key, def, 0, 1) != 0;
    }

    void WriteText(Ini& ini, const std::string& section, const std::string& key, std::string value) {
        ini.Set(section, key, std::move(value));
    }

    void WriteInt(Ini& ini, const std::string& section, const std::string& key, int value) {
        WriteText(ini, section, key, std::to_string(value));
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
        SortRange(s.leftMinCps, s.leftMaxCps);
        s.cpsLimit = ReadFloat(ini, leftSection, lp + "CpsLimit", d.cpsLimit, kMinLimit, kMaxCps);
        ReadSpikes(ini, leftSection, lp, d, s);
        s.hitReset       = ReadHitReset(ini, at, d, s.leftSpikes);
        s.jitter         = ReadBool(ini, leftSection, lp + "Jitter", d.jitter);
        s.jitterStrength = ReadFloat(ini, leftSection, lp + "JitterStrength", d.jitterStrength, kMinJitter, kMaxJitter);
        s.inventory      = ReadBool(ini, leftSection, lp + "Inventory", d.inventory);
        s.allowBreakingBlocks =
            ReadBool(ini, leftSection, lp + "AllowBreakingBlocks", d.allowBreakingBlocks && !HasClicks(ini, at));
        s.sprintReset  = ReadBool(ini, leftSection, lp + "SprintReset", d.sprintReset);
        s.jumpReset    = ReadBool(ini, leftSection, lp + "JumpReset", d.jumpReset);
        s.leftItemMask = ReadMask(ini, leftSection, lp + "ItemMask", d.leftItemMask, leftMaskLimit);

        s.rightEnabled  = ReadBool(ini, rightSection, rp + "Enabled", d.rightEnabled);
        s.rightMinCps   = ReadFloat(ini, rightSection, rp + "MinCps", d.rightMinCps, kMinCps, kMaxCps);
        s.rightMaxCps   = ReadFloat(ini, rightSection, rp + "MaxCps", d.rightMaxCps, kMinCps, kMaxCps);
        s.rightItemMask = ReadMask(ini, rightSection, rp + "ItemMask", d.rightItemMask, rightMaskLimit);

        SortRange(s.rightMinCps, s.rightMaxCps);
        return s;
    }

    Settings UpgradeDefaults(const Ini& ini, const Place& at, const Settings& s) {
        Settings old;
        old.hitReset            = false;
        old.allowBreakingBlocks = false;
        const bool olderVersion = HasClicks(ini, at) && !ini.Get(at.left, at.leftPrefix + "HitReset");
        return olderVersion && s == old ? Settings{} : s;
    }

    void WriteClicks(Ini& ini, const Place& at, const Settings& s) {
        const std::string& leftSection  = at.left;
        const std::string& rightSection = at.right;
        const std::string& lp           = at.leftPrefix;
        const std::string& rp           = at.rightPrefix;

        WriteInt(ini, leftSection, lp + "Enabled", s.leftEnabled);
        WriteFloat(ini, leftSection, lp + "MinCps", s.leftMinCps);
        WriteFloat(ini, leftSection, lp + "MaxCps", s.leftMaxCps);
        WriteFloat(ini, leftSection, lp + "CpsLimit", s.cpsLimit);
        WriteInt(ini, leftSection, lp + "Spikes", s.leftSpikes);
        WriteFloat(ini, leftSection, lp + "SpikeMinBoost", s.spikeMinBoost);
        WriteFloat(ini, leftSection, lp + "SpikeMaxBoost", s.spikeMaxBoost);
        WriteInt(ini, leftSection, lp + "HitReset", s.hitReset);
        ini.Remove(leftSection, lp + "SpikeHeight");
        ini.Remove(leftSection, lp + "StrikeBack");
        WriteInt(ini, leftSection, lp + "Jitter", s.jitter);
        WriteFloat(ini, leftSection, lp + "JitterStrength", s.jitterStrength);
        WriteInt(ini, leftSection, lp + "Inventory", s.inventory);
        WriteInt(ini, leftSection, lp + "AllowBreakingBlocks", s.allowBreakingBlocks);
        WriteInt(ini, leftSection, lp + "SprintReset", s.sprintReset);
        WriteInt(ini, leftSection, lp + "JumpReset", s.jumpReset);
        WriteInt(ini, leftSection, lp + "ItemMask", s.leftItemMask);

        WriteInt(ini, rightSection, rp + "Enabled", s.rightEnabled);
        WriteFloat(ini, rightSection, rp + "MinCps", s.rightMinCps);
        WriteFloat(ini, rightSection, rp + "MaxCps", s.rightMaxCps);
        WriteInt(ini, rightSection, rp + "ItemMask", s.rightItemMask);
    }
}
