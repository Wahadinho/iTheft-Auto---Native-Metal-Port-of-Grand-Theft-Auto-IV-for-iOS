// Cheats menu (issue #53). Drawn with imgui over the game, in the style of the other ImGui menus
// (ui/imgui_menu.h: the game's HUD colours, sized from the viewport height, input taken from the
// game while open). Keyboard: arrows, Enter, Esc; pad: D-pad or left stick, A, B, LB/RB for the
// tabs, Back to close; mouse: click.

#include "cheats_menu.h"
#include "imgui_menu.h"
#include <gpu/video.h>
#include <patches/gta4_cheats.h>
#include <patches/gta4_script_commands.h>
#include <user/config.h>
#include <os/logger.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>

namespace
{
    std::atomic<bool> g_open{ false };

    // Tabs
    enum Tab { kTeleport, kMisc, kWeapons, kVehicles, kTabCount };
    constexpr const char* kTabNames[] = { "Teleport", "Misc", "Weapons", "Vehicles" };
    int g_tab = kTeleport;
    std::atomic<int> g_selectTab{ -1 }; // a tab to switch to (LB/RB, ShowTab)

    // Teleport tab
    bool g_includeView = true;
    std::vector<Cheats::Bookmark> g_bookmarks;
    std::chrono::steady_clock::time_point g_bookmarksRead;
    std::string g_confirmDelete; // the bookmark the delete confirmation is for

    // Misc tab
    int g_hour = 12, g_minute = 0;
    bool g_freezeClock = true;

    // Vehicles tab
    bool g_drive = true;

    void Refresh()
    {
        g_bookmarks = Cheats::Bookmarks();
        std::reverse(g_bookmarks.begin(), g_bookmarks.end()); // newest first
        g_bookmarksRead = std::chrono::steady_clock::now();
    }

    // A grid of equal buttons filling the width; returns the index pressed, -1 if none.
    template <typename Label>
    int ButtonGrid(const char* id, size_t count, float width, Label label, const std::function<bool(size_t)>& enabled = {})
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const float avail = ImGui::GetContentRegionAvail().x;
        const int columns = std::max(1, int((avail + style.ItemSpacing.x) / (width + style.ItemSpacing.x)));
        const float cell = (avail - style.ItemSpacing.x * float(columns - 1)) / float(columns);
        int pressed = -1;
        ImGui::PushID(id);
        for (size_t i = 0; i < count; i++)
        {
            if (i % size_t(columns) != 0)
                ImGui::SameLine();
            const bool on = !enabled || enabled(i);
            ImGui::BeginDisabled(!on);
            ImGui::PushID(int(i));
            if (ImGui::Button(label(i), ImVec2(cell, 0.0f)))
                pressed = int(i);
            ImGui::PopID();
            ImGui::EndDisabled();
        }
        ImGui::PopID();
        return pressed;
    }

    using ImGuiMenu::Heading;

    void ToggleBox(const char* label, Cheats::Toggle toggle, const char* note = nullptr)
    {
        const bool supported = Cheats::Supported(toggle);
        bool on = Cheats::IsOn(toggle);
        ImGui::BeginDisabled(!supported);
        if (ImGui::Checkbox(label, &on))
            Cheats::Set(toggle, on);
        ImGui::EndDisabled();
        if (!supported)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(not available)");
        }
        else if (note != nullptr)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", note);
        }
    }

    void DrawTeleport()
    {
        if (std::chrono::steady_clock::now() - g_bookmarksRead > std::chrono::seconds(1))
            Refresh();

        if (ImGui::Button("Save current position"))
            Cheats::SaveBookmark(g_includeView);
        ImGui::SameLine();
        ImGui::Checkbox("Include view angle", &g_includeView);
        ImGui::TextDisabled("Saved in %s", "bookmarks.txt (user folder); the name is the date and time");

        Heading("Bookmarks");
        if (g_bookmarks.empty())
            ImGui::TextDisabled("None yet.");
        // The buttons first, so a long name never pushes them out of view.
        for (const Cheats::Bookmark& bookmark : g_bookmarks)
        {
            ImGui::PushID(bookmark.name.c_str());
            if (ImGui::Button("Go"))
                Cheats::GoToBookmark(bookmark.name);
            ImGui::SameLine();
            if (ImGui::Button("Delete"))
            {
                g_confirmDelete = bookmark.name;
                ImGui::OpenPopup("Delete bookmark");
            }
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(bookmark.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%.0f, %.0f, %.0f%s", bookmark.x, bookmark.y, bookmark.z, bookmark.view ? ", view" : "");
            ImGui::PopID();
        }
        // After the list, under the ID of the Delete button that opened it; "No" has the focus.
        for (const Cheats::Bookmark& bookmark : g_bookmarks)
        {
            if (bookmark.name != g_confirmDelete)
                continue;
            ImGui::PushID(bookmark.name.c_str());
            if (ImGui::BeginPopupModal("Delete bookmark", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
            {
                ImGui::Text("Delete \"%s\"?", bookmark.name.c_str());
                const float width = ImGui::GetFontSize() * 6.0f;
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.15f, 0.15f, 1.0f));
                const bool yes = ImGui::Button("Yes, delete", ImVec2(width, 0.0f));
                ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::IsWindowAppearing())
                    ImGui::SetKeyboardFocusHere();
                const bool no = ImGui::Button("No", ImVec2(width, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
                if (yes)
                {
                    Cheats::DeleteBookmark(bookmark.name);
                    g_bookmarksRead = {};
                }
                if (yes || no)
                {
                    g_confirmDelete.clear();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }

    void DrawMisc()
    {
        Heading("Player");
        ToggleBox("God mode", Cheats::Toggle::GodMode, "(no damage, health kept full)");

        Heading("Wanted level");
        const int wanted = Cheats::WantedLevel();
        if (wanted >= 0)
            ImGui::Text("Now: %d star%s", wanted, wanted == 1 ? "" : "s");
        else
            ImGui::TextDisabled("Now: -");
        const int limit = Cheats::WantedLimit();
        if (limit < 6)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(the game allows up to %d now)", limit);
        }
        static constexpr const char* stars[] = { "Clear", "1", "2", "3", "4", "5", "6" };
        const int level = ButtonGrid("wanted", std::size(stars), ImGui::CalcTextSize("Clear").x * 1.6f,
            [&](size_t i) { return stars[i]; }, [&](size_t i) { return int(i) <= limit; });
        if (level >= 0)
            Cheats::SetWantedLevel(level);
        ToggleBox("Lock wanted level", Cheats::Toggle::LockWanted, "(stars neither rise nor fade)");
        ToggleBox("Never wanted", Cheats::Toggle::NeverWanted);

        Heading("Time of day");
        const float slider = ImGui::GetContentRegionAvail().x * 0.35f;
        ImGui::SetNextItemWidth(slider);
        ImGui::SliderInt("Hour", &g_hour, 0, 23, "%02d");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(slider);
        ImGui::SliderInt("Minute", &g_minute, 0, 59, "%02d");
        ImGui::Checkbox("Stop the clock", &g_freezeClock);
        ImGui::SameLine();
        if (ImGui::Button("Set time"))
            Cheats::SetTime(g_hour, g_minute, g_freezeClock);
        ImGui::SameLine();
        if (ImGui::Button("Run the clock"))
            Cheats::ReleaseTime();
        constexpr std::pair<const char*, int> presets[] = { { "Dawn 06:00", 6 }, { "Noon 12:00", 12 }, { "Dusk 19:00", 19 }, { "Night 23:00", 23 } };
        const int preset = ButtonGrid("presets", std::size(presets), ImGui::CalcTextSize("Night 23:00").x * 1.3f,
            [&](size_t i) { return presets[i].first; });
        if (preset >= 0)
        {
            g_hour = presets[preset].second;
            g_minute = 0;
            Cheats::SetTime(g_hour, g_minute, g_freezeClock);
        }

        Heading("Weather");
        static constexpr const char* names[] = { "Extra sunny", "Sunny", "Sunny, windy", "Cloudy", "Rain", "Drizzle", "Foggy", "Thunderstorm" };
        static_assert(std::size(names) == ScriptCommands::kWeathers.size());
        const int weather = ButtonGrid("weather", std::size(names), ImGui::CalcTextSize("Thunderstorm").x * 1.3f,
            [&](size_t i) { return names[i]; });
        if (weather >= 0)
            Cheats::SetWeather(weather);
        if (ImGui::Button("Game's weather"))
            Cheats::ReleaseWeather();
    }

    void DrawWeapons()
    {
        if (ImGui::Button("Max ammo"))
            Cheats::MaxAmmo();
        ImGui::SameLine();
        ToggleBox("Infinite ammo", Cheats::Toggle::InfiniteAmmo);

        const auto weapons = Cheats::Weapons();
        const float width = ImGui::CalcTextSize("Combat shotgun").x * 1.3f;
        for (size_t start = 0; start < weapons.size();)
        {
            size_t end = start;
            while (end < weapons.size() && std::string_view(weapons[end].group) == weapons[start].group)
                end++;
            Heading(weapons[start].group);
            const int pressed = ButtonGrid(weapons[start].group, end - start, width, [&](size_t i) { return weapons[start + i].name; });
            if (pressed >= 0)
                Cheats::EquipWeapon(weapons[start + pressed].id);
            start = end;
        }
    }

    void DrawVehicles()
    {
        ToggleBox("Indestructible cars", Cheats::Toggle::IndestructibleCars, "(yours and the last spawned)");
        ImGui::Checkbox("Get in the spawned vehicle", &g_drive);

        const float width = ImGui::CalcTextSize("annihilator").x * 1.4f;
        for (const Cheats::VehicleGroup& group : Cheats::Vehicles())
        {
            Heading(group.name);
            const int pressed = ButtonGrid(group.name, group.models.size(), width, [&](size_t i) { return group.models[i]; },
                [&](size_t i) { return Cheats::HasModel(group.models[i]); });
            if (pressed >= 0)
                Cheats::SpawnVehicle(group.models[pressed], g_drive);
        }
    }

}

bool CheatsMenu::IsOpen()
{
    return g_open.load(std::memory_order_relaxed);
}

void CheatsMenu::SetOpen(bool open)
{
    if (open && !Config::CheatsMenu && !Debug::kEnabled)
        return;
    if (g_open.exchange(open) == open)
        return;
    if (!open)
        ImGuiMenu::NoteClosed();
    else
        g_bookmarksRead = {};
    LOGF_IMPL(Utility, "Cheats", "menu {}", open ? "opened" : "closed");
}

void CheatsMenu::ShowTab(std::string_view name)
{
    for (int tab = 0; tab < kTabCount; tab++)
    {
        const std::string_view tabName = kTabNames[tab];
        if (tabName.size() == name.size() && std::equal(name.begin(), name.end(), tabName.begin(),
            [](char a, char b) { return tolower(static_cast<unsigned char>(a)) == tolower(static_cast<unsigned char>(b)); }))
            g_selectTab = tab;
    }
}

bool CheatsMenu::OnKeyDown(int32_t key, bool repeat)
{
    if (!Config::CheatsMenu || repeat)
        return false;
    static std::string s_name;
    static SDL_Keycode s_key = SDLK_UNKNOWN;
    if (s_name != Config::CheatsMenuKey.Value)
    {
        s_name = Config::CheatsMenuKey.Value;
        s_key = SDL_GetKeyFromName(s_name.c_str());
        if (s_key == SDLK_UNKNOWN)
            s_key = SDLK_F5;
    }
    if (SDL_Keycode(key) == s_key || (IsOpen() && SDL_Keycode(key) == SDLK_ESCAPE))
    {
        SetOpen(!IsOpen());
        return true;
    }
    return false;
}

void CheatsMenu::Draw()
{
    if (!IsOpen() || !ImGuiMenu::PushStyle(false))
        return;
    if (ImGuiMenu::PadPressed(XAMINPUT_GAMEPAD_LEFT_SHOULDER))
        g_selectTab = (g_tab + kTabCount - 1) % kTabCount;
    if (ImGuiMenu::PadPressed(XAMINPUT_GAMEPAD_RIGHT_SHOULDER))
        g_selectTab = (g_tab + 1) % kTabCount;
    const bool close = ImGuiMenu::BackPressed() || ImGuiMenu::PadPressed(XAMINPUT_GAMEPAD_BACK);

    const ImGuiStyle& style = ImGui::GetStyle();
    const float height = float(Video::s_viewportHeight), width = float(Video::s_viewportWidth);
    const float textSize = ImGuiMenu::TextSize();
    const ImVec2 size(std::min(width * 0.94f, std::max(height * 1.32f, textSize * 52.0f)), std::min(height * 0.9f, std::max(height * 0.825f, textSize * 27.5f)));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(width * 0.5f, height * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    bool open = true;
    ImGui::PushStyleColor(ImGuiCol_Text, ImGuiMenu::Gold()); // the title
    const bool visible = ImGui::Begin("Cheats", &open, flags);
    ImGui::PopStyleColor();
    if (visible)
    {
        if (ImGui::IsWindowAppearing())
            ImGui::SetWindowFocus();
        const int select = g_selectTab.exchange(-1);
        if (ImGui::BeginTabBar("tabs"))
        {
            for (int tab = 0; tab < kTabCount; tab++)
            {
                const ImGuiTabItemFlags tabFlags = select == tab ? ImGuiTabItemFlags_SetSelected : 0;
                if (!ImGui::BeginTabItem(kTabNames[tab], nullptr, tabFlags))
                    continue;
                g_tab = tab;
                const float footer = ImGui::GetFrameHeightWithSpacing() + style.ItemSpacing.y;
                if (ImGui::BeginChild("page", ImVec2(0.0f, -footer), ImGuiChildFlags_NavFlattened))
                {
                    switch (tab)
                    {
                    case kTeleport: DrawTeleport(); break;
                    case kMisc:     DrawMisc(); break;
                    case kWeapons:  DrawWeapons(); break;
                    case kVehicles: DrawVehicles(); break;
                    }
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        const std::string status = Cheats::Status();
        ImGui::TextDisabled("%s", status.empty() ? "LB/RB: tabs   A: select   B / Back / Esc / F5: close" : status.c_str());
    }
    ImGui::End();
    ImGuiMenu::PopStyle();
    if (!open || close)
        SetOpen(false);
}
