// Cheats menu (issue #53). Drawn with imgui over the game, independent of the game's HUD, and
// sized from the viewport height so it reads the same at every resolution: the text is about
// 2.2% of the height times CheatsMenuScale (at least 16 px), from Roboto baked at two sizes (the
// nearer one, scaled). Colours follow the game's HUD: black, light grey, gold. While open the
// game sees no input (CheatsMenu::BlocksInput: kernel/xam.cpp clears the pad,
// patches/gta4_controls.cpp releases the keyboard and mouse actions, hid::UpdateMouseCapture
// frees the mouse); the menu takes the pad through the game's own mapping (SetPad), so it
// works as the pad does in the game. Keyboard: arrows, Enter, Esc; pad: D-pad or left stick,
// A, B, LB/RB for the tabs, Back to close; mouse: click.

#include "cheats_menu.h"
#include "game_window.h"
#include <gpu/video.h>
#include <hid/hid.h>
#include <patches/gta4_cheats.h>
#include <patches/gta4_script_commands.h>
#include <user/config.h>
#include <os/logger.h>
#include <roboto_medium.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>

namespace
{
    std::atomic<bool> g_open{ false };
    std::atomic<int64_t> g_closedNs{ 0 };

    std::atomic<uint16_t> g_padButtons{ 0 };
    std::atomic<int16_t> g_padLeftX{ 0 }, g_padLeftY{ 0 };

    constexpr float kFontSizes[] = { 24.0f, 48.0f };
    ImFont* g_fonts[std::size(kFontSizes)] = {};

    // The game's HUD: black boxes, white / light grey text, the Rockstar gold for highlights.
    constexpr ImVec4 kBlack(0.0f, 0.0f, 0.0f, 1.0f);
    constexpr ImVec4 kText(0.90f, 0.90f, 0.90f, 1.0f);
    constexpr ImVec4 kTextDim(0.55f, 0.55f, 0.55f, 1.0f);
    constexpr ImVec4 kFrame(0.12f, 0.12f, 0.12f, 1.0f);
    constexpr ImVec4 kLine(1.0f, 1.0f, 1.0f, 0.15f);

    constexpr ImVec4 Gold(float alpha = 1.0f)
    {
        return ImVec4(0.96f, 0.69f, 0.0f, alpha);
    }

    int64_t NowNs()
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Tabs
    enum Tab { kTeleport, kMisc, kWeapons, kVehicles, kTabCount };
    constexpr const char* kTabNames[] = { "Teleport", "Misc", "Weapons", "Vehicles" };
    int g_tab = kTeleport;
    std::atomic<int> g_selectTab{ -1 }; // a tab to switch to (LB/RB, ShowTab)

    // Teleport tab
    bool g_includeView = true;
    std::vector<Cheats::Bookmark> g_bookmarks;
    std::chrono::steady_clock::time_point g_bookmarksRead;
    std::string g_confirmDelete; // the bookmark whose Delete was pressed once
    std::chrono::steady_clock::time_point g_confirmUntil;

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

    void Heading(const char* text)
    {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, Gold());
        ImGui::SeparatorText(text);
        ImGui::PopStyleColor();
    }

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
        const ImGuiStyle& style = ImGui::GetStyle();
        const float buttons = ImGui::CalcTextSize("Go").x + ImGui::CalcTextSize("Delete?").x + style.FramePadding.x * 4 + style.ItemSpacing.x;
        if (std::chrono::steady_clock::now() > g_confirmUntil)
            g_confirmDelete.clear();
        for (const Cheats::Bookmark& bookmark : g_bookmarks)
        {
            ImGui::PushID(bookmark.name.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(bookmark.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%.0f, %.0f, %.0f%s", bookmark.x, bookmark.y, bookmark.z, bookmark.view ? ", view" : "");
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - buttons));
            if (ImGui::Button("Go"))
                Cheats::GoToBookmark(bookmark.name);
            ImGui::SameLine();
            const bool confirm = g_confirmDelete == bookmark.name;
            if (confirm)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.15f, 0.15f, 1.0f));
            if (ImGui::Button(confirm ? "Delete?" : "Delete"))
            {
                if (confirm)
                {
                    Cheats::DeleteBookmark(bookmark.name);
                    g_confirmDelete.clear();
                    g_bookmarksRead = {};
                }
                else
                {
                    g_confirmDelete = bookmark.name;
                    g_confirmUntil = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                }
            }
            if (confirm)
                ImGui::PopStyleColor();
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

    // The pad as ImGui gamepad keys, with edges for the menu's own buttons.
    uint16_t g_previousButtons = 0;
    bool g_backPressed = false; // B: closes unless imgui uses it (an active item, a popup)

    bool PadPressed(uint16_t buttons, uint16_t button)
    {
        return (buttons & button) != 0 && (g_previousButtons & button) == 0;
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
        g_closedNs = NowNs();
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

bool CheatsMenu::BlocksInput()
{
    return IsOpen() || NowNs() - g_closedNs.load(std::memory_order_relaxed) < 400'000'000;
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

void CheatsMenu::SetPad(uint16_t buttons, int16_t leftX, int16_t leftY)
{
    g_padButtons = buttons;
    g_padLeftX = leftX;
    g_padLeftY = leftY;
}

void CheatsMenu::AddFonts(ImFontAtlas* atlas)
{
    for (size_t i = 0; i < std::size(kFontSizes); i++)
    {
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;
        config.OversampleH = 2;
        snprintf(config.Name, sizeof(config.Name), "Roboto Medium %gpx", kFontSizes[i]);
        g_fonts[i] = atlas->AddFontFromMemoryTTF(const_cast<uint8_t*>(g_robotoMedium), int(sizeof(g_robotoMedium)), kFontSizes[i], &config);
    }
}

void CheatsMenu::BeginFrame()
{
    ImGuiIO& io = ImGui::GetIO();
    const bool open = IsOpen();
    io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
    if (!open)
    {
        g_previousButtons = 0;
        return;
    }
    // The pad from XamInputGetState, not from the imgui backend (that one reads SDL itself only
    // with NavEnableGamepad set during its NewFrame, which it isn't).
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    const uint16_t buttons = g_padButtons.load();
    const std::pair<ImGuiKey, uint16_t> keys[] = {
        { ImGuiKey_GamepadDpadUp, XAMINPUT_GAMEPAD_DPAD_UP }, { ImGuiKey_GamepadDpadDown, XAMINPUT_GAMEPAD_DPAD_DOWN },
        { ImGuiKey_GamepadDpadLeft, XAMINPUT_GAMEPAD_DPAD_LEFT }, { ImGuiKey_GamepadDpadRight, XAMINPUT_GAMEPAD_DPAD_RIGHT },
        { ImGuiKey_GamepadFaceDown, XAMINPUT_GAMEPAD_A }, { ImGuiKey_GamepadFaceRight, XAMINPUT_GAMEPAD_B },
        { ImGuiKey_GamepadFaceLeft, XAMINPUT_GAMEPAD_X }, { ImGuiKey_GamepadFaceUp, XAMINPUT_GAMEPAD_Y } };
    for (const auto& [key, button] : keys)
        io.AddKeyEvent(key, (buttons & button) != 0);
    const auto stick = [&](ImGuiKey key, float value)
    {
        const float v = std::clamp((value - 0.25f) / 0.75f, 0.0f, 1.0f);
        io.AddKeyAnalogEvent(key, v > 0.0f, v);
    };
    const float x = float(g_padLeftX.load()) / 32767.0f, y = float(g_padLeftY.load()) / 32767.0f;
    stick(ImGuiKey_GamepadLStickLeft, -x);
    stick(ImGuiKey_GamepadLStickRight, x);
    stick(ImGuiKey_GamepadLStickUp, y);
    stick(ImGuiKey_GamepadLStickDown, -y);

    if (PadPressed(buttons, XAMINPUT_GAMEPAD_LEFT_SHOULDER))
        g_selectTab = (g_tab + kTabCount - 1) % kTabCount;
    if (PadPressed(buttons, XAMINPUT_GAMEPAD_RIGHT_SHOULDER))
        g_selectTab = (g_tab + 1) % kTabCount;
    if (PadPressed(buttons, XAMINPUT_GAMEPAD_BACK))
        SetOpen(false);
    g_backPressed = PadPressed(buttons, XAMINPUT_GAMEPAD_B) && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    g_previousButtons = buttons;

    // The mouse is free while open; in fullscreen the system cursor stays hidden unless shown.
    io.MouseDrawCursor = GameWindow::IsFullscreen() && !GameWindow::s_isFullscreenCursorVisible && !hid::IsInputDeviceController();
}

void CheatsMenu::Draw()
{
    ImGuiIO& io = ImGui::GetIO();
    if (!IsOpen())
    {
        io.MouseDrawCursor = false;
        return;
    }

    const float height = float(Video::s_viewportHeight), width = float(Video::s_viewportWidth);
    const float textSize = std::max(16.0f, height * 0.022f) * std::clamp(float(Config::CheatsMenuScale), 0.5f, 2.0f);
    const size_t fontIndex = textSize > 32.0f ? 1 : 0;
    ImFont* font = g_fonts[fontIndex];
    if (font == nullptr)
        return;
    const float scale = textSize / kFontSizes[fontIndex];
    const float unit = textSize / 13.0f; // imgui's sizes are made for its 13 px font

    // The menu's own style, scaled; the debug overlays keep imgui's default.
    const ImGuiStyle saved = ImGui::GetStyle();
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsDark(&style);
    style.WindowRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(8.0f, 5.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.ScaleAllSizes(unit);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = kText;
    colors[ImGuiCol_TextDisabled] = kTextDim;
    colors[ImGuiCol_WindowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.85f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.95f);
    colors[ImGuiCol_Border] = Gold(0.6f);
    colors[ImGuiCol_Separator] = kLine;
    colors[ImGuiCol_TitleBg] = kBlack;
    colors[ImGuiCol_TitleBgActive] = kBlack;
    colors[ImGuiCol_TitleBgCollapsed] = kBlack;
    for (ImGuiCol col : { ImGuiCol_FrameBg, ImGuiCol_Button, ImGuiCol_Header, ImGuiCol_Tab, ImGuiCol_TabDimmed })
        colors[col] = kFrame;
    for (ImGuiCol col : { ImGuiCol_FrameBgHovered, ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered, ImGuiCol_TabHovered })
        colors[col] = Gold(0.35f);
    for (ImGuiCol col : { ImGuiCol_FrameBgActive, ImGuiCol_ButtonActive, ImGuiCol_HeaderActive })
        colors[col] = Gold(0.6f);
    colors[ImGuiCol_TabSelected] = Gold(0.3f);
    colors[ImGuiCol_TabDimmedSelected] = Gold(0.3f);
    colors[ImGuiCol_TabSelectedOverline] = Gold();
    colors[ImGuiCol_TabDimmedSelectedOverline] = Gold();
    colors[ImGuiCol_CheckMark] = Gold();
    colors[ImGuiCol_SliderGrab] = Gold(0.8f);
    colors[ImGuiCol_SliderGrabActive] = Gold();
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ScrollbarGrab] = kFrame;
    colors[ImGuiCol_ScrollbarGrabHovered] = Gold(0.5f);
    colors[ImGuiCol_ScrollbarGrabActive] = Gold();
    colors[ImGuiCol_TextSelectedBg] = Gold(0.35f);
    colors[ImGuiCol_NavHighlight] = Gold();

    const ImVec2 size(std::min(width * 0.94f, std::max(height * 1.32f, textSize * 52.0f)), std::min(height * 0.9f, std::max(height * 0.825f, textSize * 27.5f)));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(width * 0.5f, height * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushFont(font);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    bool open = true;
    ImGui::PushStyleColor(ImGuiCol_Text, Gold()); // the title
    const bool visible = ImGui::Begin("Cheats", &open, flags);
    ImGui::PopStyleColor();
    if (visible)
    {
        ImGui::SetWindowFontScale(scale);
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
    ImGui::PopFont();
    style = saved;
    if (!open || g_backPressed)
        SetOpen(false);
    g_backPressed = false;
}
