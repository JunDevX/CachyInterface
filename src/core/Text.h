#pragma once

#include <string>

enum class Lang { En, Ru };

Lang CurrentLanguage();
void SetCurrentLanguage(Lang lang);

// "en" or "ru"
const char* LanguageTag();
void SetLanguageFromTag(const std::string& tag);

// Picks the string for the active language. Both literals are UTF-8.
const char* S(const char* en, const char* ru);

std::wstring ToWide(const std::string& utf8);
std::string ToUtf8(const std::wstring& wide);
