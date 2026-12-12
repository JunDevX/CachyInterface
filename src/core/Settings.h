#pragma once

#include <cstdint>
#include <string>

#include "core/Text.h"

enum class PanelEdge { Bottom = 0, Top = 1, Left = 2, Right = 3 };
enum class ContentAlign { Start = 0, Center = 1, End = 2 };
enum class IconStyle { Blue = 0, White = 1 };
enum class PanelTheme { Graphite = 0, Cachy = 1, Midnight = 2, Frost = 3, Light = 4, Amoled = 5 };
enum class IndicatorStyle { Line = 0, Dot = 1, Pill = 2 };
enum class LabelPosition { Right = 0, Below = 1 };

struct Settings {
    int schema = 3;

    int edge = 0;
    int thickness = 52;
    bool matchNativeThickness = true;
    bool fullWidth = true;
    int panelWidthPercent = 100;
    int panelAnchor = 1;
    int cornerRadius = 0;
    int edgeInset = 0;
    int contentPadding = 8;
    int contentAlign = 0;
    int appSpacing = 6;
    bool startButtonLeading = true;
    int monitorIndex = -1;
    bool reserveWorkArea = true;
    bool alwaysOnTop = true;
    int contentOffsetX = 0;
    int contentOffsetY = 0;

    int theme = 0;
    int opacity = 94;
    bool customBackground = false;
    std::uint32_t colorBackground = 0xFF15171C;
    bool gradient = true;
    int gradientStrength = 22;
    bool customAccent = false;
    std::uint32_t colorAccent = 0xFF2FD4B4;
    bool showBorder = true;
    int borderThickness = 1;
    int borderOpacity = 100;
    bool customBorder = false;
    std::uint32_t colorBorder = 0x33FFFFFF;
    bool showTopHighlight = true;
    int topHighlightOpacity = 30;
    bool accentLine = true;
    int accentLineThickness = 2;
    int accentLineOpacity = 70;
    int accentLineLength = 100;
    bool accentLineCentered = false;
    int hoverOpacity = 16;
    bool customHover = false;
    std::uint32_t colorHover = 0xFFFFFFFF;
    int activeOpacity = 26;
    bool customActive = false;
    std::uint32_t colorActive = 0xFF2FD4B4;
    bool customText = false;
    std::uint32_t colorText = 0xFFECEFF3;
    bool customTextDim = false;
    std::uint32_t colorTextDim = 0x99ECEFF3;
    bool customIndicator = false;
    std::uint32_t colorIndicator = 0xFF2FD4B4;
    bool customClock = false;
    std::uint32_t colorClock = 0xFFECEFF3;
    bool customDate = false;
    std::uint32_t colorDate = 0x99ECEFF3;
    bool customTray = false;
    std::uint32_t colorTray = 0xFFECEFF3;
    int taskButtonRadius = 10;
    bool taskButtonBorder = false;
    int taskButtonBorderOpacity = 40;
    bool taskHoverOutline = false;
    int taskHoverOutlineOpacity = 35;
    bool iconShadow = true;
    int iconShadowOpacity = 35;
    bool dimInactiveIcons = true;
    int inactiveIconOpacity = 80;
    bool animations = true;
    int animationSpeed = 8;
    bool showStartSeparator = true;
    int startSeparatorOpacity = 60;
    bool showClockSeparator = true;
    int clockSeparatorOpacity = 60;
    bool showPinnedShadow = false;
    int pinnedShadowOpacity = 25;

    bool showStartButton = true;
    int iconStyle = 0;
    int startIconSize = 26;
    int startButtonWidth = 44;
    int startHoverOpacity = 22;
    bool startCircle = false;
    bool startShowLabel = false;
    int startLabelMaxChars = 8;
    bool boldStartLabel = false;
    bool startHoverRing = false;

    bool showTaskButtons = true;
    bool showPinned = true;
    int maxPinned = 8;
    int pinnedIconSize = 22;
    int taskIconSize = 22;
    int taskButtonWidth = 44;
    bool autoTaskWidth = true;
    int maxTaskWidth = 190;
    int maxTaskButtons = 24;
    bool showLabels = false;
    int labelPosition = 0;
    int labelMaxChars = 20;
    bool showPinnedLabels = false;
    bool boldTaskLabels = false;
    bool uppercaseTaskLabels = false;
    bool showRunningIndicator = true;
    int indicatorStyle = 0;
    int indicatorThickness = 2;
    int indicatorLength = 46;
    bool indicatorOuter = true;
    bool clickActiveMinimizes = true;
    bool middleClickCloses = true;
    bool doubleClickMaximizes = true;
    bool taskActiveBorder = false;
    bool taskActiveGlow = false;
    bool scrollSwitchesTasks = true;
    int scrollSteps = 1;
    bool showTooltips = true;
    int tooltipDelay = 400;
    int tooltipMaxChars = 64;
    int tooltipOffset = 12;
    bool showPinnedSeparator = true;
    bool showTaskSeparator = true;
    int separatorHeight = 60;
    bool showTaskIcon = true;
    bool showPinnedIcon = true;
    int taskIconPadding = 8;

    bool showClock = true;
    bool showDate = true;
    bool showSeconds = false;
    bool use24Hour = true;
    bool showWeekday = false;
    bool showWeekdayShort = true;
    bool dateShowYear = true;
    int clockWidth = 92;
    int clockFontSize = 14;
    int dateFontSize = 9;
    bool uppercaseClock = false;
    int clockAlign = 2;
    bool boldClock = false;
    bool clockHoverHighlight = true;
    bool clockHoverOutline = false;
    int clockHoverOpacity = 14;
    bool clockClickSettings = true;

    bool showDesktopButton = true;
    bool desktopHoverOutline = false;
    int desktopButtonWidth = 36;
    int desktopHoverOpacity = 18;

    bool showTray = true;
    bool showVolume = true;
    bool showNetwork = true;
    bool showBattery = true;
    bool showBatteryPercent = true;
    int trayIconSize = 14;
    int traySpacing = 8;
    bool trayDivider = true;
    int trayDividerOpacity = 60;
    bool trayClickActions = true;
    bool trayShowMuteState = true;
    bool trayHoverHighlight = true;
    int batteryLowThreshold = 20;
    bool trayBatteryColorCoded = true;

    bool hideNativeTaskbar = true;
    bool restoreTaskbarOnExit = true;
    bool watchTaskbar = true;
    bool hideSecondaryTaskbars = true;
    bool autoHide = false;
    int autoHideDelay = 600;
    int autoHideStrip = 2;
    bool autoHideAnimation = true;
    bool autoHideMaximizedOnly = false;
    bool hideWhenFullscreen = false;
    bool panelEnabled = true;
    bool doubleClickSettings = true;
    bool rightClickMenu = true;
    int refreshInterval = 800;
    bool saveOnChange = true;
    bool showToasts = true;
    int toastDuration = 6000;
    bool confirmReset = true;
    bool startMenuOutsideClick = true;
    bool startMenuEscapeCloses = true;
    bool startMenuWheelScroll = true;

    int menuWidth = 600;
    int menuHeight = 470;
    int menuColumns = 4;
    int menuTileHeight = 84;
    int menuIconSize = 34;
    bool menuShowNames = true;
    int menuOpacity = 97;
    int menuRadius = 16;
    bool menuAnimations = true;
    int menuAnimationSpeed = 8;
    bool menuShowFooter = true;
    bool menuShowSettings = true;
    bool menuShowExit = true;
    bool menuShowHeader = true;
    int menuMaxApps = 320;
    bool menuShowClock = true;
    bool menuShowVersion = true;
    bool menuShowAccentLine = true;
    int menuHeaderHeight = 44;
    int menuPadding = 16;
    int menuHoverOpacity = 22;
    bool menuTextBold = false;
    bool menuCloseOnLaunch = true;
    bool menuShowEscHint = true;

    bool runAtStartup = false;
    bool storeWindowSize = true;
    int settingsWindowWidth = 1180;
    int settingsWindowHeight = 780;
    bool rememberPage = true;
    int lastPage = 0;
    bool showBetaWarning = true;

    std::string language;
    std::string profileName = "Default";
};

class SettingsStore {
public:
    Settings data;

    bool Load();
    bool Save() const;

    bool ExportTo(const std::wstring& path) const;
    bool ImportFrom(const std::wstring& path);

    static std::wstring Directory();
    static std::wstring FilePath();
};
