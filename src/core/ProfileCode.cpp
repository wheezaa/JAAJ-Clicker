#include "core/ProfileCode.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "core/Items.h"
#include "core/State.h"

namespace {
    constexpr char    kPrefix[]   = "JAAJ1-";
    constexpr uint8_t kVersion    = 2;
    constexpr uint8_t kOldVersion = 1;
    constexpr float   kFloatScale = 10.0f;
    constexpr char    kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

    struct FloatField {
        float Settings::* field;
        float             lo;
        float             hi;
    };

    using namespace limits;

    constexpr FloatField kFloatFields[] = {
        {&Settings::leftMinCps, kMinCps, kMaxCps},
        {&Settings::leftMaxCps, kMinCps, kMaxCps},
        {&Settings::spikeMinBoost, kMinBoost, kMaxBoost},
        {&Settings::spikeMaxBoost, kMinBoost, kMaxBoost},
        {&Settings::spikeMinTarget, kMinCps, kMaxCps},
        {&Settings::spikeMaxTarget, kMinCps, kMaxCps},
        {&Settings::spikeMinDuration, kMinDuration, kMaxDuration},
        {&Settings::spikeMaxDuration, kMinDuration, kMaxDuration},
        {&Settings::spikeRamp, kMinRamp, kMaxRamp},
        {&Settings::spikeMinEvery, kMinEvery, kMaxEvery},
        {&Settings::spikeMaxEvery, kMinEvery, kMaxEvery},
        {&Settings::spikeCooldown, kMinCooldown, kMaxCooldown},
        {&Settings::spikeSyncOffset, kMinSyncOffset, kMaxSyncOffset},
        {&Settings::jitterStrength, kMinJitter, kMaxJitter},
        {&Settings::inventoryMinCps, kMinCps, kMaxCps},
        {&Settings::inventoryMaxCps, kMinCps, kMaxCps},
        {&Settings::rightMinCps, kMinCps, kMaxCps},
        {&Settings::rightMaxCps, kMinCps, kMaxCps},
        {&Settings::rodMinCps, kMinCps, kMaxCps},
        {&Settings::rodMaxCps, kMinCps, kMaxCps},
        {&Settings::tapDelay, kMinTapDelay, kMaxTapDelay},
        {&Settings::tapDuration, kMinTapDuration, kMaxTapDuration},
        {&Settings::tapChance, kMinTapChance, kMaxTapChance},
        {&Settings::tapRange, kMinTapRange, kMaxTapRange},
        {&Settings::jumpChance, kMinTapChance, kMaxTapChance},
    };

    constexpr bool Settings::* kBoolFields[] = {
        &Settings::leftEnabled, &Settings::leftSpikes,          &Settings::spikeRandom,  &Settings::spikesOnPlayers,
        &Settings::spikeOpener, &Settings::spikeHitSync,        &Settings::spikeCounter, &Settings::jitter,
        &Settings::inventory,   &Settings::allowBreakingBlocks, &Settings::rightEnabled,
    };

    constexpr std::pair<float Settings::*, float Settings::*> kRanges[] = {
        {&Settings::leftMinCps, &Settings::leftMaxCps},
        {&Settings::spikeMinBoost, &Settings::spikeMaxBoost},
        {&Settings::spikeMinTarget, &Settings::spikeMaxTarget},
        {&Settings::spikeMinDuration, &Settings::spikeMaxDuration},
        {&Settings::spikeMinEvery, &Settings::spikeMaxEvery},
        {&Settings::inventoryMinCps, &Settings::inventoryMaxCps},
        {&Settings::rightMinCps, &Settings::rightMaxCps},
        {&Settings::rodMinCps, &Settings::rodMaxCps},
    };

    constexpr int    kHeightBit        = static_cast<int>(std::size(kBoolFields));
    constexpr int    kSprintResetBit   = kHeightBit + 1;
    constexpr int    kJumpResetBit     = kSprintResetBit + 1;
    constexpr int    kOldVersionFlags  = (1 << (kHeightBit + 1)) - 1;
    constexpr size_t kOldVersionFloats = 20;
    constexpr int    kTapModeShift     = 2;
    constexpr int    kTwoBits          = 0x3;

    using Bytes = std::span<const uint8_t>;

    uint16_t Checksum(Bytes bytes) {
        uint32_t hash = 2166136261u;
        for (const uint8_t b : bytes) {
            hash ^= b;
            hash *= 16777619u;
        }
        return static_cast<uint16_t>(hash ^ (hash >> 16));
    }

    void PutU16(std::vector<uint8_t>& out, uint16_t value) {
        out.push_back(static_cast<uint8_t>(value & 0xFF));
        out.push_back(static_cast<uint8_t>(value >> 8));
    }

    class Reader {
    public:
        explicit Reader(Bytes bytes) : bytes_(bytes) {}

        bool U8(uint8_t& value) {
            if (pos_ >= bytes_.size()) return false;
            value = bytes_[pos_++];
            return true;
        }

        bool U16(uint16_t& value) {
            uint8_t lo = 0;
            uint8_t hi = 0;
            if (!U8(lo) || !U8(hi)) return false;
            value = static_cast<uint16_t>(lo | (hi << 8));
            return true;
        }

        bool AtEnd() const { return pos_ == bytes_.size(); }

    private:
        Bytes  bytes_;
        size_t pos_ = 0;
    };

    std::string ToBase64(const std::vector<uint8_t>& bytes) {
        std::string out;
        uint32_t    buffer = 0;
        int         bits   = 0;
        for (const uint8_t b : bytes) {
            buffer = (buffer << 8) | b;
            bits += 8;
            while (bits >= 6) {
                bits -= 6;
                out += kAlphabet[(buffer >> bits) & 0x3F];
            }
        }
        if (bits > 0) out += kAlphabet[(buffer << (6 - bits)) & 0x3F];
        return out;
    }

    std::optional<std::vector<uint8_t>> FromBase64(const std::string& text) {
        std::vector<uint8_t> out;
        uint32_t             buffer = 0;
        int                  bits   = 0;
        for (const char c : text) {
            const char* at = std::find(std::begin(kAlphabet), std::end(kAlphabet) - 1, c);
            if (at == std::end(kAlphabet) - 1) return std::nullopt;
            buffer = (buffer << 6) | static_cast<uint32_t>(at - kAlphabet);
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                out.push_back(static_cast<uint8_t>((buffer >> bits) & 0xFF));
            }
        }
        return out;
    }

    std::string Trim(const std::string& text) {
        const auto first = std::ranges::find_if_not(text, [](unsigned char c) { return std::isspace(c); });
        const auto last =
            std::ranges::find_if_not(std::ranges::reverse_view(text), [](unsigned char c) { return std::isspace(c); });
        return first < last.base() ? std::string(first, last.base()) : std::string();
    }

    bool HasPrefix(const std::string& text) {
        const size_t length = std::size(kPrefix) - 1;
        if (text.size() < length) return false;
        return std::equal(kPrefix, kPrefix + length, text.begin(), [](char a, char b) {
            return std::toupper(static_cast<unsigned char>(a)) == std::toupper(static_cast<unsigned char>(b));
        });
    }
}

namespace profilecode {
    std::string Encode(const profiles::Profile& profile) {
        const Settings&      s = profile.settings;
        std::vector<uint8_t> bytes{kVersion, static_cast<uint8_t>(profile.name.size())};
        bytes.insert(bytes.end(), profile.name.begin(), profile.name.end());

        for (const FloatField& f : kFloatFields)
            PutU16(bytes, static_cast<uint16_t>(static_cast<int16_t>(std::lround(s.*f.field * kFloatScale))));

        uint16_t flags = 0;
        for (int i = 0; i < kHeightBit; ++i)
            if (s.*kBoolFields[i]) flags = static_cast<uint16_t>(flags | (1u << i));
        if (s.spikeHeight == SpikeHeight::Target) flags = static_cast<uint16_t>(flags | (1u << kHeightBit));
        if (s.sprintReset) flags = static_cast<uint16_t>(flags | (1u << kSprintResetBit));
        if (s.jumpReset) flags = static_cast<uint16_t>(flags | (1u << kJumpResetBit));
        PutU16(bytes, flags);
        bytes.push_back(s.leftItemMask);
        bytes.push_back(s.rightItemMask);
        bytes.push_back(
            static_cast<uint8_t>(static_cast<int>(s.latencySource) | (static_cast<int>(s.tapMode) << kTapModeShift)));
        PutU16(bytes, Checksum(bytes));
        return kPrefix + ToBase64(bytes);
    }

    std::optional<profiles::Profile> Decode(const std::string& code) {
        const std::string text = Trim(code);
        if (!HasPrefix(text)) return std::nullopt;
        const auto bytes = FromBase64(text.substr(std::size(kPrefix) - 1));
        if (!bytes || bytes->size() < 4) return std::nullopt;

        const Bytes all(*bytes);
        const Bytes body    = all.first(all.size() - 2);
        const Bytes trailer = all.last(2);
        const auto  stored  = static_cast<uint16_t>(trailer[0] | (trailer[1] << 8));
        if (stored != Checksum(body)) return std::nullopt;

        Reader  in(body);
        uint8_t version    = 0;
        uint8_t nameLength = 0;
        if (!in.U8(version) || (version != kVersion && version != kOldVersion) || !in.U8(nameLength))
            return std::nullopt;

        profiles::Profile profile;
        for (int i = 0; i < nameLength; ++i) {
            uint8_t c = 0;
            if (!in.U8(c)) return std::nullopt;
            profile.name += static_cast<char>(c);
        }
        profile.name = profiles::CleanName(profile.name);

        Settings&    s      = profile.settings;
        const size_t floats = version == kOldVersion ? kOldVersionFloats : std::size(kFloatFields);
        for (const FloatField& f : std::span(kFloatFields).first(floats)) {
            uint16_t raw = 0;
            if (!in.U16(raw)) return std::nullopt;
            s.*f.field = limits::Snap(static_cast<float>(static_cast<int16_t>(raw)) / kFloatScale, f.lo, f.hi);
        }

        uint16_t flags     = 0;
        uint8_t  leftMask  = 0;
        uint8_t  rightMask = 0;
        uint8_t  modes     = 0;
        if (!in.U16(flags) || !in.U8(leftMask) || !in.U8(rightMask)) return std::nullopt;
        if (version == kOldVersion) flags = static_cast<uint16_t>(flags & kOldVersionFlags);
        if (version != kOldVersion && !in.U8(modes)) return std::nullopt;
        if (!in.AtEnd()) return std::nullopt;
        for (int i = 0; i < kHeightBit; ++i) s.*kBoolFields[i] = ((flags >> i) & 1u) != 0;
        s.spikeHeight   = ((flags >> kHeightBit) & 1u) ? SpikeHeight::Target : SpikeHeight::AboveMax;
        s.sprintReset   = ((flags >> kSprintResetBit) & 1u) != 0;
        s.jumpReset     = ((flags >> kJumpResetBit) & 1u) != 0;
        s.latencySource = static_cast<LatencySource>(std::min(modes & kTwoBits, static_cast<int>(LatencySource::Hits)));
        s.tapMode =
            static_cast<TapMode>(std::min((modes >> kTapModeShift) & kTwoBits, static_cast<int>(TapMode::BlockHit)));
        s.leftItemMask  = static_cast<uint8_t>(leftMask & items::MaskLimit(items::kLeftCategories));
        s.rightItemMask = static_cast<uint8_t>(rightMask & items::MaskLimit(items::kRightCategories));

        for (const auto& [lo, hi] : kRanges)
            if (s.*hi < s.*lo) std::swap(s.*lo, s.*hi);
        return profile;
    }
}
