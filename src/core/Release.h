#pragma once
#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace release {
    struct Version {
        int major = 0;
        int minor = 0;
        int patch = 0;

        auto operator<=>(const Version&) const = default;
    };

    struct Asset {
        std::string url;
        std::string sha256;
        uint64_t    size = 0;
    };

    struct Release {
        Version              version;
        std::string          tag;
        std::string          notes;
        std::optional<Asset> asset;
    };

    std::optional<Version> ParseVersion(std::string_view text);
    std::optional<Release> ParseLatest(std::string_view json, std::string_view assetName);
    std::string            PlainNotes(std::string_view markdown);
}
