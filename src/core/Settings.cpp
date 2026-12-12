#include "core/Settings.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <nlohmann/json.hpp>

#include "core/SettingsSchema.h"

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

int ClampInt(int value, int lo, int hi) { return std::max(lo, std::min(hi, value)); }

int OptionCount(const char* options) {
    if (!options) return 0;
    int count = 0;
    const char* cursor = options;
    while (*cursor) {
        ++count;
        cursor += std::char_traits<char>::length(cursor) + 1;
    }
    return count;
}

std::string ColorToText(std::uint32_t color) {
    char buffer[16] = {};
    std::snprintf(buffer, sizeof(buffer), "#%08X", static_cast<unsigned>(color));
    return buffer;
}

bool ColorFromJson(const json& value, std::uint32_t& color) {
    if (value.is_number_unsigned()) {
        color = value.get<std::uint32_t>();
        return true;
    }
    if (value.is_number_integer()) {
        color = static_cast<std::uint32_t>(value.get<long long>());
        return true;
    }
    if (!value.is_string()) return false;

    std::string text = value.get<std::string>();
    if (!text.empty() && text[0] == '#') {
        text.erase(0, 1);
    } else if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.erase(0, 2);
    }
    if (text.size() == 6) text = "FF" + text;
    if (text.size() != 8) return false;

    char* end = nullptr;
    const unsigned long parsed = std::strtoul(text.c_str(), &end, 16);
    if (!end || *end != '\0') return false;
    color = static_cast<std::uint32_t>(parsed);
    return true;
}

bool ReadInt(const json& value, int& out) {
    if (value.is_number_integer()) {
        out = value.get<int>();
        return true;
    }
    if (value.is_number_unsigned()) {
        out = static_cast<int>(value.get<unsigned>());
        return true;
    }
    if (value.is_number_float()) {
        out = static_cast<int>(value.get<double>());
        return true;
    }
    return false;
}

json ToJson(const Settings& s) {
    json j;
    j["schema"] = 3;
    for (std::size_t i = 0; i < kBoolSettingCount; ++i) {
        const BoolSetting& d = kBoolSettings[i];
        j[d.key] = s.*(d.member);
    }
    for (std::size_t i = 0; i < kIntSettingCount; ++i) {
        const IntSetting& d = kIntSettings[i];
        j[d.key] = s.*(d.member);
    }
    for (std::size_t i = 0; i < kColorSettingCount; ++i) {
        const ColorSetting& d = kColorSettings[i];
        j[d.key] = ColorToText(s.*(d.member));
    }
    for (std::size_t i = 0; i < kEnumSettingCount; ++i) {
        const EnumSetting& d = kEnumSettings[i];
        j[d.key] = s.*(d.member);
    }
    j["language"] = s.language;
    j["profileName"] = s.profileName;
    return j;
}

bool HasKnownKey(const json& j) {
    for (std::size_t i = 0; i < kBoolSettingCount; ++i) {
        if (j.contains(kBoolSettings[i].key)) return true;
    }
    for (std::size_t i = 0; i < kIntSettingCount; ++i) {
        if (j.contains(kIntSettings[i].key)) return true;
    }
    for (std::size_t i = 0; i < kColorSettingCount; ++i) {
        if (j.contains(kColorSettings[i].key)) return true;
    }
    for (std::size_t i = 0; i < kEnumSettingCount; ++i) {
        if (j.contains(kEnumSettings[i].key)) return true;
    }
    return j.contains("language") || j.contains("profileName");
}

void FromJson(const json& j, Settings& s) {
    for (std::size_t i = 0; i < kBoolSettingCount; ++i) {
        const BoolSetting& d = kBoolSettings[i];
        if (!j.contains(d.key)) continue;
        const json& value = j[d.key];
        if (value.is_boolean()) {
            s.*(d.member) = value.get<bool>();
        } else if (value.is_number_integer()) {
            s.*(d.member) = value.get<int>() != 0;
        }
    }

    for (std::size_t i = 0; i < kIntSettingCount; ++i) {
        const IntSetting& d = kIntSettings[i];
        if (!j.contains(d.key)) continue;
        int value = s.*(d.member);
        if (ReadInt(j[d.key], value)) s.*(d.member) = ClampInt(value, d.lo, d.hi);
    }

    for (std::size_t i = 0; i < kColorSettingCount; ++i) {
        const ColorSetting& d = kColorSettings[i];
        if (!j.contains(d.key)) continue;
        std::uint32_t value = s.*(d.member);
        if (ColorFromJson(j[d.key], value)) s.*(d.member) = value;
    }

    for (std::size_t i = 0; i < kEnumSettingCount; ++i) {
        const EnumSetting& d = kEnumSettings[i];
        if (!j.contains(d.key)) continue;
        int value = s.*(d.member);
        if (ReadInt(j[d.key], value)) {
            const int count = OptionCount(d.optionsEn);
            if (count > 0) s.*(d.member) = ClampInt(value, 0, count - 1);
        }
    }

    if (j.contains("language") && j["language"].is_string()) {
        std::string language = j["language"].get<std::string>();
        if (language != "en" && language != "ru") language.clear();
        s.language = language;
    }

    if (j.contains("profileName") && j["profileName"].is_string()) {
        std::string name = j["profileName"].get<std::string>();
        if (name.size() > 64) name.resize(64);
        s.profileName = name;
    }
}

void Migrate(Settings& s, int fromSchema) {
    if (fromSchema < 3) {
        s.edge = 0;
        s.edgeInset = 0;
        s.cornerRadius = 0;
        s.fullWidth = true;
        s.matchNativeThickness = true;
        s.contentPadding = 8;
        s.hideNativeTaskbar = true;
        s.restoreTaskbarOnExit = true;
    }
    s.schema = 3;
}

bool WriteFileBytes(const std::wstring& path, const std::string& bytes) {
    std::error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return out.good();
}

bool ReadFileBytes(const std::wstring& path, std::string& bytes) {
    std::ifstream in(fs::path(path), std::ios::binary);
    if (!in) return false;
    bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

}  // namespace

std::wstring SettingsStore::Directory() {
    PWSTR roaming = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)) && roaming) {
        dir = roaming;
    }
    if (roaming) CoTaskMemFree(roaming);
    if (dir.empty()) return L".";
    return dir + L"\\CachyInterface";
}

std::wstring SettingsStore::FilePath() { return Directory() + L"\\settings.json"; }

bool SettingsStore::Load() {
    std::string bytes;
    if (!ReadFileBytes(FilePath(), bytes) || bytes.empty()) return false;
    try {
        json j = json::parse(bytes);
        if (j.contains("settings") && j["settings"].is_object()) j = j["settings"];
        if (!j.is_object()) return false;
        const int fileSchema = j.value("schema", 1);
        Settings loaded;
        FromJson(j, loaded);
        Migrate(loaded, fileSchema);
        data = loaded;
        return true;
    } catch (...) {
        return false;
    }
}

bool SettingsStore::Save() const {
    try {
        std::string bytes = ToJson(data).dump(4);
        return WriteFileBytes(FilePath(), bytes + "\n");
    } catch (...) {
        return false;
    }
}

bool SettingsStore::ExportTo(const std::wstring& path) const {
    try {
        json j;
        j["app"] = "CachyInterface";
        j["format"] = 2;
#ifdef CACHY_VERSION
        j["version"] = CACHY_VERSION;
#else
        j["version"] = "0.1.6";
#endif
        j["edition"] = "Public Beta";
        j["parameters"] = SettingsParameterCount();
        j["settings"] = ToJson(data);
        std::string bytes = j.dump(4);
        return WriteFileBytes(path, bytes + "\n");
    } catch (...) {
        return false;
    }
}

bool SettingsStore::ImportFrom(const std::wstring& path) {
    std::string bytes;
    if (!ReadFileBytes(path, bytes) || bytes.empty()) return false;
    try {
        json j = json::parse(bytes);
        if (j.contains("app") && j["app"].is_string() &&
            j["app"].get<std::string>() != "CachyInterface") {
            return false;
        }
        if (j.contains("settings") && j["settings"].is_object()) j = j["settings"];
        if (!j.is_object() || !HasKnownKey(j)) return false;
        const int fileSchema = j.value("schema", 1);

        Settings loaded;
        FromJson(j, loaded);
        Migrate(loaded, fileSchema);
        data = loaded;
        return true;
    } catch (...) {
        return false;
    }
}
