#include "ios_touch.h"
#include "imgui_menu.h"
#include "settings_menu.h"
#include <patches/gta4_controls.h>
#include <hid/hid.h>
#include <user/config.h>
#include <imgui.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace {
    constexpr float kPi = 3.14159265358979323846f;
    constexpr ImU32 kGlassIce   = IM_COL32(205, 228, 255, 255);
    constexpr ImU32 kGlassGreen = IM_COL32(92,  225, 138, 255);
    constexpr ImU32 kGlassRed   = IM_COL32(245, 98,  108, 255);
    constexpr ImU32 kGlassBlue  = IM_COL32(95,  178, 255, 255);
    constexpr ImU32 kGlassAmber = IM_COL32(250, 204, 82,  255);

    std::atomic<uint16_t> g_touchButtons{ 0 };
    std::atomic<int16_t> g_touchLX{ 0 }, g_touchLY{ 0 }, g_touchRX{ 0 }, g_touchRY{ 0 };
    std::atomic<uint8_t> g_touchLT{ 0 }, g_touchRT{ 0 };
    std::atomic<bool> g_touchUsed{ false };
    std::atomic<uint64_t> g_lastOnFootTickMs{ 0 };
    std::atomic<bool> g_customizeMode{ false };

    SDL_FingerID g_leftStickFinger = 0, g_rightStickFinger = 0, g_lookFinger = 0, g_ltFinger = 0, g_rtFinger = 0;
    ImVec2 g_leftStickOrigin{ 0.0f, 0.0f }, g_rightStickOrigin{ 0.0f, 0.0f }, g_lastLookPos{ 0.0f, 0.0f };
    float g_ltOriginY = 0.0f, g_rtOriginY = 0.0f;
    bool g_ltSlid = false;
    bool g_optsWasDown = false, g_modeToggleWasDown = false, g_hideToggleWasDown = false;
    bool g_aimLocked = false, g_aimBtnWasDown = false;
    uint64_t g_lastAimToggleMs = 0;
    int g_manualMode = 0; // 0=auto, 1=foot, 2=car
    int g_hideMode = 0;   // 0=all visible, 1=top bar hidden, 2=all controls hidden

    // Custom layout state
    std::unordered_map<std::string, ImVec2> g_customOffsets;
    bool g_layoutLoaded = false;
    int g_customizeTab = 0; // 0=foot, 1=car
    SDL_FingerID g_dragFinger = 0;
    std::string g_dragKey;
    ImVec2 g_dragStartFinger{ 0.0f, 0.0f };
    ImVec2 g_dragStartOffset{ 0.0f, 0.0f };
    bool g_custActionWasDown = false;

    struct FingerPoint { SDL_FingerID id; float x; float y; };

    struct ActionBtn {
        const char* key;
        const char* label; const char* sub; ImVec2 pos; float r; uint16_t mask;
        bool isLT; bool isRT; bool isPill; float halfW; float halfH; ImU32 tint;
    };

    ActionBtn MakeCircle(const char* key, const char* lbl, const char* sub, ImVec2 p, float r, uint16_t m, ImU32 tint) {
        return { key, lbl, sub, p, r, m, false, false, false, 0, 0, tint };
    }
    ActionBtn MakePill(const char* key, const char* lbl, const char* sub, ImVec2 p, float hw, float hh, uint16_t m, bool lt, bool rt, ImU32 tint) {
        return { key, lbl, sub, p, 0, m, lt, rt, true, hw, hh, tint };
    }

    std::filesystem::path GetLayoutPath() {
        return Config::GetConfigPath().parent_path() / "touch_layout.cfg";
    }

    void LoadCustomLayoutOnce() {
        if (g_layoutLoaded) return;
        g_layoutLoaded = true;
        std::ifstream in(GetLayoutPath());
        if (!in) return;
        std::string key;
        float dx = 0.0f, dy = 0.0f;
        while (in >> key >> dx >> dy) {
            g_customOffsets[key] = ImVec2(std::clamp(dx, -0.9f, 0.9f), std::clamp(dy, -0.9f, 0.9f));
        }
    }

    void SaveCustomLayout() {
        std::ofstream out(GetLayoutPath(), std::ios::trunc);
        if (!out) return;
        for (const auto& [k, v] : g_customOffsets) {
            if (std::abs(v.x) > 0.0005f || std::abs(v.y) > 0.0005f)
                out << k << " " << v.x << " " << v.y << "\n";
        }
    }

    ImVec2 ApplyOffset(const char* key, ImVec2 base, float w, float h, float padX, float padY) {
        auto it = g_customOffsets.find(key);
        if (it == g_customOffsets.end()) return base;
        return ImVec2(
            std::clamp(base.x + it->second.x * w, padX, std::max(padX, w - padX)),
            std::clamp(base.y + it->second.y * h, padY, std::max(padY, h - padY))
        );
    }

    void ResetTouchState() {
        g_leftStickFinger = 0; g_rightStickFinger = 0; g_lookFinger = 0; g_ltFinger = 0; g_rtFinger = 0; g_ltSlid = false;
        g_optsWasDown = false; g_modeToggleWasDown = false; g_hideToggleWasDown = false;
        g_aimLocked = false; g_aimBtnWasDown = false;
        g_touchButtons.store(0, std::memory_order_relaxed);
        g_touchLX.store(0, std::memory_order_relaxed);
        g_touchLY.store(0, std::memory_order_relaxed);
        g_touchRX.store(0, std::memory_order_relaxed);
        g_touchRY.store(0, std::memory_order_relaxed);
        g_touchLT.store(0, std::memory_order_relaxed);
        g_touchRT.store(0, std::memory_order_relaxed);
    }

    std::vector<FingerPoint> GetActiveFingers(float dispW, float dispH) {
        std::vector<FingerPoint> result;
        int numDevices = 0;
        if (SDL_TouchID* devices = SDL_GetTouchDevices(&numDevices)) {
            for (int d = 0; d < numDevices; ++d) {
                int numFingers = 0;
                if (SDL_Finger** fingers = SDL_GetTouchFingers(devices[d], &numFingers)) {
                    for (int i = 0; i < numFingers; ++i)
                        if (fingers[i])
                            result.push_back({ fingers[i]->id, fingers[i]->x * dispW, fingers[i]->y * dispH });
                    SDL_free(fingers);
                }
            }
            SDL_free(devices);
        }
        return result;
    }

    int16_t FloatToThumb(float v) {
        v = std::clamp(v, -1.0f, 1.0f);
        return std::abs(v) < 0.07f ? 0 : static_cast<int16_t>(v * 32767.0f);
    }

    float TouchAlphaFactor() {
        return g_customizeMode.load(std::memory_order_relaxed) ? 0.92f : std::clamp(float(Config::TouchOpacity), 0.20f, 1.0f);
    }

    ImU32 ColA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        uint8_t scaled = static_cast<uint8_t>(std::clamp(float(a) * TouchAlphaFactor(), 0.0f, 255.0f));
        return IM_COL32(r, g, b, scaled);
    }

    ImU32 WithAlpha(ImU32 col, uint8_t a) {
        uint8_t scaled = static_cast<uint8_t>(std::clamp(float(a) * TouchAlphaFactor(), 0.0f, 255.0f));
        return (col & 0x00FFFFFFu) | (static_cast<ImU32>(scaled) << 24);
    }

    void DrawLiquidGlassCircle(ImDrawList* dl, ImVec2 c, float r, bool active, ImU32 tintRgb, float unit) {
        dl->AddCircleFilled(ImVec2(c.x, c.y + 2.6f * unit), r + 1.6f * unit, ColA(0, 0, 0, 30), 40);
        dl->AddCircleFilled(ImVec2(c.x, c.y + 1.1f * unit), r + 0.5f * unit, ColA(0, 0, 0, 42), 40);
        if (active)
            dl->AddCircleFilled(c, r + 3.0f * unit, WithAlpha(tintRgb, 54), 40);

        dl->AddCircleFilled(c, r, active ? ColA(20, 26, 38, 86) : ColA(12, 16, 26, 54), 40);
        dl->AddCircleFilled(c, r, active ? WithAlpha(tintRgb, 138) : WithAlpha(tintRgb, 22), 40);
        dl->AddCircleFilled(c, r * 0.92f, active ? ColA(255, 255, 255, 32) : ColA(215, 232, 255, 14), 36);

        dl->PathClear();
        dl->PathArcTo(c, r - 1.2f * unit, -kPi * 0.80f, -kPi * 0.20f, 20);
        dl->PathStroke(active ? ColA(255, 255, 255, 235) : ColA(255, 255, 255, 160), ImDrawFlags_None, 1.35f * unit);

        dl->PathClear();
        dl->PathArcTo(c, r - 1.2f * unit, kPi * 0.22f, kPi * 0.78f, 16);
        dl->PathStroke(active ? ColA(210, 238, 255, 128) : ColA(185, 222, 255, 62), ImDrawFlags_None, 1.0f * unit);

        dl->AddCircle(c, r, active ? ColA(255, 255, 255, 238) : ColA(255, 255, 255, 110), 40, 1.1f * unit);
    }

    void DrawLiquidGlassPill(ImDrawList* dl, ImVec2 c, float halfW, float halfH, bool active, ImU32 tintRgb, float unit) {
        const float rounding = std::min(halfH, 16.0f * unit);
        ImVec2 p0(c.x - halfW, c.y - halfH), p1(c.x + halfW, c.y + halfH);

        dl->AddRectFilled(ImVec2(p0.x - 0.8f * unit, p0.y + 2.0f * unit),
            ImVec2(p1.x + 0.8f * unit, p1.y + 2.6f * unit), ColA(0, 0, 0, 32), rounding + unit);
        if (active)
            dl->AddRectFilled(ImVec2(p0.x - 2.2f * unit, p0.y - 2.2f * unit),
                ImVec2(p1.x + 2.2f * unit, p1.y + 2.2f * unit), WithAlpha(tintRgb, 52), rounding + 2.2f * unit);

        dl->AddRectFilled(p0, p1, active ? ColA(20, 26, 38, 86) : ColA(12, 16, 26, 54), rounding);
        dl->AddRectFilled(p0, p1, active ? WithAlpha(tintRgb, 138) : WithAlpha(tintRgb, 22), rounding);

        const float insetX = std::min(halfW * 0.35f, rounding * 0.75f);
        dl->AddLine(ImVec2(p0.x + insetX, p0.y + 1.3f * unit), ImVec2(p1.x - insetX, p0.y + 1.3f * unit),
            active ? ColA(255, 255, 255, 225) : ColA(255, 255, 255, 150), 1.2f * unit);
        dl->AddRectFilled(ImVec2(p0.x + 1.6f * unit, p0.y + 1.4f * unit),
            ImVec2(p1.x - 1.6f * unit, c.y), ColA(255, 255, 255, active ? 28 : 14), rounding);
        dl->AddLine(ImVec2(p0.x + insetX, p1.y - 1.2f * unit), ImVec2(p1.x - insetX, p1.y - 1.2f * unit),
            ColA(185, 222, 255, active ? 112 : 56), 0.9f * unit);
        dl->AddRect(p0, p1, active ? ColA(255, 255, 255, 238) : ColA(255, 255, 255, 108), rounding, 0, 1.1f * unit);
    }

    void DrawCenteredLabel(ImDrawList* dl, ImFont* font, float fontSize, ImVec2 center, const char* text, ImU32 col) {
        ImVec2 ts = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
        ImVec2 pos(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f);
        dl->AddText(font, fontSize, ImVec2(pos.x, pos.y + 1.1f), ColA(0, 0, 0, 150), text);
        dl->AddText(font, fontSize, pos, col, text);
    }

    void DrawDualLabel(ImDrawList* dl, ImFont* font, float mainSz, float subSz, ImVec2 center, const char* mainTxt, const char* subTxt, ImU32 col) {
        if (!subTxt || !subTxt[0]) { DrawCenteredLabel(dl, font, mainSz, center, mainTxt, col); return; }
        DrawCenteredLabel(dl, font, mainSz, ImVec2(center.x, center.y - subSz * 0.38f), mainTxt, col);
        DrawCenteredLabel(dl, font, subSz, ImVec2(center.x, center.y + mainSz * 0.54f), subTxt, ColA(220, 234, 250, 170));
    }

    void DrawChevron(ImDrawList* dl, ImVec2 c, float size, int dir, ImU32 col, float thickness) {
        ImVec2 pts[3];
        const float h = size * 0.52f, w = size * 0.85f;
        if (dir == 0)      { pts[0] = { c.x - w, c.y + h }; pts[1] = { c.x, c.y - h }; pts[2] = { c.x + w, c.y + h }; }
        else if (dir == 1) { pts[0] = { c.x - w, c.y - h }; pts[1] = { c.x, c.y + h }; pts[2] = { c.x + w, c.y - h }; }
        else if (dir == 2) { pts[0] = { c.x + h, c.y - w }; pts[1] = { c.x - h, c.y }; pts[2] = { c.x + h, c.y + w }; }
        else               { pts[0] = { c.x - h, c.y - w }; pts[1] = { c.x + h, c.y }; pts[2] = { c.x - h, c.y + w }; }
        dl->AddPolyline(pts, 3, col, ImDrawFlags_None, thickness);
    }
}

void IOSTouch::NotifyOnFootCamera() {
    g_lastOnFootTickMs.store(SDL_GetTicks(), std::memory_order_relaxed);
}

bool IOSTouch::IsActive() { return g_touchUsed.load(std::memory_order_relaxed); }

void IOSTouch::SetCustomizeMode(bool enabled) {
    g_customizeMode.store(enabled, std::memory_order_relaxed);
    g_dragFinger = 0;
    g_dragKey.clear();
    g_custActionWasDown = true; // ignore tap that opened customize mode
    if (enabled) g_hideMode = 0;
    ResetTouchState();
}

bool IOSTouch::IsCustomizeMode() {
    return g_customizeMode.load(std::memory_order_relaxed);
}

void IOSTouch::ResetCustomLayout() {
    g_customOffsets.clear();
    g_layoutLoaded = true;
    SaveCustomLayout();
}

void IOSTouch::MergeInput(XAMINPUT_GAMEPAD& pad) {
    const uint16_t btns = g_touchButtons.load(std::memory_order_relaxed);
    if (btns != 0) { pad.wButtons |= btns; g_touchUsed.store(true, std::memory_order_relaxed); }
    if (int16_t v = g_touchLX.load(std::memory_order_relaxed)) { pad.sThumbLX = v; g_touchUsed.store(true, std::memory_order_relaxed); }
    if (int16_t v = g_touchLY.load(std::memory_order_relaxed)) { pad.sThumbLY = v; g_touchUsed.store(true, std::memory_order_relaxed); }
    if (int16_t v = g_touchRX.load(std::memory_order_relaxed)) { pad.sThumbRX = v; g_touchUsed.store(true, std::memory_order_relaxed); }
    if (int16_t v = g_touchRY.load(std::memory_order_relaxed)) { pad.sThumbRY = v; g_touchUsed.store(true, std::memory_order_relaxed); }
    if (uint8_t v = g_touchLT.load(std::memory_order_relaxed)) { pad.bLeftTrigger = std::max(pad.bLeftTrigger, v); g_touchUsed.store(true, std::memory_order_relaxed); }
    if (uint8_t v = g_touchRT.load(std::memory_order_relaxed)) { pad.bRightTrigger = std::max(pad.bRightTrigger, v); g_touchUsed.store(true, std::memory_order_relaxed); }
}

void IOSTouch::DrawOverlay() {
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    if (!ImGui::GetCurrentContext() || !ImGui::GetFont()) return;
    if (ImGuiMenu::AnyOpen()) { ResetTouchState(); return; }

    LoadCustomLayoutOnce();

    ImGuiIO& io = ImGui::GetIO();
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    if (w <= 0.0f || h <= 0.0f) return;

    ImFont* font = (io.Fonts->Fonts.Size > 1) ? io.Fonts->Fonts[1] : ImGui::GetFont();
    const float u = (std::min(w, h) / 530.0f) * std::clamp(float(Config::TouchScale), 0.75f, 1.40f);
    const bool customizing = g_customizeMode.load(std::memory_order_relaxed);

    const bool pauseMenu = !customizing && GTA4Controls::IsPauseMenuActive();
    const uint64_t nowMs = SDL_GetTicks();
    const uint64_t lastOnFoot = g_lastOnFootTickMs.load(std::memory_order_relaxed);
    const bool autoInVehicle = (lastOnFoot != 0) && (nowMs > lastOnFoot + 300);
    const bool inVehicle = customizing ? (g_customizeTab == 1)
                                       : (!pauseMenu && (g_manualMode == 2 || (g_manualMode == 0 && autoInVehicle)));

    auto fingers = GetActiveFingers(w, h);

    const float stickOuterR = 52.0f * u, stickInnerR = 19.5f * u;
    const ImVec2 stickBase = ApplyOffset("stick", { 92.0f * u, h - 102.0f * u }, w, h, stickOuterR + 4.0f * u, stickOuterR + 4.0f * u);
    const bool useRightStick = bool(Config::TouchRightStick);
    const float rStickOuterR = 46.0f * u, rStickInnerR = 17.5f * u;
    const ImVec2 rStickBase = ApplyOffset("rstick", { w - 216.0f * u, h - 98.0f * u }, w, h, rStickOuterR + 4.0f * u, rStickOuterR + 4.0f * u);
    const float dpadOuterR = 38.0f * u, dpadArm = 21.5f * u;
    const ImVec2 dpadCenter = ApplyOffset("dpad", { 206.0f * u, h - 66.0f * u }, w, h, dpadOuterR + 4.0f * u, dpadOuterR + 4.0f * u);

    const float dockY = 22.0f * u, dockHalfH = 13.5f * u, dockSlotW = 50.0f * u;
    const int dockCount = 6;
    const float dockHalfW = (dockSlotW * dockCount) * 0.5f + 6.0f * u;
    const ImVec2 dockCenter = ApplyOffset("dock", { w * 0.5f, dockY }, w, h, dockHalfW + 4.0f * u, dockHalfH + 4.0f * u);
    const float hideHalfW = 24.0f * u, hideHalfH = 13.5f * u;
    const ImVec2 hideCenter = ApplyOffset("hide", { w - 36.0f * u, dockY }, w, h, hideHalfW + 4.0f * u, hideHalfH + 4.0f * u);

    const char* modeLabel = (g_manualMode == 1) ? "FOOT*" : (g_manualMode == 2) ? "CAR*" : (inVehicle ? "CAR" : "FOOT");
    struct DockItem { const char* label; uint16_t mask; int special; ImU32 tint; };
    const DockItem dockItems[dockCount] = {
        { inVehicle ? "HORN" : "L3", XAMINPUT_GAMEPAD_LEFT_THUMB,  0, kGlassIce },
        { "CAM",                     XAMINPUT_GAMEPAD_BACK,        0, kGlassIce },
        { "PAUSE",                   XAMINPUT_GAMEPAD_START,       0, kGlassIce },
        { "LOOK",                    XAMINPUT_GAMEPAD_RIGHT_THUMB, 0, kGlassIce },
        { modeLabel,                 0,                            2, IM_COL32(130, 225, 255, 255) },
        { "OPTS",                    0,                            1, kGlassAmber },
    };

    std::vector<ActionBtn> layout;
    auto addCircle = [&](const char* key, const char* lbl, const char* sub, ImVec2 base, float r, uint16_t m, ImU32 tint) {
        layout.push_back(MakeCircle(key, lbl, sub, ApplyOffset(key, base, w, h, r + 4.0f * u, r + 4.0f * u), r, m, tint));
    };
    auto addPill = [&](const char* key, const char* lbl, const char* sub, ImVec2 base, float hw, float hh, uint16_t m, bool lt, bool rt, ImU32 tint) {
        layout.push_back(MakePill(key, lbl, sub, ApplyOffset(key, base, w, h, hw + 4.0f * u, hh + 4.0f * u), hw, hh, m, lt, rt, tint));
    };

    if (pauseMenu) {
        addCircle("p_a",  "SELECT", "A",  { w - 76.0f * u,  h - 74.0f * u  }, 25.0f * u, XAMINPUT_GAMEPAD_A, kGlassGreen);
        addCircle("p_b",  "BACK",   "B",  { w - 144.0f * u, h - 74.0f * u  }, 23.0f * u, XAMINPUT_GAMEPAD_B, kGlassRed);
        addPill  ("p_lb", "< TAB",  "LB", { w - 144.0f * u, h - 140.0f * u }, 30.0f * u, 16.0f * u, XAMINPUT_GAMEPAD_LEFT_SHOULDER,  false, false, kGlassIce);
        addPill  ("p_rb", "TAB >",  "RB", { w - 76.0f * u,  h - 140.0f * u }, 30.0f * u, 16.0f * u, XAMINPUT_GAMEPAD_RIGHT_SHOULDER, false, false, kGlassIce);
        addPill  ("p_lt", "ZOOM-",  "LT", { 60.0f * u,      h - 184.0f * u }, 28.0f * u, 15.0f * u, 0, true,  false, kGlassIce);
        addPill  ("p_rt", "ZOOM+",  "RT", { 126.0f * u,     h - 184.0f * u }, 28.0f * u, 15.0f * u, 0, false, true,  kGlassIce);
    } else if (inVehicle) {
        addPill  ("c_rt", "GAS",   "RT", { w - 60.0f * u,  h - 86.0f * u  }, 33.0f * u, 42.0f * u, 0, false, true,  kGlassGreen);
        addPill  ("c_lt", "BRAKE", "LT", { w - 134.0f * u, h - 78.0f * u  }, 31.0f * u, 31.0f * u, 0, true,  false, kGlassRed);
        addPill  ("c_rb", "DRIFT", "RB", { w - 60.0f * u,  h - 158.0f * u }, 31.0f * u, 16.0f * u, XAMINPUT_GAMEPAD_RIGHT_SHOULDER, false, false, kGlassAmber);
        addCircle("c_y",  "EXIT",  "Y",  { w - 134.0f * u, h - 144.0f * u }, 21.0f * u, XAMINPUT_GAMEPAD_Y, kGlassAmber);
        addPill  ("c_lb", "SHOOT", "LB", { 66.0f * u,      h - 186.0f * u }, 31.0f * u, 16.0f * u, XAMINPUT_GAMEPAD_LEFT_SHOULDER,  false, false, IM_COL32(245, 160, 75, 255));
        addPill  ("c_x",  "WEAP",  "X",  { 136.0f * u,     h - 186.0f * u }, 25.0f * u, 15.0f * u, XAMINPUT_GAMEPAD_X, false, false, kGlassBlue);
        addCircle("c_b",  "CINE",  "B",  { w - 200.0f * u, h - 72.0f * u  }, 18.0f * u, XAMINPUT_GAMEPAD_B, kGlassIce);
        addCircle("c_a",  "ANS",   "A",  { w - 200.0f * u, h - 130.0f * u }, 19.5f * u, XAMINPUT_GAMEPAD_A, kGlassGreen);
    } else {
        const ImVec2 fc(w - 94.0f * u, h - 98.0f * u);
        const float sp = 41.0f * u, fr = 21.0f * u;
        addCircle("f_a",  "RUN",   "A",  { fc.x,      fc.y + sp }, fr, XAMINPUT_GAMEPAD_A, kGlassGreen);
        addCircle("f_b",  "HIT",   "B",  { fc.x + sp, fc.y      }, fr, XAMINPUT_GAMEPAD_B, kGlassRed);
        addCircle("f_x",  "JUMP",  "X",  { fc.x - sp, fc.y      }, fr, XAMINPUT_GAMEPAD_X, kGlassBlue);
        addCircle("f_y",  "CAR",   "Y",  { fc.x,      fc.y - sp }, fr, XAMINPUT_GAMEPAD_Y, kGlassAmber);
        addPill  ("f_rt", "FIRE",  "RT", { w - 62.0f * u,  h - 204.0f * u }, 32.0f * u, 19.0f * u, 0, false, true,  kGlassAmber);
        addPill  ("f_rb", "COVER", "RB", { w - 128.0f * u, h - 190.0f * u }, 27.0f * u, 15.0f * u, XAMINPUT_GAMEPAD_RIGHT_SHOULDER, false, false, kGlassIce);
        addPill  ("f_lt", g_aimLocked ? "LOCK" : "AIM", "LT", { 62.0f * u, h - 204.0f * u }, 32.0f * u, 19.0f * u, 0, true, false, kGlassAmber);
        addPill  ("f_lb", "ACT",   "LB", { 128.0f * u,     h - 190.0f * u }, 25.0f * u, 15.0f * u, XAMINPUT_GAMEPAD_LEFT_SHOULDER,  false, false, kGlassIce);
    }

    ImDrawList* dl = ImGui::GetForegroundDrawList();

    // --- CUSTOMIZE LAYOUT MODE ---
    if (customizing) {
        ResetTouchState();
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), IM_COL32(0, 0, 0, 95));

        const float barY = h * 0.42f;
        const float btnW = 54.0f * u, btnH = 17.0f * u, gap = 12.0f * u;
        const ImVec2 modeBtnPos(w * 0.5f - (btnW * 2.0f + gap), barY);
        const ImVec2 resetBtnPos(w * 0.5f, barY);
        const ImVec2 doneBtnPos(w * 0.5f + (btnW * 2.0f + gap), barY);

        bool anyBarDown = false, modeHit = false, resetHit = false, doneHit = false;
        bool dragStillDown = false;

        for (const auto& f : fingers) {
            if (g_dragFinger != 0 && f.id == g_dragFinger) {
                dragStillDown = true;
                g_customOffsets[g_dragKey] = ImVec2(
                    std::clamp(g_dragStartOffset.x + (f.x - g_dragStartFinger.x) / w, -0.9f, 0.9f),
                    std::clamp(g_dragStartOffset.y + (f.y - g_dragStartFinger.y) / h, -0.9f, 0.9f)
                );
                continue;
            }
            if (std::abs(f.x - modeBtnPos.x) <= btnW && std::abs(f.y - modeBtnPos.y) <= btnH * 1.25f) { anyBarDown = modeHit = true; continue; }
            if (std::abs(f.x - resetBtnPos.x) <= btnW && std::abs(f.y - resetBtnPos.y) <= btnH * 1.25f) { anyBarDown = resetHit = true; continue; }
            if (std::abs(f.x - doneBtnPos.x) <= btnW && std::abs(f.y - doneBtnPos.y) <= btnH * 1.25f) { anyBarDown = doneHit = true; continue; }

            if (g_dragFinger == 0) {
                std::string picked;
                if (std::abs(f.x - hideCenter.x) <= hideHalfW * 1.35f && std::abs(f.y - hideCenter.y) <= hideHalfH * 1.5f) picked = "hide";
                else if (std::abs(f.x - dockCenter.x) <= dockHalfW && std::abs(f.y - dockCenter.y) <= dockHalfH * 1.5f) picked = "dock";
                else {
                    for (const auto& b : layout) {
                        bool hit = b.isPill
                            ? (std::abs(f.x - b.pos.x) <= b.halfW * 1.25f && std::abs(f.y - b.pos.y) <= b.halfH * 1.25f)
                            : (std::hypot(f.x - b.pos.x, f.y - b.pos.y) <= b.r * 1.3f);
                        if (hit) { picked = b.key; break; }
                    }
                }
                if (picked.empty() && useRightStick && std::hypot(f.x - rStickBase.x, f.y - rStickBase.y) <= rStickOuterR * 1.25f) picked = "rstick";
                if (picked.empty() && std::hypot(f.x - dpadCenter.x, f.y - dpadCenter.y) <= dpadOuterR * 1.25f) picked = "dpad";
                if (picked.empty() && std::hypot(f.x - stickBase.x, f.y - stickBase.y) <= stickOuterR * 1.25f) picked = "stick";

                if (!picked.empty()) {
                    g_dragFinger = f.id;
                    g_dragKey = picked;
                    g_dragStartFinger = { f.x, f.y };
                    g_dragStartOffset = g_customOffsets.count(picked) ? g_customOffsets[picked] : ImVec2(0.0f, 0.0f);
                    dragStillDown = true;
                }
            }
        }

        if (!dragStillDown) { g_dragFinger = 0; g_dragKey.clear(); }

        if (anyBarDown && !g_custActionWasDown) {
            if (modeHit) { g_customizeTab = 1 - g_customizeTab; }
            else if (resetHit) { g_customOffsets.clear(); SaveCustomLayout(); }
            else if (doneHit) { SaveCustomLayout(); g_customizeMode.store(false, std::memory_order_relaxed); g_custActionWasDown = true; return; }
        }
        g_custActionWasDown = anyBarDown;

        // Draw all editable controls with highlight on the dragged one
        auto drawEditRing = [&](ImVec2 c, float r, bool selected) {
            dl->AddCircle(c, r + 3.0f * u, selected ? IM_COL32(255, 215, 70, 245) : IM_COL32(255, 225, 130, 85), 36, selected ? 2.6f * u : 1.1f * u);
        };
        auto drawEditRect = [&](ImVec2 c, float hw, float hh, bool selected) {
            float rnd = std::min(hh, 16.0f * u);
            dl->AddRect(ImVec2(c.x - hw - 3.0f * u, c.y - hh - 3.0f * u), ImVec2(c.x + hw + 3.0f * u, c.y + hh + 3.0f * u),
                selected ? IM_COL32(255, 215, 70, 245) : IM_COL32(255, 225, 130, 85), rnd + 3.0f * u, 0, selected ? 2.6f * u : 1.1f * u);
        };

        DrawLiquidGlassCircle(dl, stickBase, stickOuterR, g_dragKey == "stick", kGlassIce, u);
        DrawLiquidGlassCircle(dl, stickBase, stickInnerR, g_dragKey == "stick", kGlassAmber, u);
        drawEditRing(stickBase, stickOuterR, g_dragKey == "stick");

        if (useRightStick) {
            DrawLiquidGlassCircle(dl, rStickBase, rStickOuterR, g_dragKey == "rstick", kGlassIce, u);
            DrawLiquidGlassCircle(dl, rStickBase, rStickInnerR, g_dragKey == "rstick", kGlassBlue, u);
            DrawCenteredLabel(dl, font, 10.0f * u, rStickBase, "R", IM_COL32(255, 255, 255, 230));
            drawEditRing(rStickBase, rStickOuterR, g_dragKey == "rstick");
        }
        DrawLiquidGlassCircle(dl, dpadCenter, dpadOuterR, g_dragKey == "dpad", kGlassIce, u);
        drawEditRing(dpadCenter, dpadOuterR, g_dragKey == "dpad");
        for (int dir = 0; dir < 4; ++dir) {
            ImVec2 dp = dpadCenter;
            if (dir == 0) dp.y -= dpadArm; else if (dir == 1) dp.y += dpadArm;
            else if (dir == 2) dp.x -= dpadArm; else dp.x += dpadArm;
            DrawChevron(dl, dp, 5.8f * u, dir, ColA(255, 255, 255, 210), 1.6f * u);
        }

        for (const auto& b : layout) {
            bool sel = (g_dragKey == b.key);
            if (b.isPill) {
                DrawLiquidGlassPill(dl, b.pos, b.halfW, b.halfH, sel, b.tint, u);
                DrawDualLabel(dl, font, 11.5f * u, 8.8f * u, b.pos, b.label, b.sub, ColA(255, 255, 255, 245));
                drawEditRect(b.pos, b.halfW, b.halfH, sel);
            } else {
                DrawLiquidGlassCircle(dl, b.pos, b.r, sel, b.tint, u);
                DrawDualLabel(dl, font, 11.5f * u, 8.8f * u, b.pos, b.label, b.sub, ColA(255, 255, 255, 245));
                drawEditRing(b.pos, b.r, sel);
            }
        }

        DrawLiquidGlassPill(dl, dockCenter, dockHalfW, dockHalfH, g_dragKey == "dock", kGlassIce, u);
        drawEditRect(dockCenter, dockHalfW, dockHalfH, g_dragKey == "dock");
        DrawCenteredLabel(dl, font, 10.5f * u, dockCenter, "TOP BAR (DRAG)", ColA(245, 250, 255, 235));

        DrawLiquidGlassPill(dl, hideCenter, hideHalfW, hideHalfH, g_dragKey == "hide", kGlassIce, u);
        drawEditRect(hideCenter, hideHalfW, hideHalfH, g_dragKey == "hide");
        DrawCenteredLabel(dl, font, 10.0f * u, hideCenter, "HIDE", ColA(245, 250, 255, 235));

        // Center Editor Control Bar
        DrawCenteredLabel(dl, font, 13.0f * u, ImVec2(w * 0.5f, barY - 30.0f * u),
            g_customizeTab == 0 ? "Customize Touch Layout (On-Foot) — Drag any control"
                                : "Customize Touch Layout (In-Vehicle) — Drag any control",
            IM_COL32(255, 235, 165, 245));
        DrawLiquidGlassPill(dl, modeBtnPos, btnW, btnH, modeHit, kGlassBlue, u);
        DrawCenteredLabel(dl, font, 11.5f * u, modeBtnPos, g_customizeTab == 0 ? "EDIT: CAR" : "EDIT: FOOT", IM_COL32(255, 255, 255, 245));
        DrawLiquidGlassPill(dl, resetBtnPos, btnW, btnH, resetHit, kGlassRed, u);
        DrawCenteredLabel(dl, font, 11.5f * u, resetBtnPos, "RESET", IM_COL32(255, 255, 255, 245));
        DrawLiquidGlassPill(dl, doneBtnPos, btnW, btnH, doneHit, kGlassGreen, u);
        DrawCenteredLabel(dl, font, 11.5f * u, doneBtnPos, "DONE", IM_COL32(255, 255, 255, 245));
        return;
    }

    // --- NORMAL GAMEPLAY MODE ---
    uint16_t buttons = 0; uint8_t lt = 0, rt = 0; float lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
    bool leftStickStillDown = false, rightStickStillDown = false, lookStillDown = false, ltStillDown = false, rtStillDown = false, optsDownNow = false, modeDownNow = false, hideDownNow = false, aimBtnDownNow = false;
    auto calcAnalogTrigger = [&](float dy) -> uint8_t {
        const float dz = 10.0f * u, rng = 64.0f * u;
        if (dy <= dz) return 255;
        return static_cast<uint8_t>(std::clamp(1.0f - (dy - dz) / rng, 0.08f, 1.0f) * 255.0f + 0.5f);
    };

    for (const auto& f : fingers) {
        if (std::abs(f.x - hideCenter.x) <= hideHalfW * 1.35f && std::abs(f.y - hideCenter.y) <= hideHalfH * 1.55f) {
            hideDownNow = true;
            continue;
        }
        if (g_hideMode == 2) continue;

        if (g_leftStickFinger != 0 && f.id == g_leftStickFinger) {
            leftStickStillDown = true;
            lx = std::clamp((f.x - g_leftStickOrigin.x) / stickOuterR, -1.0f, 1.0f);
            ly = std::clamp(-(f.y - g_leftStickOrigin.y) / stickOuterR, -1.0f, 1.0f);
            continue;
        }
        if (useRightStick && g_rightStickFinger != 0 && f.id == g_rightStickFinger) {
            rightStickStillDown = true;
            rx = std::clamp((f.x - g_rightStickOrigin.x) / rStickOuterR, -1.0f, 1.0f);
            ry = std::clamp(-(f.y - g_rightStickOrigin.y) / rStickOuterR, -1.0f, 1.0f);
            continue;
        }
        if (!useRightStick && g_lookFinger != 0 && f.id == g_lookFinger) {
            lookStillDown = true;
            float dx = f.x - g_lastLookPos.x, dy = f.y - g_lastLookPos.y;
            g_lastLookPos = { f.x, f.y };
            const float sens = 0.0036f / std::max(u, 0.5f);
            hid::AddLookDelta(dx * sens, -dy * sens);
            continue;
        }
        if (g_ltFinger != 0 && f.id == g_ltFinger) {
            ltStillDown = true;
            float dy = f.y - g_ltOriginY;
            if (dy > 10.0f * u) g_ltSlid = true;
            if (g_ltSlid) { lt = calcAnalogTrigger(dy); g_aimLocked = false; }
            else if (!inVehicle && !pauseMenu && Config::TouchAimToggle) aimBtnDownNow = true;
            else lt = 255;
            continue;
        }
        if (g_rtFinger != 0 && f.id == g_rtFinger) {
            rtStillDown = true;
            rt = calcAnalogTrigger(f.y - g_rtOriginY);
            continue;
        }

        if (g_hideMode == 0 && std::abs(f.x - dockCenter.x) <= dockHalfW && std::abs(f.y - dockCenter.y) <= dockHalfH * 1.45f) {
            float relX = f.x - (dockCenter.x - (dockSlotW * dockCount) * 0.5f);
            int idx = std::clamp(static_cast<int>(relX / dockSlotW), 0, dockCount - 1);
            if (dockItems[idx].special == 1) optsDownNow = true;
            else if (dockItems[idx].special == 2) modeDownNow = true;
            else buttons |= dockItems[idx].mask;
            continue;
        }

        bool hitBtn = false;
        for (const auto& b : layout) {
            bool hit = b.isPill
                ? (std::abs(f.x - b.pos.x) <= b.halfW * 1.30f && std::abs(f.y - b.pos.y) <= b.halfH * 1.35f)
                : (std::hypot(f.x - b.pos.x, f.y - b.pos.y) <= b.r * 1.25f);
            if (hit) {
                buttons |= b.mask;
                if (b.isLT) {
                    if (g_ltFinger == 0) { g_ltFinger = f.id; g_ltOriginY = f.y; g_ltSlid = false; ltStillDown = true; }
                    if (!inVehicle && !pauseMenu && Config::TouchAimToggle) aimBtnDownNow = true; else lt = 255;
                }
                if (b.isRT) {
                    if (g_rtFinger == 0) { g_rtFinger = f.id; g_rtOriginY = f.y; rtStillDown = true; }
                    rt = 255;
                }
                hitBtn = true;
                break;
            }
        }
        if (hitBtn) continue;

        float ddx = f.x - dpadCenter.x, ddy = f.y - dpadCenter.y;
        float ddist = std::hypot(ddx, ddy);
        if (ddist <= dpadOuterR * 1.22f && ddist >= 5.5f * u) {
            if (std::abs(ddx) > std::abs(ddy))
                buttons |= (ddx < 0.0f) ? XAMINPUT_GAMEPAD_DPAD_LEFT : XAMINPUT_GAMEPAD_DPAD_RIGHT;
            else
                buttons |= (ddy < 0.0f) ? XAMINPUT_GAMEPAD_DPAD_UP : XAMINPUT_GAMEPAD_DPAD_DOWN;
            continue;
        }

        if (g_leftStickFinger == 0 && std::hypot(f.x - stickBase.x, f.y - stickBase.y) <= stickOuterR * 1.25f) {
            g_leftStickFinger = f.id;
            g_leftStickOrigin = ImVec2(
                std::clamp(f.x, stickOuterR + 10.0f * u, std::max(stickOuterR + 10.0f * u, w - stickOuterR - 10.0f * u)),
                std::clamp(f.y, stickOuterR + 10.0f * u, std::max(stickOuterR + 10.0f * u, h - stickOuterR - 10.0f * u)));
            leftStickStillDown = true;
            lx = std::clamp((f.x - g_leftStickOrigin.x) / stickOuterR, -1.0f, 1.0f);
            ly = std::clamp(-(f.y - g_leftStickOrigin.y) / stickOuterR, -1.0f, 1.0f);
            continue;
        }

        if (useRightStick && g_rightStickFinger == 0 && std::hypot(f.x - rStickBase.x, f.y - rStickBase.y) <= rStickOuterR * 1.35f) {
            g_rightStickFinger = f.id;
            g_rightStickOrigin = rStickBase;
            rightStickStillDown = true;
            rx = std::clamp((f.x - g_rightStickOrigin.x) / rStickOuterR, -1.0f, 1.0f);
            ry = std::clamp(-(f.y - g_rightStickOrigin.y) / rStickOuterR, -1.0f, 1.0f);
            continue;
        }
        if (!useRightStick && g_lookFinger == 0 && f.x > w * 0.28f && f.y > 46.0f * u) {
            g_lookFinger = f.id;
            g_lastLookPos = { f.x, f.y };
            lookStillDown = true;
        }
    }

    if (!leftStickStillDown) { g_leftStickFinger = 0; g_leftStickOrigin = stickBase; }
    if (!rightStickStillDown || !useRightStick) { g_rightStickFinger = 0; g_rightStickOrigin = rStickBase; }
    if (!lookStillDown) { g_lookFinger = 0; }
    if (!ltStillDown) { g_ltFinger = 0; g_ltSlid = false; }
    if (!rtStillDown) { g_rtFinger = 0; }

    if (optsDownNow && !g_optsWasDown) { ResetTouchState(); SettingsMenu::SetOpen(true); return; }
    g_optsWasDown = optsDownNow;
    if (modeDownNow && !g_modeToggleWasDown) { g_manualMode = (g_manualMode + 1) % 3; }
    g_modeToggleWasDown = modeDownNow;
    if (hideDownNow && !g_hideToggleWasDown) {
        g_hideMode = (g_hideMode + 1) % 3;
        if (g_hideMode == 2) {
            g_leftStickFinger = 0;
            g_rightStickFinger = 0;
            g_lookFinger = 0; g_ltFinger = 0; g_rtFinger = 0; g_ltSlid = false;
            buttons = 0; lt = 0; rt = 0; lx = 0.0f; ly = 0.0f; rx = 0.0f; ry = 0.0f;
        }
    }
    g_hideToggleWasDown = hideDownNow;
    if (pauseMenu || !Config::TouchAimToggle || g_hideMode == 2 || g_manualMode == 2 || (autoInVehicle && nowMs > lastOnFoot + 1500)) {
        g_aimLocked = false;
    } else if (aimBtnDownNow && !g_aimBtnWasDown && (nowMs - g_lastAimToggleMs >= 250)) {
        g_aimLocked = !g_aimLocked;
        g_lastAimToggleMs = nowMs;
    }
    g_aimBtnWasDown = aimBtnDownNow;
    if (g_aimLocked && !inVehicle && !pauseMenu) lt = 255;

    g_touchButtons.store(buttons, std::memory_order_relaxed);
    g_touchLX.store(FloatToThumb(lx), std::memory_order_relaxed);
    g_touchLY.store(FloatToThumb(ly), std::memory_order_relaxed);
    g_touchRX.store(FloatToThumb(rx), std::memory_order_relaxed);
    g_touchRY.store(FloatToThumb(ry), std::memory_order_relaxed);
    g_touchLT.store(lt, std::memory_order_relaxed);
    g_touchRT.store(rt, std::memory_order_relaxed);

    if (g_hideMode < 2) {
        const ImVec2 activeCenter = (g_leftStickFinger != 0) ? g_leftStickOrigin : stickBase;
        DrawLiquidGlassCircle(dl, activeCenter, stickOuterR, g_leftStickFinger != 0, kGlassIce, u);
        for (int i = 0; i < 4; ++i) {
            float ang = i * (kPi * 0.5f);
            dl->AddLine(
                ImVec2(activeCenter.x + std::cos(ang) * stickOuterR * 0.78f, activeCenter.y + std::sin(ang) * stickOuterR * 0.78f),
                ImVec2(activeCenter.x + std::cos(ang) * stickOuterR * 0.90f, activeCenter.y + std::sin(ang) * stickOuterR * 0.90f),
                ColA(255, 255, 255, 58), 1.1f * u);
        }
        if (g_leftStickFinger != 0 && std::hypot(lx, ly) > 0.15f) {
            float ang = std::atan2(-ly, lx);
            dl->PathClear();
            dl->PathArcTo(activeCenter, stickOuterR - 1.5f * u, ang - 0.45f, ang + 0.45f, 14);
            dl->PathStroke(ColA(255, 232, 165, 215), ImDrawFlags_None, 2.2f * u);
        }
        ImVec2 knobPos(activeCenter.x + lx * stickOuterR * 0.58f, activeCenter.y - ly * stickOuterR * 0.58f);
        DrawLiquidGlassCircle(dl, knobPos, stickInnerR, g_leftStickFinger != 0, kGlassAmber, u);
        if (useRightStick) {
            const ImVec2 rCenter = (g_rightStickFinger != 0) ? g_rightStickOrigin : rStickBase;
            DrawLiquidGlassCircle(dl, rCenter, rStickOuterR, g_rightStickFinger != 0, kGlassIce, u);
            ImVec2 rKnob(rCenter.x + rx * rStickOuterR * 0.58f, rCenter.y - ry * rStickOuterR * 0.58f);
            DrawLiquidGlassCircle(dl, rKnob, rStickInnerR, g_rightStickFinger != 0, kGlassBlue, u);
            DrawCenteredLabel(dl, font, 10.0f * u, rKnob, "R", ColA(255, 255, 255, 225));
        }

        const uint16_t dpadMask = XAMINPUT_GAMEPAD_DPAD_UP | XAMINPUT_GAMEPAD_DPAD_DOWN | XAMINPUT_GAMEPAD_DPAD_LEFT | XAMINPUT_GAMEPAD_DPAD_RIGHT;
        DrawLiquidGlassCircle(dl, dpadCenter, dpadOuterR, (buttons & dpadMask) != 0, kGlassIce, u);
        dl->AddCircleFilled(dpadCenter, 5.0f * u, ColA(255, 255, 255, 26), 16);
        const struct { ImVec2 pos; uint16_t mask; int dir; } dpadDirs[4] = {
            { { dpadCenter.x, dpadCenter.y - dpadArm }, XAMINPUT_GAMEPAD_DPAD_UP, 0 },
            { { dpadCenter.x, dpadCenter.y + dpadArm }, XAMINPUT_GAMEPAD_DPAD_DOWN, 1 },
            { { dpadCenter.x - dpadArm, dpadCenter.y }, XAMINPUT_GAMEPAD_DPAD_LEFT, 2 },
            { { dpadCenter.x + dpadArm, dpadCenter.y }, XAMINPUT_GAMEPAD_DPAD_RIGHT, 3 },
        };
        for (const auto& d : dpadDirs) {
            bool p = (buttons & d.mask) != 0;
            if (p) dl->AddCircleFilled(d.pos, 11.5f * u, ColA(250, 204, 82, 115), 20);
            DrawChevron(dl, d.pos, 5.8f * u, d.dir, p ? ColA(255, 255, 255, 255) : ColA(255, 255, 255, 205), (p ? 2.1f : 1.6f) * u);
        }

        for (const auto& b : layout) {
            bool pressed = (b.mask && (buttons & b.mask)) || (b.isLT && lt > 0) || (b.isRT && rt > 0);
            ImU32 txtCol = pressed ? ColA(255, 255, 255, 255) : ColA(246, 251, 255, 236);
            if (b.isPill) {
                DrawLiquidGlassPill(dl, b.pos, b.halfW, b.halfH, pressed, b.tint, u);
                uint8_t tv = b.isLT ? lt : (b.isRT ? rt : 0);
                if (tv > 0 && tv < 255) {
                    float bw = (b.halfW * 2.0f - 10.0f * u) * (tv / 255.0f);
                    float bx = b.pos.x - b.halfW + 5.0f * u, by = b.pos.y + b.halfH - 3.5f * u;
                    dl->AddRectFilled(ImVec2(bx, by - 2.0f * u), ImVec2(bx + bw, by), ColA(255, 255, 255, 225), 1.5f * u);
                }
                DrawDualLabel(dl, font, 11.5f * u, 8.8f * u, b.pos, b.label, b.sub, txtCol);
            } else {
                DrawLiquidGlassCircle(dl, b.pos, b.r, pressed, b.tint, u);
                DrawDualLabel(dl, font, 11.5f * u, 8.8f * u, b.pos, b.label, b.sub, txtCol);
            }
        }
    }

    if (g_hideMode == 0) {
        DrawLiquidGlassPill(dl, dockCenter, dockHalfW, dockHalfH, false, kGlassIce, u);
        const float dockStartX = dockCenter.x - (dockSlotW * dockCount) * 0.5f;
        for (int i = 0; i < dockCount; ++i) {
            const ImVec2 sc(dockStartX + (i + 0.5f) * dockSlotW, dockCenter.y);
            const bool p = (dockItems[i].special == 1) ? optsDownNow : (dockItems[i].special == 2) ? modeDownNow : ((buttons & dockItems[i].mask) != 0);
            if (p)
                dl->AddRectFilled(ImVec2(sc.x - dockSlotW * 0.45f, dockCenter.y - dockHalfH + 2.0f * u),
                    ImVec2(sc.x + dockSlotW * 0.45f, dockCenter.y + dockHalfH - 2.0f * u),
                    WithAlpha(dockItems[i].tint, 120), dockHalfH - 2.0f * u);
            if (i > 0) {
                float dx = dockStartX + i * dockSlotW;
                dl->AddLine(ImVec2(dx, dockCenter.y - dockHalfH * 0.52f), ImVec2(dx, dockCenter.y + dockHalfH * 0.52f),
                    ColA(255, 255, 255, 42), 0.85f * u);
            }
            ImU32 col = (dockItems[i].special == 1) ? ColA(255, 225, 130, 245)
                      : (dockItems[i].special == 2) ? ColA(150, 232, 255, 245)
                      : (p ? ColA(255, 255, 255, 255) : ColA(242, 248, 255, 225));
            DrawCenteredLabel(dl, font, 10.2f * u, sc, dockItems[i].label, col);
        }
    }

    const char* hideLabel = (g_hideMode == 0) ? "HIDE" : (g_hideMode == 1) ? "HIDE+" : "SHOW";
    if (g_hideMode < 2) {
        DrawLiquidGlassPill(dl, hideCenter, hideHalfW, hideHalfH, hideDownNow, g_hideMode == 1 ? kGlassAmber : kGlassIce, u);
        ImU32 hideTxt = (g_hideMode == 1) ? ColA(255, 225, 130, 245) : ColA(242, 248, 255, 225);
        DrawCenteredLabel(dl, font, 10.0f * u, hideCenter, hideLabel, hideTxt);
    } else {
        const float rounding = std::min(hideHalfH, 16.0f * u);
        ImVec2 p0(hideCenter.x - hideHalfW, hideCenter.y - hideHalfH);
        ImVec2 p1(hideCenter.x + hideHalfW, hideCenter.y + hideHalfH);
        dl->AddRectFilled(p0, p1, hideDownNow ? IM_COL32(20, 26, 38, 120) : IM_COL32(12, 16, 26, 34), rounding);
        dl->AddRect(p0, p1, hideDownNow ? IM_COL32(255, 255, 255, 190) : IM_COL32(255, 255, 255, 58), rounding, 0, 1.0f * u);
        DrawCenteredLabel(dl, font, 9.6f * u, hideCenter, hideLabel, hideDownNow ? IM_COL32(255, 255, 255, 220) : IM_COL32(235, 245, 255, 95));
    }
#endif
}
