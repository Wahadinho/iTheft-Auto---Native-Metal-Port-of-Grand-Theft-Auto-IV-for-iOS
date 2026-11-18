#include "system_menu.h"

#include <app.h>
#include <atomic>
#include <imgui.h>
#include <SDL.h>
#include <gpu/video.h>
#include <os/logger.h>

namespace
{
    enum Item : int { Resume, Quit, ItemCount };
    constexpr const char* kItemNames[ItemCount] = { "Resume", "Quit" };

    std::atomic<bool> g_open{ false };
    std::atomic<int> g_selected{ Resume };

    void Activate(int item)
    {
        switch (item)
        {
            case Resume:
                g_open = false;
                break;
            case Quit:
                LOGN("Quit selected in the menu");
                App::RequestExit();
                break;
        }
    }

    void Move(int delta)
    {
        g_selected = (g_selected + delta + ItemCount) % ItemCount;
    }
}

bool SystemMenu::IsOpen()
{
    return g_open;
}

void SystemMenu::OnKeyDown(int key, bool repeat)
{
    if (key == SDLK_ESCAPE && !repeat)
    {
        g_open = !g_open;
        g_selected = Resume;
        return;
    }
    if (!g_open)
        return;

    switch (key)
    {
        case SDLK_UP:     Move(-1); break;
        case SDLK_DOWN:   Move(+1); break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:  if (!repeat) Activate(g_selected); break;
    }
}

bool SystemMenu::OnPad(uint16_t buttons)
{
    static std::atomic<uint16_t> s_previous{ 0 };
    const uint16_t pressed = buttons & ~s_previous.exchange(buttons);

    if (pressed & kGuideButton)
    {
        g_open = !g_open;
        g_selected = Resume;
        return true;
    }
    if (!g_open)
        return false;

    if (pressed & XAMINPUT_GAMEPAD_DPAD_UP)
        Move(-1);
    if (pressed & XAMINPUT_GAMEPAD_DPAD_DOWN)
        Move(+1);
    if (pressed & XAMINPUT_GAMEPAD_A)
        Activate(g_selected);
    if (pressed & (XAMINPUT_GAMEPAD_B | XAMINPUT_GAMEPAD_BACK | XAMINPUT_GAMEPAD_START))
        g_open = false;
    return true;
}

void SystemMenu::Draw()
{
    if (!g_open)
        return;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float scale = std::max(1.0f, display.y / 360.0f);

    ImGui::SetNextWindowPos({ display.x * 0.5f, display.y * 0.5f }, ImGuiCond_Always, { 0.5f, 0.5f });
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 12.0f * scale, 10.0f * scale });
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 8.0f * scale, 6.0f * scale });
    if (ImGui::Begin("reliberty", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav))
    {
        ImGui::SetWindowFontScale(scale);
        ImGui::TextDisabled("reliberty");
        ImGui::Separator();
        const int selected = g_selected;
        for (int i = 0; i < ItemCount; i++)
        {
            if (ImGui::Selectable(kItemNames[i], i == selected, 0, { 80.0f * scale, 0.0f }))
                Activate(i);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}
