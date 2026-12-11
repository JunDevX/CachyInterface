#include "core/Settings.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <nlohmann/json.hpp>

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

int ClampInt(int value, int lo, int hi) { return std::max(lo, std::min(hi, value)); }

json ToJson(const Settings& s) {
    json j;
    j["schema"] = s.schema;
    j["edge"] = static_cast<int>(s.edge);
    j["thickness"] = s.thickness;
    j["cornerRadius"] = s.cornerRadius;
    j["edgeInset"] = s.edgeInset;
    j["contentPadding"] = s.contentPadding;
    j["contentAlign"] = static_cast<int>(s.contentAlign);
    j["startButtonLeading"] = s.startButtonLeading;
    j["iconStyle"] = static_cast<int>(s.iconStyle);
    j["iconSize"] = s.iconSize;
    j["appSpacing"] = s.appSpacing;
    j["theme"] = static_cast<int>(s.theme);
    j["opacity"] = s.opacity;
    j["showBorder"] = s.showBorder;
    j["showClock"] = s.showClock;
    j["showDate"] = s.showDate;
    j["showDesktopButton"] = s.showDesktopButton;
    j["hideNativeTaskbar"] = s.hideNativeTaskbar;
    j["panelEnabled"] = s.panelEnabled;
    j["runAtStartup"] = s.runAtStartup;
    j["language"] = s.language;
    return j;
}

void FromJson(const json& j, Settings& s) {
    s.schema = j.value("schema", 1);
    s.edge = static_cast<PanelEdge>(ClampInt(j.value("edge", 0), 0, 3));
    s.thickness = ClampInt(j.value("thickness", 56), 32, 140);
    s.cornerRadius = ClampInt(j.value("cornerRadius", 14), 0, 48);
    s.edgeInset = ClampInt(j.value("edgeInset", 8), 0, 48);
    s.contentPadding = ClampInt(j.value("contentPadding", 10), 0, 40);
    s.contentAlign = static_cast<ContentAlign>(ClampInt(j.value("contentAlign", 0), 0, 2));
    s.startButtonLeading = j.value("startButtonLeading", true);
    s.iconStyle = static_cast<IconStyle>(ClampInt(j.value("iconStyle", 0), 0, 1));
    s.iconSize = ClampInt(j.value("iconSize", 26), 16, 48);
    s.appSpacing = ClampInt(j.value("appSpacing", 6), 0, 24);
    s.theme = static_cast<PanelTheme>(ClampInt(j.value("theme", 0), 0, 3));
    s.opacity = ClampInt(j.value("opacity", 96), 40, 100);
    s.showBorder = j.value("showBorder", true);
    s.showClock = j.value("showClock", true);
    s.showDate = j.value("showDate", true);
    s.showDesktopButton = j.value("showDesktopButton", true);
    s.hideNativeTaskbar = j.value("hideNativeTaskbar", false);
    s.panelEnabled = j.value("panelEnabled", true);
    s.runAtStartup = j.value("runAtStartup", false);

    std::string lang = j.value("language", std::string());
    if (lang != "en" && lang != "ru") lang.clear();
    s.language = lang;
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
        FromJson(j, data);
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
        j["format"] = 1;
        j["version"] = "0.1";
        j["edition"] = "Public Beta";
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
        if (j.contains("app") && j["app"].is_string() && j["app"].get<std::string>() != "CachyInterface") {
            return false;
        }
        if (j.contains("settings") && j["settings"].is_object()) j = j["settings"];
        if (!j.is_object()) return false;
        Settings loaded;
        FromJson(j, loaded);
        data = loaded;
        return true;
    } catch (...) {
        return false;
    }
}
