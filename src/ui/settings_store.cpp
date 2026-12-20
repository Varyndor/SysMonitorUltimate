#include "settings_store.hpp"
#include <windows.h>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <variant>

namespace sysmon::ui {
namespace {
using JsonValue = std::variant<bool, double, std::string>;

class JsonReader {
public:
    explicit JsonReader(std::string_view text) : text_(text) {
        if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB && static_cast<unsigned char>(text_[2]) == 0xBF) {
            text_.remove_prefix(3);
        }
    }

    std::map<std::string, JsonValue> ParseObject() {
        std::map<std::string, JsonValue> result;
        SkipWhitespace();
        if (!Consume('{')) {
            return result;
        }
        while (true) {
            SkipWhitespace();
            if (Consume('}')) {
                break;
            }
            std::string key;
            if (!ParseString(key)) {
                break;
            }
            SkipWhitespace();
            if (!Consume(':')) {
                break;
            }
            SkipWhitespace();
            JsonValue value;
            if (!ParseValue(value)) {
                SkipToNextKey();
                continue;
            }
            result.emplace(std::move(key), std::move(value));
            SkipWhitespace();
            if (Consume(',')) {
                continue;
            }
            Consume('}');
            break;
        }
        return result;
    }

private:
    void SkipToNextKey() {
        bool inString = false;
        int depth = 0;
        while (position_ < text_.size()) {
            const char c = text_[position_++];
            if (inString) {
                if (c == '\\' && position_ < text_.size()) {
                    ++position_;
                } else if (c == '"') {
                    inString = false;
                }
                continue;
            }
            if (c == '"') {
                inString = true;
            } else if (c == '{' || c == '[') {
                ++depth;
            } else if (c == '}' || c == ']') {
                if (depth == 0) {
                    --position_;
                    return;
                }
                --depth;
            } else if (c == ',' && depth == 0) {
                return;
            }
        }
    }

    void SkipWhitespace() {
        while (position_ < text_.size()) {
            const char c = text_[position_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++position_;
            } else {
                break;
            }
        }
    }

    bool Consume(char expected) {
        if (position_ < text_.size() && text_[position_] == expected) {
            ++position_;
            return true;
        }
        return false;
    }

    bool ParseString(std::string& output) {
        if (!Consume('"')) {
            return false;
        }
        while (position_ < text_.size()) {
            const char c = text_[position_++];
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (position_ >= text_.size()) {
                    return false;
                }
                const char escaped = text_[position_++];
                switch (escaped) {
                case '"': output.push_back('"'); break;
                case '\\': output.push_back('\\'); break;
                case '/': output.push_back('/'); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;
                case 'u': {
                    if (position_ + 4 > text_.size()) {
                        return false;
                    }
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char digit = text_[position_++];
                        code <<= 4;
                        if (digit >= '0' && digit <= '9') {
                            code |= static_cast<unsigned>(digit - '0');
                        } else if (digit >= 'a' && digit <= 'f') {
                            code |= static_cast<unsigned>(digit - 'a' + 10);
                        } else if (digit >= 'A' && digit <= 'F') {
                            code |= static_cast<unsigned>(digit - 'A' + 10);
                        } else {
                            return false;
                        }
                    }
                    if (code >= 0xD800 && code <= 0xDBFF && position_ + 6 <= text_.size() &&
                        text_[position_] == '\\' && text_[position_ + 1] == 'u') {
                        unsigned low = 0;
                        bool valid = true;
                        for (int i = 0; i < 4; ++i) {
                            const char digit = text_[position_ + 2 + i];
                            low <<= 4;
                            if (digit >= '0' && digit <= '9') {
                                low |= static_cast<unsigned>(digit - '0');
                            } else if (digit >= 'a' && digit <= 'f') {
                                low |= static_cast<unsigned>(digit - 'a' + 10);
                            } else if (digit >= 'A' && digit <= 'F') {
                                low |= static_cast<unsigned>(digit - 'A' + 10);
                            } else {
                                valid = false;
                                break;
                            }
                        }
                        if (valid && low >= 0xDC00 && low <= 0xDFFF) {
                            position_ += 6;
                            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        }
                    }
                    if (code < 0x80) {
                        output.push_back(static_cast<char>(code));
                    } else if (code < 0x800) {
                        output.push_back(static_cast<char>(0xC0 | (code >> 6)));
                        output.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                    } else if (code < 0x10000) {
                        output.push_back(static_cast<char>(0xE0 | (code >> 12)));
                        output.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                        output.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                    } else {
                        output.push_back(static_cast<char>(0xF0 | (code >> 18)));
                        output.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
                        output.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                        output.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                    }
                    break;
                }
                default: return false;
                }
            } else {
                output.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(double& output) {
        const size_t start = position_;
        while (position_ < text_.size()) {
            const char c = text_[position_];
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
                ++position_;
            } else {
                break;
            }
        }
        if (position_ == start) {
            return false;
        }
        const auto token = text_.substr(start, position_ - start);
        auto result = std::from_chars(token.data(), token.data() + token.size(), output);
        if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) {
            return false;
        }
        return std::isfinite(output);
    }

    bool ParseValue(JsonValue& output) {
        if (position_ >= text_.size()) {
            return false;
        }
        const char c = text_[position_];
        if (c == '"') {
            std::string text;
            if (!ParseString(text)) {
                return false;
            }
            output = std::move(text);
            return true;
        }
        if (text_.substr(position_, 4) == "true") {
            position_ += 4;
            output = true;
            return true;
        }
        if (text_.substr(position_, 5) == "false") {
            position_ += 5;
            output = false;
            return true;
        }
        if (text_.substr(position_, 4) == "null") {
            position_ += 4;
            output = false;
            return true;
        }
        if (c == '{' || c == '[') {
            return SkipComposite();
        }
        double number = 0.0;
        if (!ParseNumber(number)) {
            return false;
        }
        output = number;
        return true;
    }

    bool SkipComposite() {
        const char open = text_[position_];
        const char close = open == '{' ? '}' : ']';
        int depth = 0;
        bool inString = false;
        while (position_ < text_.size()) {
            const char c = text_[position_++];
            if (inString) {
                if (c == '\\' && position_ < text_.size()) {
                    ++position_;
                } else if (c == '"') {
                    inString = false;
                }
                continue;
            }
            if (c == '"') {
                inString = true;
            } else if (c == open) {
                ++depth;
            } else if (c == close) {
                if (--depth == 0) {
                    return true;
                }
            }
        }
        return false;
    }

    std::string_view text_;
    size_t position_{};
};

std::wstring WidenUtf8(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) {
        return {};
    }
    std::wstring output(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), output.data(), count);
    return output;
}

int ClampInt(long long value, int low, int high, int fallback) {
    if (value < low || value > high) {
        return fallback;
    }
    return static_cast<int>(value);
}

double ReadThreshold(const std::map<std::string, JsonValue>& fields, const char* key, double fallback) {
    const auto it = fields.find(key);
    if (it == fields.end()) {
        return fallback;
    }
    const auto* number = std::get_if<double>(&it->second);
    if (!number || !std::isfinite(*number) || *number < 5.0 || *number > 100.0) {
        return fallback;
    }
    return *number;
}

int ReadInt(const std::map<std::string, JsonValue>& fields, const char* key, int low, int high, int fallback) {
    const auto it = fields.find(key);
    if (it == fields.end()) {
        return fallback;
    }
    const auto* number = std::get_if<double>(&it->second);
    if (!number || !std::isfinite(*number) || *number < static_cast<double>(low)-0.5 || *number > static_cast<double>(high)+0.5) {
        return fallback;
    }
    const long long value = static_cast<long long>(std::llround(*number));
    return ClampInt(value, low, high, fallback);
}

bool ReadBool(const std::map<std::string, JsonValue>& fields, const char* key, bool fallback) {
    const auto it = fields.find(key);
    if (it == fields.end()) {
        return fallback;
    }
    if (const auto* value = std::get_if<bool>(&it->second)) {
        return *value;
    }
    return fallback;
}

std::wstring ReadString(const std::map<std::string, JsonValue>& fields, const char* key, std::wstring fallback) {
    const auto it = fields.find(key);
    if (it == fields.end()) {
        return fallback;
    }
    const auto* value = std::get_if<std::string>(&it->second);
    if (!value) {
        return fallback;
    }
    return WidenUtf8(*value);
}

AppSettings ApplyFields(const std::map<std::string, JsonValue>& fields) {
    AppSettings settings = SettingsStore::Defaults();
    settings.dark = ReadBool(fields, "dark", settings.dark);
    settings.interval = ReadInt(fields, "interval", 250, 5000, settings.interval);
    settings.cpuThreshold = ReadThreshold(fields, "CPU", settings.cpuThreshold);
    settings.ramThreshold = ReadThreshold(fields, "RAM", settings.ramThreshold);
    settings.diskThreshold = ReadThreshold(fields, "Disk", settings.diskThreshold);
    settings.compactTopmost = ReadBool(fields, "compactTopmost", settings.compactTopmost);
    settings.alertsNotify = ReadBool(fields, "alertsNotify", settings.alertsNotify);
    auto language = ReadString(fields, "lang", settings.language);
    settings.language = (language == L"en" || language == L"tr") ? language : settings.language;
    settings.width = ReadInt(fields, "width", 320, 10000, settings.width);
    settings.height = ReadInt(fields, "height", 240, 10000, settings.height);
    settings.maximized = ReadBool(fields, "maximized", settings.maximized);
    settings.dpi = ReadInt(fields, "dpi", 48, 960, settings.dpi);
    settings.x = ReadInt(fields, "x", -32000, 32000, INT_MIN);
    settings.y = ReadInt(fields, "y", -32000, 32000, INT_MIN);
    if (settings.x == INT_MIN || settings.y == INT_MIN) {
        settings.x = INT_MIN;
        settings.y = INT_MIN;
    }
    return settings;
}

std::string NarrowUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int count = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0) {
        return {};
    }
    std::string output(static_cast<size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), output.data(), count, nullptr, nullptr);
    return output;
}
} // namespace

AppSettings SettingsStore::Defaults() {
    return AppSettings{};
}

AppSettings SettingsStore::ParseUtf8(std::string_view json) {
    JsonReader reader(json);
    return ApplyFields(reader.ParseObject());
}

AppSettings SettingsStore::Parse(std::wstring_view json) {
    return ParseUtf8(NarrowUtf8(json));
}

AppSettings SettingsStore::Load(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return Defaults();
    }
    std::string raw((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return ParseUtf8(raw);
}

std::wstring SettingsStore::Serialize(const AppSettings& settings) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(12);
    out << "{\n"
        << "  \"dark\": " << (settings.dark ? "true" : "false") << ",\n"
        << "  \"interval\": " << settings.interval << ",\n"
        << "  \"CPU\": " << settings.cpuThreshold << ",\n"
        << "  \"RAM\": " << settings.ramThreshold << ",\n"
        << "  \"Disk\": " << settings.diskThreshold << ",\n"
        << "  \"compactTopmost\": " << (settings.compactTopmost ? "true" : "false") << ",\n"
        << "  \"alertsNotify\": " << (settings.alertsNotify ? "true" : "false") << ",\n"
        << "  \"lang\": \"" << (settings.language == L"en" ? "en" : "tr") << "\",\n"
        << "  \"x\": " << settings.x << ",\n"
        << "  \"y\": " << settings.y << ",\n"
        << "  \"width\": " << settings.width << ",\n"
        << "  \"height\": " << settings.height << ",\n"
        << "  \"dpi\": " << settings.dpi << ",\n"
        << "  \"maximized\": " << (settings.maximized ? "true" : "false") << "\n"
        << "}\n";
    return WidenUtf8(out.str());
}

bool SettingsStore::Save(const std::filesystem::path& file, const AppSettings& settings) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    auto temporary = file;
    temporary += L".tmp";
    const auto text = NarrowUtf8(Serialize(settings));
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out) {
            return false;
        }
    }
    if (MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE) {
        std::error_code ec;
        std::filesystem::remove(temporary, ec);
        return false;
    }
    return true;
}

} // namespace sysmon::ui
