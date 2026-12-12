#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace config {
    class Ini {
    public:
        explicit Ini(std::filesystem::path path);

        [[nodiscard]] std::optional<std::string> Get(std::string_view section, std::string_view key) const;
        void                                     Set(std::string_view section, std::string_view key, std::string value);
        void                                     Remove(std::string_view section, std::string_view key);
        void                                     RemoveSection(std::string_view section);
        bool                                     Save() const;

    private:
        struct Entry {
            std::string key;
            std::string value;
        };

        struct Section {
            std::string        name;
            std::vector<Entry> entries;
        };

        [[nodiscard]] const Section* Find(std::string_view name) const;
        Section&                     FindOrAdd(std::string_view name);

        std::filesystem::path path_;
        std::vector<Section>  sections_;
    };

    bool SameName(std::string_view a, std::string_view b);
    bool MoveFileIfMissing(const std::filesystem::path& from, const std::filesystem::path& to);
}
