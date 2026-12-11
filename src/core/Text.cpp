#include "core/Text.h"

#include <windows.h>

namespace {

Lang g_lang = Lang::En;

}  // namespace

Lang CurrentLanguage() { return g_lang; }

void SetCurrentLanguage(Lang lang) { g_lang = lang; }

const char* LanguageTag() { return g_lang == Lang::Ru ? "ru" : "en"; }

void SetLanguageFromTag(const std::string& tag) {
    g_lang = (tag == "ru") ? Lang::Ru : Lang::En;
}

const char* S(const char* en, const char* ru) {
    return g_lang == Lang::Ru ? ru : en;
}

std::wstring ToWide(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (size <= 0) return std::wstring();
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), size);
    return out;
}

std::string ToUtf8(const std::wstring& wide) {
    if (wide.empty()) return std::string();
    int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr,
                                   nullptr);
    if (size <= 0) return std::string();
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), size, nullptr, nullptr);
    return out;
}
