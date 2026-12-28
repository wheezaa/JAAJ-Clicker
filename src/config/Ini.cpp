#include "config/Ini.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>
#include <utility>

namespace {
    constexpr std::string_view kUtf8Mark = "\xEF\xBB\xBF";

    std::string_view Trim(std::string_view text) {
        const size_t first = text.find_first_not_of(" \t\r");
        if (first == std::string_view::npos) return {};
        const size_t last = text.find_last_not_of(" \t\r");
        return text.substr(first, last - first + 1);
    }
}

namespace config {
    bool SameName(std::string_view a, std::string_view b) {
        return std::ranges::equal(a, b, [](char x, char y) {
            return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
        });
    }

    Ini::Ini(std::filesystem::path path) : path_(std::move(path)) {
        std::ifstream file(path_, std::ios::binary);
        Section*      current = nullptr;
        for (std::string raw; std::getline(file, raw);) {
            std::string_view line = raw;
            if (line.starts_with(kUtf8Mark)) line.remove_prefix(kUtf8Mark.size());
            line = Trim(line);
            if (line.empty() || line.front() == ';' || line.front() == '#') continue;
            if (line.front() == '[') {
                const size_t close = line.find(']');
                current = close == std::string_view::npos ? nullptr : &FindOrAdd(Trim(line.substr(1, close - 1)));
                continue;
            }
            const size_t equals = line.find('=');
            if (!current || equals == std::string_view::npos) continue;
            const std::string_view key = Trim(line.substr(0, equals));
            if (!key.empty())
                current->entries.push_back({std::string(key), std::string(Trim(line.substr(equals + 1)))});
        }
    }

    std::optional<std::string> Ini::Get(std::string_view section, std::string_view key) const {
        const Section* found = Find(section);
        if (!found) return std::nullopt;
        for (const Entry& entry : found->entries)
            if (SameName(entry.key, key)) return entry.value;
        return std::nullopt;
    }

    void Ini::Set(std::string_view section, std::string_view key, std::string value) {
        Section& target = FindOrAdd(section);
        for (Entry& entry : target.entries) {
            if (SameName(entry.key, key)) {
                entry.value = std::move(value);
                return;
            }
        }
        target.entries.push_back({std::string(key), std::move(value)});
    }

    void Ini::Remove(std::string_view section, std::string_view key) {
        for (Section& target : sections_)
            if (SameName(target.name, section))
                std::erase_if(target.entries, [&](const Entry& entry) { return SameName(entry.key, key); });
    }

    void Ini::RemoveSection(std::string_view section) {
        std::erase_if(sections_, [&](const Section& target) { return SameName(target.name, section); });
    }

    bool Ini::Save() const {
        std::error_code error;
        if (path_.has_parent_path()) std::filesystem::create_directories(path_.parent_path(), error);

        std::filesystem::path temp = path_;
        temp += ".tmp";
        {
            std::ofstream file(temp, std::ios::binary | std::ios::trunc);
            if (!file) return false;
            bool first = true;
            for (const Section& section : sections_) {
                if (section.entries.empty()) continue;
                if (!first) file << '\n';
                first = false;
                file << '[' << section.name << "]\n";
                for (const Entry& entry : section.entries) file << entry.key << '=' << entry.value << '\n';
            }
            if (!file.flush()) return false;
        }
        std::filesystem::rename(temp, path_, error);
        if (!error) return true;
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    }

    bool MoveFileIfMissing(const std::filesystem::path& from, const std::filesystem::path& to) {
        std::error_code error;
        if (from.empty() || to.empty() || std::filesystem::exists(to, error) || !std::filesystem::exists(from, error))
            return false;
        if (to.has_parent_path()) std::filesystem::create_directories(to.parent_path(), error);
        if (!std::filesystem::copy_file(from, to, error)) return false;
        std::filesystem::remove(from, error);
        return true;
    }

    const Ini::Section* Ini::Find(std::string_view name) const {
        for (const Section& section : sections_)
            if (SameName(section.name, name)) return &section;
        return nullptr;
    }

    Ini::Section& Ini::FindOrAdd(std::string_view name) {
        for (Section& section : sections_)
            if (SameName(section.name, name)) return section;
        sections_.push_back({std::string(name), {}});
        return sections_.back();
    }
}
