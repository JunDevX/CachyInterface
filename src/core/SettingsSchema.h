#pragma once

#include <cstddef>
#include <cstdint>

#include "core/Settings.h"

enum SettingsPage {
    PageTaskbar = 0,
    PageAppearance = 1,
    PageTasks = 2,
    PageClock = 3,
    PageBehaviour = 4,
    PageMenu = 5,
    PageSystem = 6,
    PageProfiles = 7,
    PageAbout = 8,
    PageCount = 9
};

enum SettingSection {
    SecPlacement = 0,
    SecPanelShape,
    SecStartButton,
    SecPanelColor,
    SecTextColor,
    SecButtons,
    SecEffects,
    SecTaskButtons,
    SecTaskLook,
    SecTaskIndicators,
    SecTaskBehaviour,
    SecClock,
    SecTray,
    SecDesktop,
    SecIntegration,
    SecAutoHide,
    SecInteraction,
    SecFeedback,
    SecMenuSize,
    SecMenuLook,
    SecMenuContent,
    SecStartup,
    SecWindow,
    SecStorage,
    SecCount
};

struct BoolSetting {
    const char* key;
    int page;
    int section;
    const char* en;
    const char* ru;
    bool Settings::*member;
};

struct IntSetting {
    const char* key;
    int page;
    int section;
    const char* en;
    const char* ru;
    int Settings::*member;
    int lo;
    int hi;
    const char* formatEn;
    const char* formatRu;
};

struct ColorSetting {
    const char* key;
    int page;
    int section;
    const char* en;
    const char* ru;
    std::uint32_t Settings::*member;
};

struct EnumSetting {
    const char* key;
    int page;
    int section;
    const char* en;
    const char* ru;
    int Settings::*member;
    const char* optionsEn;
    const char* optionsRu;
};

extern const BoolSetting kBoolSettings[];
extern const IntSetting kIntSettings[];
extern const ColorSetting kColorSettings[];
extern const EnumSetting kEnumSettings[];

extern const std::size_t kBoolSettingCount;
extern const std::size_t kIntSettingCount;
extern const std::size_t kColorSettingCount;
extern const std::size_t kEnumSettingCount;

std::size_t SettingsParameterCount();
const char* SettingsPageName(int page);
const char* SettingsPageSubtitle(int page);
const char* SettingsSectionName(int section);
