#include "core/Release.h"

#include <charconv>

namespace {
    constexpr int              kMaxDepth     = 64;
    constexpr std::string_view kDigestPrefix = "sha256:";

    class JsonReader {
    public:
        explicit JsonReader(std::string_view text) : text_(text) {}

        bool ReadText(std::string& out) {
            SkipSpace();
            if (Peek() == 'n') return Literal("null");
            return ReadString(out);
        }

        bool ReadUnsigned(uint64_t& out) {
            SkipSpace();
            const char* begin       = text_.data() + pos_;
            const auto [end, error] = std::from_chars(begin, text_.data() + text_.size(), out);
            if (error != std::errc{}) return Skip();
            pos_ += static_cast<size_t>(end - begin);
            return true;
        }

        template <class OnMember>
        bool Members(OnMember&& onMember) {
            if (!Open('{')) return false;
            if (Eat('}')) return Close();
            do {
                std::string key;
                SkipSpace();
                if (!ReadString(key) || !Eat(':') || !onMember(key)) return false;
            } while (Eat(','));
            return Eat('}') && Close();
        }

        template <class OnElement>
        bool Elements(OnElement&& onElement) {
            if (!Open('[')) return false;
            if (Eat(']')) return Close();
            do {
                if (!onElement()) return false;
            } while (Eat(','));
            return Eat(']') && Close();
        }

        bool Skip() {
            SkipSpace();
            switch (Peek()) {
            case '{': return Members([this](const std::string&) { return Skip(); });
            case '[': return Elements([this] { return Skip(); });
            case '"': {
                std::string ignored;
                return ReadString(ignored);
            }
            case 't': return Literal("true");
            case 'f': return Literal("false");
            case 'n': return Literal("null");
            default:  return SkipNumber();
            }
        }

        bool AtEnd() {
            SkipSpace();
            return pos_ == text_.size();
        }

    private:
        [[nodiscard]] char Peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

        void SkipSpace() {
            while (pos_ < text_.size() &&
                   (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\n' || text_[pos_] == '\r'))
                ++pos_;
        }

        bool Eat(char c) {
            SkipSpace();
            if (Peek() != c) return false;
            ++pos_;
            return true;
        }

        bool Open(char c) {
            if (depth_ >= kMaxDepth || !Eat(c)) return false;
            ++depth_;
            return true;
        }

        bool Close() {
            --depth_;
            return true;
        }

        bool Literal(std::string_view word) {
            if (text_.substr(pos_, word.size()) != word) return false;
            pos_ += word.size();
            return true;
        }

        bool SkipNumber() {
            const size_t start = pos_;
            while (pos_ < text_.size() &&
                   std::string_view("+-.0123456789eE").find(text_[pos_]) != std::string_view::npos)
                ++pos_;
            return pos_ > start;
        }

        bool ReadHex4(uint32_t& out) {
            if (pos_ + 4 > text_.size()) return false;
            const char* begin       = text_.data() + pos_;
            const auto [end, error] = std::from_chars(begin, begin + 4, out, 16);
            if (error != std::errc{} || end != begin + 4) return false;
            pos_ += 4;
            return true;
        }

        bool ReadCodePoint(uint32_t& code) {
            if (!ReadHex4(code)) return false;
            if (code < 0xD800 || code > 0xDBFF) return code < 0xDC00 || code > 0xDFFF;
            uint32_t low = 0;
            if (!Literal("\\u") || !ReadHex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
            return true;
        }

        static void AppendUtf8(std::string& out, uint32_t code) {
            if (code < 0x80) {
                out.push_back(static_cast<char>(code));
            } else if (code < 0x800) {
                out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            } else if (code < 0x10000) {
                out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            } else {
                out.push_back(static_cast<char>(0xF0 | (code >> 18)));
                out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            }
        }

        bool ReadEscape(std::string& out) {
            const char c = Peek();
            ++pos_;
            switch (c) {
            case '"':
            case '\\':
            case '/':  out.push_back(c); return true;
            case 'b':  out.push_back('\b'); return true;
            case 'f':  out.push_back('\f'); return true;
            case 'n':  out.push_back('\n'); return true;
            case 'r':  out.push_back('\r'); return true;
            case 't':  out.push_back('\t'); return true;
            case 'u':  {
                uint32_t code = 0;
                if (!ReadCodePoint(code)) return false;
                AppendUtf8(out, code);
                return true;
            }
            default: return false;
            }
        }

        bool ReadString(std::string& out) {
            if (Peek() != '"') return false;
            ++pos_;
            out.clear();
            while (pos_ < text_.size()) {
                const char c = text_[pos_++];
                if (c == '"') return true;
                if (static_cast<unsigned char>(c) < 0x20) return false;
                if (c != '\\')
                    out.push_back(c);
                else if (!ReadEscape(out))
                    return false;
            }
            return false;
        }

        std::string_view text_;
        size_t           pos_   = 0;
        int              depth_ = 0;
    };

    bool IsSha256(std::string_view hex) {
        return hex.size() == 64 && hex.find_first_not_of("0123456789abcdef") == std::string_view::npos;
    }

    bool ReadAsset(JsonReader& reader, std::string_view assetName, std::optional<release::Asset>& found) {
        std::string    name;
        std::string    digest;
        release::Asset asset;
        const bool     ok = reader.Members([&](const std::string& key) {
            if (key == "name") return reader.ReadText(name);
            if (key == "browser_download_url") return reader.ReadText(asset.url);
            if (key == "digest") return reader.ReadText(digest);
            if (key == "size") return reader.ReadUnsigned(asset.size);
            return reader.Skip();
        });
        if (!ok) return false;
        if (name != assetName || !digest.starts_with(kDigestPrefix)) return true;
        asset.sha256 = digest.substr(kDigestPrefix.size());
        if (IsSha256(asset.sha256) && !asset.url.empty() && asset.size > 0) found = std::move(asset);
        return true;
    }
}

namespace release {
    std::optional<Version> ParseVersion(std::string_view text) {
        if (!text.empty() && (text.front() == 'v' || text.front() == 'V')) text.remove_prefix(1);
        Version     version;
        int* const  parts[] = {&version.major, &version.minor, &version.patch};
        const char* cur     = text.data();
        const char* end     = text.data() + text.size();
        for (size_t i = 0; i < 3; ++i) {
            if (i > 0) {
                if (cur == end || *cur != '.') return std::nullopt;
                ++cur;
            }
            if (cur == end || *cur < '0' || *cur > '9') return std::nullopt;
            const auto [next, error] = std::from_chars(cur, end, *parts[i]);
            if (error != std::errc{}) return std::nullopt;
            cur = next;
        }
        if (cur != end) return std::nullopt;
        return version;
    }

    std::optional<Release> ParseLatest(std::string_view json, std::string_view assetName) {
        JsonReader reader(json);
        Release    latest;
        const bool ok = reader.Members([&](const std::string& key) {
            if (key == "tag_name") return reader.ReadText(latest.tag);
            if (key == "body") return reader.ReadText(latest.notes);
            if (key == "assets") return reader.Elements([&] { return ReadAsset(reader, assetName, latest.asset); });
            return reader.Skip();
        });
        if (!ok || !reader.AtEnd()) return std::nullopt;
        const std::optional<Version> version = ParseVersion(latest.tag);
        if (!version) return std::nullopt;
        latest.version = *version;
        latest.notes   = PlainNotes(latest.notes);
        return latest;
    }

    std::string PlainNotes(std::string_view markdown) {
        std::string plain;
        plain.reserve(markdown.size());
        bool lineStart = true;
        for (size_t i = 0; i < markdown.size(); ++i) {
            const char c = markdown[i];
            if (c == '\r') continue;
            if (lineStart && c == '#') {
                while (i + 1 < markdown.size() && (markdown[i + 1] == '#' || markdown[i + 1] == ' ')) ++i;
                continue;
            }
            if (lineStart && (c == '*' || c == '-') && i + 1 < markdown.size() && markdown[i + 1] == ' ') {
                plain += "•";
                lineStart = false;
                continue;
            }
            if (c == '*' && i + 1 < markdown.size() && markdown[i + 1] == '*') {
                ++i;
                continue;
            }
            plain.push_back(c);
            lineStart = c == '\n';
        }
        while (!plain.empty() && (plain.back() == '\n' || plain.back() == ' ')) plain.pop_back();
        return plain;
    }
}
