#include "ui/SettingsWindow.h"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "imgui.h"

#include "core/App.h"
#include "core/SettingsSchema.h"
#include "core/Text.h"
#include "resource.h"
#include "ui/Theme.h"

namespace {

const ImVec4 kAccent(0.184f, 0.878f, 0.760f, 1.0f);
const ImVec4 kAccentSoft(0.184f, 0.878f, 0.760f, 0.14f);
const ImVec4 kCardBg(0.055f, 0.071f, 0.094f, 1.0f);
const ImVec4 kCardBorder(1.0f, 1.0f, 1.0f, 0.06f);
const ImVec4 kSidebarBg(0.031f, 0.043f, 0.059f, 1.0f);

enum RowType { RowBool = 0, RowInt = 1, RowColor = 2, RowEnum = 3 };

struct RowRef {
    int type = RowBool;
    size_t index = 0;
    int section = 0;
};

std::wstring LowerText(std::wstring text) {
    if (!text.empty()) CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

int PageSettingCount(int page) {
    int count = 0;
    for (std::size_t i = 0; i < kBoolSettingCount; ++i) count += kBoolSettings[i].page == page ? 1 : 0;
    for (std::size_t i = 0; i < kIntSettingCount; ++i) count += kIntSettings[i].page == page ? 1 : 0;
    for (std::size_t i = 0; i < kColorSettingCount; ++i) count += kColorSettings[i].page == page ? 1 : 0;
    for (std::size_t i = 0; i < kEnumSettingCount; ++i) count += kEnumSettings[i].page == page ? 1 : 0;
    return count;
}

std::vector<RowRef> CollectRows(int page) {
    std::vector<RowRef> rows;
    for (size_t i = 0; i < kBoolSettingCount; ++i) {
        if (kBoolSettings[i].page == page) rows.push_back({RowBool, i, kBoolSettings[i].section});
    }
    for (size_t i = 0; i < kIntSettingCount; ++i) {
        if (kIntSettings[i].page == page) rows.push_back({RowInt, i, kIntSettings[i].section});
    }
    for (size_t i = 0; i < kColorSettingCount; ++i) {
        if (kColorSettings[i].page == page) rows.push_back({RowColor, i, kColorSettings[i].section});
    }
    for (size_t i = 0; i < kEnumSettingCount; ++i) {
        if (kEnumSettings[i].page == page) rows.push_back({RowEnum, i, kEnumSettings[i].section});
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const RowRef& a, const RowRef& b) { return a.section < b.section; });
    return rows;
}

float RowHeight(int type, float scale) {
    switch (type) {
        case RowInt:
            return 78.0f * scale;
        case RowColor:
            return 48.0f * scale;
        case RowEnum:
            return 52.0f * scale;
        case RowBool:
        default:
            return 46.0f * scale;
    }
}

ImU32 ToImU32(const Gdiplus::Color& color, int alpha = 255) {
    return IM_COL32(color.GetR(), color.GetG(), color.GetB(), alpha);
}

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

}  // namespace

void SettingsWindow::DrawBackground() {
    const Settings& settings = App::Instance().S();
    const theme::Palette palette = theme::PaletteFor(settings);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float sc = scale_;

    draw->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), size, IM_COL32(10, 14, 20, 255),
                                  IM_COL32(11, 16, 23, 255), IM_COL32(8, 11, 16, 255),
                                  IM_COL32(8, 11, 16, 255));
    const ImU32 glow = ToImU32(palette.accent, 12);
    draw->AddCircleFilled(ImVec2(size.x * 0.84f, -30.0f * sc), 290.0f * sc, glow, 64);
    draw->AddCircleFilled(ImVec2(size.x * 0.84f, -30.0f * sc), 160.0f * sc, ToImU32(palette.accent, 10), 64);
}

void SettingsWindow::DrawSidebar(float width) {
    (void)width;
    const float sc = scale_;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();

    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), ImGui::GetColorU32(kSidebarBg));
    draw->AddLine(ImVec2(origin.x + size.x - 1.0f, origin.y), ImVec2(origin.x + size.x - 1.0f, origin.y + size.y),
                  IM_COL32(255, 255, 255, 14));

    if (logoBlue_) {
        ImGui::Image((ImTextureID)logoBlue_, ImVec2(34.0f * sc, 34.0f * sc));
        ImGui::SameLine(0.0f, 11.0f * sc);
    }

    ImGui::BeginGroup();
    if (fontBold_) ImGui::PushFont(fontBold_);
    ImGui::TextUnformatted("CachyInterface");
    if (fontBold_) ImGui::PopFont();
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::TextDisabled("v%s · %s", CACHY_VERSION, S("Public Beta", "Публичная бета"));
    if (fontSmall_) ImGui::PopFont();
    ImGui::EndGroup();

    ImGui::Dummy(ImVec2(0.0f, 14.0f * sc));

    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.075f, 0.094f, 0.118f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.094f, 0.118f, 0.149f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * sc);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##search", S("Search settings", "Поиск настроек"), search_, sizeof(search_))) {
        resetScroll_ = true;
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    if (search_[0] != '\0') {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.06f));
        if (ImGui::Button(S("Clear search", "Очистить поиск"), ImVec2(-1.0f, 26.0f * sc))) search_[0] = '\0';        ImGui::PopStyleColor(2);
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * sc));

    for (int page = 0; page < PageCount; ++page) {
        const int count = page == PageProfiles ? static_cast<int>(SettingsParameterCount()) : PageSettingCount(page);
        NavItem(page, SettingsPageName(page), page, count);
    }

    const float footerHeight = 118.0f * sc;
    const float remaining = ImGui::GetContentRegionAvail().y - footerHeight;
    if (remaining > 0.0f) ImGui::Dummy(ImVec2(0.0f, remaining));

    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::TextDisabled("%s", S("LANGUAGE", "ЯЗЫК"));
    if (fontSmall_) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));

    const bool russian = CurrentLanguage() == Lang::Ru;
    const float languageWidth = (ImGui::GetContentRegionAvail().x - 6.0f * sc) * 0.5f;
    auto languageButton = [&](const char* label, const char* tag, bool active) {
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, kAccentSoft);
            ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
        }
        if (ImGui::Button(label, ImVec2(languageWidth, 30.0f * sc))) App::Instance().SetLanguage(tag);
        if (active) ImGui::PopStyleColor(2);
    };
    languageButton("English", "en", !russian);
    ImGui::SameLine(0.0f, 6.0f * sc);
    languageButton("Русский", "ru", russian);

    ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::TextDisabled("%s", S("Changes apply instantly", "Изменения применяются сразу"));
    if (fontSmall_) ImGui::PopFont();
}

void SettingsWindow::NavItem(int page, const char* label, int icon, int count) {
    const float sc = scale_;
    ImGui::PushID(page);

    const ImVec2 position = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 38.0f * sc;
    const ImVec2 maximum(position.x + width, position.y + height);
    const bool selected = (page_ == page && search_[0] == '\0');
    const bool hovered = ImGui::IsMouseHoveringRect(position, maximum);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (selected) {
        draw->AddRectFilled(position, maximum, IM_COL32(47, 212, 180, 24), 10.0f * sc);
        draw->AddRectFilled(position, ImVec2(position.x + 3.0f * sc, maximum.y), IM_COL32(47, 212, 180, 255),
                            1.5f * sc);
    } else if (hovered) {
        draw->AddRectFilled(position, maximum, IM_COL32(255, 255, 255, 12), 10.0f * sc);
    }

    const ImU32 iconColor = selected ? IM_COL32(47, 212, 180, 255) : IM_COL32(139, 152, 169, 255);
    DrawNavIcon(draw, icon, ImVec2(position.x + 19.0f * sc, position.y + height * 0.5f), 15.0f * sc, iconColor);

    if (fontRegular_) {
        draw->AddText(fontRegular_, 14.0f * sc,
                      ImVec2(position.x + 36.0f * sc, position.y + (height - 15.0f * sc) * 0.5f),
                      selected ? IM_COL32(236, 245, 250, 255) : IM_COL32(196, 206, 217, 255), label);
    }

    if (count > 0) {
        char buffer[16] = {};
        snprintf(buffer, sizeof(buffer), "%d", count);
        if (fontSmall_) ImGui::PushFont(fontSmall_);
        const ImVec2 textSize = ImGui::CalcTextSize(buffer);
        const float badgeWidth = std::max(24.0f * sc, textSize.x + 10.0f * sc);
        const ImVec2 badgeMin(maximum.x - badgeWidth - 6.0f * sc, position.y + (height - 18.0f * sc) * 0.5f);
        const ImVec2 badgeMax(maximum.x - 6.0f * sc, badgeMin.y + 18.0f * sc);
        draw->AddRectFilled(badgeMin, badgeMax,
                            selected ? IM_COL32(47, 212, 180, 34) : IM_COL32(255, 255, 255, 10), 7.0f * sc);
        if (fontSmall_) {
            draw->AddText(fontSmall_, 10.5f * sc, ImVec2(badgeMin.x + 5.0f * sc, badgeMin.y + 2.0f * sc),
                          selected ? IM_COL32(47, 212, 180, 255) : IM_COL32(139, 152, 169, 255), buffer);
        }
        if (fontSmall_) ImGui::PopFont();
    }

    ImGui::InvisibleButton("##nav", ImVec2(width, height));
    if (ImGui::IsItemClicked()) {
        page_ = page;
        search_[0] = '\0';
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));
    ImGui::PopID();
}

void SettingsWindow::DrawNavIcon(ImDrawList* drawList, int icon, ImVec2 center, float size, unsigned int color) {
    const float half = size * 0.5f;
    const float line = std::max(1.2f, size * 0.09f);
    switch (icon) {
        case 0: {
            const ImVec2 min(center.x - half, center.y - half * 0.45f);
            const ImVec2 max(center.x + half, center.y + half * 0.75f);
            drawList->AddRect(min, max, color, 3.0f, 0, line);
            for (int i = -1; i <= 1; ++i) {
                drawList->AddCircleFilled(ImVec2(center.x + i * size * 0.24f, center.y + half * 0.15f),
                                          size * 0.06f, color);
            }
            break;
        }
        case 1: {
            drawList->AddCircle(center, half * 0.78f, color, 0, line);
            drawList->AddCircleFilled(ImVec2(center.x + half * 0.28f, center.y - half * 0.28f), size * 0.13f,
                                      color);
            drawList->AddLine(ImVec2(center.x - half * 0.55f, center.y + half * 0.55f),
                              ImVec2(center.x + half * 0.55f, center.y - half * 0.55f), color, line);
            break;
        }
        case 2: {
            drawList->AddRectFilled(ImVec2(center.x - half, center.y - half * 0.55f),
                                    ImVec2(center.x - half * 0.1f, center.y + half * 0.55f), color, 2.0f);
            drawList->AddRectFilled(ImVec2(center.x + half * 0.05f, center.y - half * 0.55f),
                                    ImVec2(center.x + half, center.y + half * 0.55f), color, 2.0f);
            break;
        }
        case 3: {
            drawList->AddCircle(center, half * 0.8f, color, 0, line);
            drawList->AddLine(center, ImVec2(center.x, center.y - half * 0.45f), color, line);
            drawList->AddLine(center, ImVec2(center.x + half * 0.42f, center.y + half * 0.22f), color, line);
            break;
        }
        case 4: {
            drawList->AddCircle(center, half * 0.35f, color, 0, line);
            for (int i = 0; i < 8; ++i) {
                const float angle = static_cast<float>(i) * 3.14159265f / 4.0f;
                const ImVec2 start(center.x + std::cos(angle) * half * 0.55f,
                                   center.y + std::sin(angle) * half * 0.55f);
                const ImVec2 end(center.x + std::cos(angle) * half * 0.9f,
                                 center.y + std::sin(angle) * half * 0.9f);
                drawList->AddLine(start, end, color, line);
            }
            break;
        }
        case 5: {
            const float gap = size * 0.1f;
            const float box = (size - gap) * 0.5f;
            for (int y = 0; y < 2; ++y) {
                for (int x = 0; x < 2; ++x) {
                    const ImVec2 min(center.x - half + x * (box + gap), center.y - half + y * (box + gap));
                    drawList->AddRectFilled(min, ImVec2(min.x + box, min.y + box), color, 2.0f);
                }
            }
            break;
        }
        case 6: {
            for (int i = 0; i < 3; ++i) {
                const float y = center.y - half * 0.65f + i * half * 0.65f;
                drawList->AddLine(ImVec2(center.x - half * 0.85f, y), ImVec2(center.x + half * 0.85f, y), color,
                                  line * 0.9f);
                drawList->AddCircleFilled(ImVec2(center.x + (i == 1 ? -half * 0.25f : half * 0.3f), y),
                                          size * 0.11f, color);
            }
            break;
        }
        case 7: {
            drawList->AddRect(ImVec2(center.x - half * 0.65f, center.y - half * 0.85f),
                              ImVec2(center.x + half * 0.65f, center.y + half * 0.85f), color, 2.0f, 0, line);
            for (int i = 0; i < 3; ++i) {
                const float y = center.y - half * 0.35f + i * half * 0.45f;
                drawList->AddLine(ImVec2(center.x - half * 0.4f, y), ImVec2(center.x + half * 0.4f, y), color,
                                  line * 0.8f);
            }
            break;
        }
        case 8:
        default: {
            drawList->AddCircle(center, half * 0.82f, color, 0, line);
            drawList->AddCircleFilled(ImVec2(center.x, center.y - half * 0.35f), size * 0.07f, color);
            drawList->AddLine(ImVec2(center.x, center.y - half * 0.05f), ImVec2(center.x, center.y + half * 0.45f),
                              color, line);
            break;
        }
    }
}

void SettingsWindow::DrawContent(float width, float height) {
    (void)width;
    (void)height;

    if (search_[0] != '\0') {
        DrawSearchResults();
    } else if (page_ == PageProfiles) {
        DrawProfilesPage();
    } else if (page_ == PageAbout) {
        DrawAboutPage();
    } else {
        DrawPage(page_);
    }

    if (!App::Instance().S().saveOnChange) {
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale_));
        ImGui::Separator();
        ImGui::TextDisabled("%s", S("Automatic saving is off.", "Автоматическое сохранение выключено."));
        ImGui::SameLine();
        if (ImGui::Button(S("Save now", "Сохранить сейчас"), ImVec2(140.0f * scale_, 32.0f * scale_))) {
            App::Instance().SaveNow();
            App::Instance().Notify(S("Settings saved.", "Настройки сохранены."));
        }
    }
}

void SettingsWindow::PageHeader(int page, int count) {
    const float sc = scale_;
    if (fontTitle_) ImGui::PushFont(fontTitle_);
    ImGui::TextUnformatted(SettingsPageName(page));
    if (fontTitle_) ImGui::PopFont();

    if (count > 0) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
        ImGui::Text("%d", count);
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 4.0f * sc);
        ImGui::TextDisabled("%s", S("parameters", "параметров"));
    }

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.525f, 0.588f, 0.647f, 1.0f));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(SettingsPageSubtitle(page));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));
}

void SettingsWindow::SectionTitle(const char* title) {
    const float sc = scale_;
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.525f, 0.588f, 0.647f, 1.0f));
    ImGui::TextUnformatted(ToUtf8(theme::Uppercase(ToWide(title))).c_str());
    ImGui::PopStyleColor();
    if (fontSmall_) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
}

void SettingsWindow::DrawPage(int page) {
    const float sc = scale_;
    PageHeader(page, PageSettingCount(page));

    if (page == PageTaskbar || page == PageAppearance) {
        DrawPreview();
        ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));
    }

    const std::vector<RowRef> rows = CollectRows(page);
    if (rows.empty()) {
        ImGui::TextDisabled("%s", S("No parameters on this page.", "На этой странице нет параметров."));
        return;
    }

    size_t index = 0;
    while (index < rows.size()) {
        const int section = rows[index].section;
        size_t end = index;
        float contentHeight = 0.0f;
        while (end < rows.size() && rows[end].section == section) {
            contentHeight += RowHeight(rows[end].type, sc);
            ++end;
        }
        contentHeight += static_cast<float>(end - index) * 8.0f * sc;
        const float cardHeight = 14.0f * sc * 2.0f + 24.0f * sc + contentHeight;

        ImGui::PushID(page * 100 + section);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
        ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
        ImGui::BeginChild("##card", ImVec2(0.0f, cardHeight), true, ImGuiWindowFlags_NoScrollbar);
        SectionTitle(SettingsSectionName(section));
        for (size_t i = index; i < end; ++i) {
            const RowRef& row = rows[i];
            switch (row.type) {
                case RowBool:
                    DrawBoolRow(kBoolSettings[row.index]);
                    break;
                case RowInt:
                    DrawIntRow(kIntSettings[row.index]);
                    break;
                case RowColor:
                    DrawColorRow(kColorSettings[row.index]);
                    break;
                case RowEnum:
                default:
                    DrawEnumRow(kEnumSettings[row.index]);
                    break;
            }
            if (i + 1 < end) ImGui::Separator();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        ImGui::PopID();
        ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));
        index = end;
    }
}

void SettingsWindow::DrawSearchResults() {
    const float sc = scale_;

    std::vector<RowRef> matches;
    for (int page = 0; page <= PageSystem; ++page) {
        for (const RowRef& row : CollectRows(page)) {
            const char* en = "";
            const char* ru = "";
            switch (row.type) {
                case RowBool:
                    en = kBoolSettings[row.index].en;
                    ru = kBoolSettings[row.index].ru;
                    break;
                case RowInt:
                    en = kIntSettings[row.index].en;
                    ru = kIntSettings[row.index].ru;
                    break;
                case RowColor:
                    en = kColorSettings[row.index].en;
                    ru = kColorSettings[row.index].ru;
                    break;
                case RowEnum:
                    en = kEnumSettings[row.index].en;
                    ru = kEnumSettings[row.index].ru;
                    break;
                default:
                    break;
            }
            if (MatchesSearch(en, ru)) matches.push_back(row);
        }
    }

    if (fontTitle_) ImGui::PushFont(fontTitle_);
    ImGui::TextUnformatted(S("Search", "Поиск"));
    if (fontTitle_) ImGui::PopFont();
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    ImGui::Text("%d", static_cast<int>(matches.size()));
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 4.0f * sc);
    ImGui::TextDisabled("%s", S("parameters found", "параметров найдено"));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.525f, 0.588f, 0.647f, 1.0f));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(S("Results from every settings page. Clear the search field to return to navigation.",
                             "Результаты со всех страниц настроек. Очистите поле поиска, чтобы вернуться к разделам."));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));

    if (matches.empty()) {
        ImGui::TextDisabled("%s", S("Nothing matches this query.", "По этому запросу ничего не найдено."));
        return;
    }

    float contentHeight = 0.0f;
    int lastSection = -1;
    for (const RowRef& row : matches) {
        if (row.section != lastSection) {
            contentHeight += 24.0f * sc;
            lastSection = row.section;
        }
        contentHeight += RowHeight(row.type, sc) + 8.0f * sc;
    }
    const float cardHeight = 14.0f * sc * 2.0f + contentHeight;

    ImGui::PushID("search-results");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##card", ImVec2(0.0f, cardHeight), true, ImGuiWindowFlags_NoScrollbar);

    lastSection = -1;
    for (size_t i = 0; i < matches.size(); ++i) {
        const RowRef& row = matches[i];
        if (row.section != lastSection) {
            SectionTitle(SettingsSectionName(row.section));
            lastSection = row.section;
        }
        switch (row.type) {
            case RowBool:
                DrawBoolRow(kBoolSettings[row.index]);
                break;
            case RowInt:
                DrawIntRow(kIntSettings[row.index]);
                break;
            case RowColor:
                DrawColorRow(kColorSettings[row.index]);
                break;
            case RowEnum:
            default:
                DrawEnumRow(kEnumSettings[row.index]);
                break;
        }
        if (i + 1 < matches.size()) ImGui::Separator();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::PopID();
}

bool SettingsWindow::DrawBoolRow(const BoolSetting& setting) {
    const float sc = scale_;
    ImGui::PushID(setting.key);

    const char* label = CurrentLanguage() == Lang::Ru ? setting.ru : setting.en;
    const float available = ImGui::GetContentRegionAvail().x;
    const float switchWidth = 42.0f * sc;

    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + available - switchWidth - 16.0f * sc);
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();

    const float gap = std::max(8.0f * sc, ImGui::GetContentRegionAvail().x - switchWidth);
    ImGui::SameLine(0.0f, gap);

    Settings& current = App::Instance().S();
    bool* value = &(current.*(setting.member));
    const bool changed = ToggleSwitch("##toggle", value);    if (changed) {
        App& app = App::Instance();
        if (std::strcmp(setting.key, "hideNativeTaskbar") == 0) {
            app.SetHideNativeTaskbar(*value);
        } else if (std::strcmp(setting.key, "panelEnabled") == 0) {
            app.SetPanelEnabled(*value);
        } else if (std::strcmp(setting.key, "runAtStartup") == 0) {
            app.SetAutostart(*value);
        } else if (std::strcmp(setting.key, "hideSecondaryTaskbars") == 0) {
            app.ApplyAll();
        }
        changedThisFrame_ = true;
        saveThisFrame_ = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));
    ImGui::PopID();
    return changed;
}

bool SettingsWindow::ToggleSwitch(const char* id, bool* value) {
    const float sc = scale_;
    ImGui::PushID(id);

    const float height = 22.0f * sc;
    const float width = 42.0f * sc;

    ImGui::InvisibleButton("##switch", ImVec2(width, height));
    bool changed = false;
    if (ImGui::IsItemClicked()) {
        *value = !*value;
        changed = true;
    }
    const bool hovered = ImGui::IsItemHovered();

    const ImGuiID storageId = ImGui::GetItemID();
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float knob = storage->GetFloat(storageId, *value ? 1.0f : 0.0f);
    const float target = *value ? 1.0f : 0.0f;
    knob += (target - knob) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
    if (std::fabs(target - knob) < 0.002f) knob = target;
    storage->SetFloat(storageId, knob);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    const ImVec4 offColor(0.18f, 0.22f, 0.27f, 1.0f);
    const ImVec4 trackColor(offColor.x + (kAccent.x - offColor.x) * knob,
                            offColor.y + (kAccent.y - offColor.y) * knob,
                            offColor.z + (kAccent.z - offColor.z) * knob, 1.0f);
    draw->AddRectFilled(minimum, maximum, ImGui::GetColorU32(trackColor), height * 0.5f);

    const float radius = height * 0.5f - 2.0f * sc;
    const float centerX = minimum.x + height * 0.5f + knob * (width - height);
    draw->AddCircleFilled(ImVec2(centerX, (minimum.y + maximum.y) * 0.5f), radius, IM_COL32(255, 255, 255, 245));
    if (hovered) draw->AddRect(minimum, maximum, IM_COL32(255, 255, 255, 45), height * 0.5f);

    ImGui::PopID();
    return changed;
}

bool SettingsWindow::DrawIntRow(const IntSetting& setting) {
    const float sc = scale_;
    ImGui::PushID(setting.key);

    const char* label = CurrentLanguage() == Lang::Ru ? setting.ru : setting.en;
    const char* format = CurrentLanguage() == Lang::Ru ? setting.formatRu : setting.formatEn;

    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();

    Settings& current = App::Instance().S();
    int* value = &(current.*(setting.member));
    ImGui::SetNextItemWidth(-1.0f);
    const bool changed = ImGui::SliderInt("##value", value, setting.lo, setting.hi, format);
    if (changed) changedThisFrame_ = true;
    if (ImGui::IsItemDeactivatedAfterEdit()) saveThisFrame_ = true;

    ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));
    ImGui::PopID();
    return changed;
}

bool SettingsWindow::DrawEnumRow(const EnumSetting& setting) {
    const float sc = scale_;
    ImGui::PushID(setting.key);

    const char* label = CurrentLanguage() == Lang::Ru ? setting.ru : setting.en;
    const char* options = CurrentLanguage() == Lang::Ru ? setting.optionsRu : setting.optionsEn;
    const int count = OptionCount(options);

    const float available = ImGui::GetContentRegionAvail().x;
    const float controlWidth = std::min(320.0f * sc, std::max(140.0f * sc, available * 0.5f));

    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + available - controlWidth - 16.0f * sc);
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();

    const float gap = std::max(8.0f * sc, ImGui::GetContentRegionAvail().x - controlWidth);
    ImGui::SameLine(0.0f, gap);

    Settings& current = App::Instance().S();
    int* value = &(current.*(setting.member));
    bool changed = false;

    int longest = 0;
    for (int i = 0, offset = 0; i < count; ++i) {
        const int length = static_cast<int>(std::strlen(options + offset));
        longest = std::max(longest, length);
        offset += length + 1;
    }

    if (count > 0 && count <= 4 && longest <= 14) {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f * sc);
        const float each = controlWidth / static_cast<float>(count);
        int offset = 0;
        for (int i = 0; i < count; ++i) {
            const char* option = options + offset;
            offset += static_cast<int>(std::strlen(option)) + 1;
            ImGui::PushID(i);
            const bool selected = (*value == i);
            if (selected) {
                ImGui::PushStyleColor(ImGuiCol_Button, kAccentSoft);
                ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
            }
            if (ImGui::Button(option, ImVec2(each, 28.0f * sc))) {
                *value = i;
                changed = true;
            }
            if (selected) ImGui::PopStyleColor(2);
            ImGui::PopID();
            if (i + 1 < count) ImGui::SameLine(0.0f, 0.0f);
        }
        ImGui::PopStyleVar(2);
    } else {
        ImGui::SetNextItemWidth(controlWidth);
        if (ImGui::Combo("##combo", value, options)) changed = true;
    }

    if (changed) {
        changedThisFrame_ = true;
        saveThisFrame_ = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));
    ImGui::PopID();
    return changed;
}

bool SettingsWindow::DrawColorRow(const ColorSetting& setting) {
    const float sc = scale_;
    ImGui::PushID(setting.key);

    const char* label = CurrentLanguage() == Lang::Ru ? setting.ru : setting.en;
    const float available = ImGui::GetContentRegionAvail().x;
    const float controlWidth = 58.0f * sc;

    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + available - controlWidth - 16.0f * sc);
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();

    const float gap = std::max(8.0f * sc, ImGui::GetContentRegionAvail().x - controlWidth);
    ImGui::SameLine(0.0f, gap);

    Settings& current = App::Instance().S();
    std::uint32_t& color = current.*(setting.member);
    float components[4] = {
        static_cast<float>((color >> 16) & 0xFF) / 255.0f,
        static_cast<float>((color >> 8) & 0xFF) / 255.0f,
        static_cast<float>(color & 0xFF) / 255.0f,
        static_cast<float>((color >> 24) & 0xFF) / 255.0f,
    };

    ImGui::SetNextItemWidth(controlWidth);
    const bool changed =
        ImGui::ColorEdit4("##color", components,
                          ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel |
                              ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
    if (changed) {
        const auto byte = [](float value) {
            return static_cast<std::uint32_t>(std::lround(std::max(0.0f, std::min(1.0f, value)) * 255.0f));
        };
        color = (byte(components[3]) << 24) | (byte(components[0]) << 16) | (byte(components[1]) << 8) |
                byte(components[2]);
        changedThisFrame_ = true;
        saveThisFrame_ = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));
    ImGui::PopID();
    return changed;
}

void SettingsWindow::DrawPreview() {
    const float sc = scale_;
    const Settings& settings = App::Instance().S();
    const theme::Palette palette = theme::PaletteFor(settings);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##preview", ImVec2(0.0f, 176.0f * sc), true, ImGuiWindowFlags_NoScrollbar);

    SectionTitle(S("LIVE PREVIEW", "ЖИВОЙ ПРЕДПРОСМОТР"));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    const float monitorWidth = std::max(120.0f * sc, std::min(available - 20.0f * sc, 560.0f * sc));
    const float monitorHeight = 90.0f * sc;
    const ImVec2 monitorMin(cursor.x + (available - monitorWidth) * 0.5f, cursor.y);
    const ImVec2 monitorMax(monitorMin.x + monitorWidth, monitorMin.y + monitorHeight);

    draw->AddRectFilled(monitorMin, monitorMax, IM_COL32(7, 10, 15, 255), 10.0f * sc);
    draw->AddRect(monitorMin, monitorMax, IM_COL32(255, 255, 255, 20), 10.0f * sc, 0, 1.0f * sc);

    const float inset = 8.0f * sc;
    const float panelThickness = 14.0f * sc;
    const float panelRadius = std::min(8.0f * sc, settings.cornerRadius * 0.45f * sc);
    ImVec2 panelMin = monitorMin;
    ImVec2 panelMax = monitorMax;
    float length = monitorWidth - inset * 2.0f;
    if (!settings.fullWidth) {
        length = std::max(60.0f * sc, length * settings.panelWidthPercent / 100.0f);
    }
    float start = monitorMin.x + inset;
    if (settings.fullWidth || settings.panelAnchor == static_cast<int>(ContentAlign::Start)) {
        start = monitorMin.x + inset;
    } else if (settings.panelAnchor == static_cast<int>(ContentAlign::Center)) {
        start = monitorMin.x + (monitorWidth - length) * 0.5f;
    } else {
        start = monitorMax.x - inset - length;
    }

    switch (static_cast<PanelEdge>(settings.edge)) {
        case PanelEdge::Top:
            panelMin = ImVec2(start, monitorMin.y + inset);
            panelMax = ImVec2(start + length, monitorMin.y + inset + panelThickness);
            break;
        case PanelEdge::Left:
            panelMin = ImVec2(monitorMin.x + inset, monitorMin.y + inset);
            panelMax = ImVec2(monitorMin.x + inset + panelThickness, monitorMax.y - inset);
            length = monitorHeight - inset * 2.0f;
            if (settings.panelAnchor == static_cast<int>(ContentAlign::Center)) {
                panelMin.y = monitorMin.y + (monitorHeight - length) * 0.5f;
                panelMax.y = panelMin.y + length;
            }
            break;
        case PanelEdge::Right:
            panelMin = ImVec2(monitorMax.x - inset - panelThickness, monitorMin.y + inset);
            panelMax = ImVec2(monitorMax.x - inset, monitorMax.y - inset);
            length = monitorHeight - inset * 2.0f;
            if (settings.panelAnchor == static_cast<int>(ContentAlign::Center)) {
                panelMin.y = monitorMin.y + (monitorHeight - length) * 0.5f;
                panelMax.y = panelMin.y + length;
            }
            break;
        case PanelEdge::Bottom:
        default:
            panelMin = ImVec2(start, monitorMax.y - inset - panelThickness);
            panelMax = ImVec2(start + length, monitorMax.y - inset);
            break;
    }

    draw->AddRectFilled(panelMin, panelMax, ToImU32(palette.background, 255), panelRadius);
    if (settings.showBorder) {
        draw->AddRect(panelMin, panelMax, ToImU32(palette.border, 200), panelRadius, 0, 1.0f * sc);
    }

    const bool horizontal = settings.edge == static_cast<int>(PanelEdge::Bottom) ||
                            settings.edge == static_cast<int>(PanelEdge::Top);
    const float thickness = std::max(2.0f * sc, settings.accentLineThickness * 0.5f * sc);
    if (settings.accentLine) {
        if (horizontal) {
            const float y = settings.edge == static_cast<int>(PanelEdge::Bottom) ? panelMin.y + thickness * 0.5f
                                                                                : panelMax.y - thickness * 0.5f;
            draw->AddLine(ImVec2(panelMin.x + 6.0f * sc, y), ImVec2(panelMax.x - 6.0f * sc, y),
                          ToImU32(palette.accent, 220), thickness);
        } else {
            const float x = settings.edge == static_cast<int>(PanelEdge::Left) ? panelMax.x - thickness * 0.5f
                                                                              : panelMin.x + thickness * 0.5f;
            draw->AddLine(ImVec2(x, panelMin.y + 6.0f * sc), ImVec2(x, panelMax.y - 6.0f * sc),
                          ToImU32(palette.accent, 220), thickness);
        }
    }

    const ImVec2 center((panelMin.x + panelMax.x) * 0.5f, (panelMin.y + panelMax.y) * 0.5f);
    if (settings.showStartButton) {
        const float x = settings.startButtonLeading ? panelMin.x + 9.0f * sc : panelMax.x - 9.0f * sc;
        draw->AddCircleFilled(ImVec2(x, center.y), 3.2f * sc, ToImU32(palette.accent, 255));
    }

    for (int i = 0; i < 3; ++i) {
        const float offset = static_cast<float>(i) * 9.0f * sc;
        const float x = settings.startButtonLeading ? panelMin.x + 20.0f * sc + offset
                                                    : panelMin.x + 8.0f * sc + offset;
        const ImVec2 boxMin(x, center.y - 2.6f * sc);
        const ImVec2 boxMax(x + 5.0f * sc, center.y + 2.6f * sc);
        draw->AddRectFilled(boxMin, boxMax, i == 1 ? ToImU32(palette.accent, 230) : IM_COL32(255, 255, 255, 60),
                            1.2f * sc);
    }

    if (settings.showClock) {
        const float x = panelMax.x - 22.0f * sc;
        draw->AddRectFilled(ImVec2(x, center.y - 2.0f * sc), ImVec2(x + 12.0f * sc, center.y + 2.0f * sc),
                            ToImU32(palette.clock, 220), 1.0f * sc);
    }
    if (settings.showTray) {
        draw->AddCircleFilled(ImVec2(panelMax.x - 8.0f * sc, center.y), 1.5f * sc,
                              ToImU32(palette.tray, 200));
    }

    ImGui::Dummy(ImVec2(0.0f, monitorHeight + 7.0f * sc));

    const char* edgeName = S("Bottom", "Снизу");
    switch (static_cast<PanelEdge>(settings.edge)) {
        case PanelEdge::Top:
            edgeName = S("Top", "Сверху");
            break;
        case PanelEdge::Left:
            edgeName = S("Left", "Слева");
            break;
        case PanelEdge::Right:
            edgeName = S("Right", "Справа");
            break;
        case PanelEdge::Bottom:
        default:
            break;
    }
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::TextDisabled("%s · %d px · %d%%", edgeName, settings.thickness, settings.opacity);
    if (fontSmall_) ImGui::PopFont();

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void SettingsWindow::DrawProfilesPage() {
    const float sc = scale_;
    Settings& settings = App::Instance().S();

    PageHeader(PageProfiles, static_cast<int>(SettingsParameterCount()));

    if (!profileNameSynced_) SyncProfileName();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##profile", ImVec2(0.0f, 176.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    SectionTitle(S("PROFILE", "ПРОФИЛЬ"));
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputText("##profilename", profileName_, sizeof(profileName_))) {
        settings.profileName = profileName_;
        changedThisFrame_ = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) saveThisFrame_ = true;
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::TextDisabled("%s", ToUtf8(SettingsStore::FilePath()).c_str());
    if (fontSmall_) ImGui::PopFont();
    if (ImGui::Button(S("Open folder", "Открыть папку"), ImVec2(150.0f * sc, 30.0f * sc))) {
        ShellExecuteW(nullptr, L"open", SettingsStore::Directory().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::SameLine();
    if (ImGui::Button(S("Copy path", "Копировать путь"), ImVec2(150.0f * sc, 30.0f * sc))) {
        CopyTextToClipboard(SettingsStore::FilePath());
        App::Instance().Notify(S("Path copied to the clipboard.", "Путь скопирован в буфер обмена."));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##transfer", ImVec2(0.0f, 218.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    SectionTitle(S("TRANSFER", "ПЕРЕНОС"));

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.184f, 0.878f, 0.760f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.240f, 0.950f, 0.840f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.020f, 0.050f, 0.045f, 1.0f));
    if (ImGui::Button(S("Export .cinter", "Экспорт .cinter"), ImVec2(190.0f * sc, 36.0f * sc))) {
        App::Instance().ExportSettings(false);
    }
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    if (ImGui::Button(S("Import .cinter", "Импорт .cinter"), ImVec2(190.0f * sc, 36.0f * sc))) {
        App::Instance().ImportSettings();
        profileNameSynced_ = false;
    }

    ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
    if (ImGui::Button(S("Export full profile (.cachy)", "Экспорт полного профиля (.cachy)"),
                      ImVec2(280.0f * sc, 32.0f * sc))) {
        App::Instance().ExportSettings(true);
    }

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.525f, 0.588f, 0.647f, 1.0f));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(S(
        ".cinter is a readable JSON document with every visible parameter, the application name, the format "
        "version and the build. Import fills missing keys with defaults, so older files stay compatible.",
        ".cinter — читаемый JSON-документ со всеми параметрами, именем приложения, версией формата и сборкой. "
        "При импорте отсутствующие ключи заполняются значениями по умолчанию, поэтому старые файлы совместимы."));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##cloud", ImVec2(0.0f, 124.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    SectionTitle("GOOGLE DRIVE");
    ImGui::TextDisabled("%s", S("Save the profile, copy its path and open Google Drive in the browser.",
                                "Сохраните профиль, скопируйте путь и откройте Google Drive в браузере."));
    if (ImGui::Button(S("Send to Google Drive", "Отправить в Google Drive"),
                      ImVec2(240.0f * sc, 34.0f * sc))) {
        App::Instance().PushToGoogleDrive();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.055f, 0.060f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.902f, 0.353f, 0.353f, 0.35f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##danger", ImVec2(0.0f, 122.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    SectionTitle(S("RESET", "СБРОС"));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.902f, 0.353f, 0.353f, 1.0f));
    ImGui::TextUnformatted(S("Restore the default taskbar configuration.", "Вернуть конфигурацию панели по умолчанию."));
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.12f, 0.14f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.60f, 0.16f, 0.18f, 1.0f));
    if (ImGui::Button(S("Reset all settings", "Сбросить все настройки"), ImVec2(220.0f * sc, 34.0f * sc))) {
        if (settings.confirmReset) {
            resetRequested_ = true;
        } else {
            App::Instance().ResetSettings();
            profileNameSynced_ = false;
        }
    }
    ImGui::PopStyleColor(2);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    if (resetRequested_) {
        resetRequested_ = false;
        ImGui::OpenPopup("##reset-confirm");
    }

    if (ImGui::BeginPopupModal("##reset-confirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(S("Reset every parameter to its default value?", "Сбросить все параметры к значениям по умолчанию?"));
        ImGui::TextDisabled("%s", S("This cannot be undone.", "Это действие нельзя отменить."));
        ImGui::Dummy(ImVec2(0.0f, 8.0f * sc));
        if (ImGui::Button(S("Reset", "Сбросить"), ImVec2(120.0f * sc, 32.0f * sc))) {
            App::Instance().ResetSettings();
            profileNameSynced_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(S("Cancel", "Отмена"), ImVec2(120.0f * sc, 32.0f * sc))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void SettingsWindow::DrawAboutPage() {
    const float sc = scale_;
    const Settings& settings = App::Instance().S();

    PageHeader(PageAbout, 0);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##hero", ImVec2(0.0f, 126.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    if (logoBlue_) {
        ImGui::Image((ImTextureID)logoBlue_, ImVec2(56.0f * sc, 56.0f * sc));
        ImGui::SameLine(0.0f, 16.0f * sc);
    }
    ImGui::BeginGroup();
    if (fontTitle_) ImGui::PushFont(fontTitle_);
    ImGui::TextUnformatted("CachyInterface");
    if (fontTitle_) ImGui::PopFont();
    ImGui::TextDisabled("v%s · %s", CACHY_VERSION, S("Public Beta", "Публичная бета"));
    ImGui::TextDisabled("%s", S("Taskbar replacement and desktop panel for Windows.",
                                "Замена панели задач и панель рабочего стола для Windows."));
    ImGui::EndGroup();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));

    if (settings.showBetaWarning) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.902f, 0.702f, 0.290f, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.902f, 0.702f, 0.290f, 0.65f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
        ImGui::BeginChild("##beta", ImVec2(0.0f, 132.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.902f, 0.702f, 0.290f, 1.0f));
        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::TextUnformatted(S("ATTENTION!", "ВНИМАНИЕ!"));
        if (fontBold_) ImGui::PopFont();
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.87f, 0.90f, 0.93f, 1.0f));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(S(
            "This build is a public beta. Report bugs and rough edges in Issues, or send pull requests that fix "
            "them. Taskbar replacement changes Explorer state; the original taskbar returns when the option is "
            "disabled or the application exits.",
            "Эта сборка — публичная бета. Сообщайте о багах и недочётах в Issues или присылайте исправляющие PR. "
            "Замена панели задач меняет состояние Explorer; стандартная панель возвращается при отключении опции "
            "или выходе из программы."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));
    }

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##details", ImVec2(0.0f, 198.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    SectionTitle(S("DETAILS", "СВЕДЕНИЯ"));
    auto infoRow = [&](const char* label, const char* value) {
        ImGui::TextDisabled("%s", label);
        ImGui::SameLine(160.0f * sc);
        ImGui::TextUnformatted(value);
    };
    infoRow(S("Name", "Название"), "CachyInterface");
    infoRow(S("Author", "Автор"), "JunnDeveloperX");
    infoRow(S("Version", "Версия"), CACHY_VERSION);
    infoRow(S("Edition", "Редакция"), S(CACHY_EDITION, "Публичная бета"));
    char parameters[32] = {};
    snprintf(parameters, sizeof(parameters), "%d", static_cast<int>(SettingsParameterCount()));
    infoRow(S("Parameters", "Параметров"), parameters);
    infoRow(S("License", "Лицензия"), "GPL-3.0-or-later");
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 14.0f * sc));
    ImGui::BeginChild("##links", ImVec2(0.0f, 122.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    SectionTitle(S("LINKS", "ССЫЛКИ"));
    auto link = [&](const char* label, const char* url) {
        ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
        ImGui::TextUnformatted(label);
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(min.x, max.y + 1.0f), ImVec2(max.x, max.y + 1.0f),
                                                ImGui::GetColorU32(kAccent), 1.0f);
        }
        ImGui::PopStyleColor();
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ShellExecuteW(nullptr, L"open", ToWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    };
    link("github.com/JunDevX/CachyInterface", "https://github.com/JunDevX/CachyInterface");
    if (ImGui::Button(S("Open repository", "Открыть репозиторий"), ImVec2(190.0f * sc, 32.0f * sc))) {
        App::Instance().OpenRepository();
    }
    ImGui::SameLine();
    if (ImGui::Button(S("Open configuration folder", "Открыть папку настроек"),
                      ImVec2(230.0f * sc, 32.0f * sc))) {
        ShellExecuteW(nullptr, L"open", SettingsStore::Directory().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImGui::Dummy(ImVec2(0.0f, 8.0f * sc));
    if (fontSmall_) ImGui::PushFont(fontSmall_);
    ImGui::TextDisabled("GPL-3.0-or-later · %s", S("made by JunnDeveloperX", "автор JunnDeveloperX"));
    if (fontSmall_) ImGui::PopFont();
}

void SettingsWindow::DrawToast() {
    App& app = App::Instance();
    const char* text = app.ToastText();
    if (!text) return;

    const float sc = scale_;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 22.0f * sc,
                                   viewport->WorkPos.y + viewport->WorkSize.y - 22.0f * sc),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.98f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * sc, 12.0f * sc));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.063f, 0.086f, 0.110f, 0.98f));
    ImGui::Begin("##toast", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoInputs);
    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddRectFilled(windowPos, ImVec2(windowPos.x + 3.0f * sc, windowPos.y + windowSize.y),
                                              ImGui::GetColorU32(kAccent), 2.0f * sc);
    ImGui::PushTextWrapPos(340.0f * sc);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

bool SettingsWindow::MatchesSearch(const char* en, const char* ru) const {
    if (search_[0] == '\0') return true;
    const std::wstring query = LowerText(ToWide(search_));
    if (query.empty()) return true;
    if (en && en[0] != '\0') {
        if (LowerText(ToWide(en)).find(query) != std::wstring::npos) return true;
    }
    if (ru && ru[0] != '\0' && LowerText(ToWide(ru)).find(query) != std::wstring::npos) return true;
    return false;
}

void SettingsWindow::SyncProfileName() {
    const Settings& settings = App::Instance().S();
    strncpy_s(profileName_, sizeof(profileName_), settings.profileName.c_str(), _TRUNCATE);
    profileNameSynced_ = true;
}

void SettingsWindow::CopyTextToClipboard(const std::wstring& text) {
    if (!OpenClipboard(hwnd_)) return;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory) {
        void* target = GlobalLock(memory);
        if (target) {
            memcpy(target, text.c_str(), bytes);
            GlobalUnlock(memory);
            SetClipboardData(CF_UNICODETEXT, memory);
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}
