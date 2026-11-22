// Draw distances of map objects (issue #7).
//
// Litter, weeds and small plants scattered on pavements and waste ground are objects from
// procobj.ide with draw distances of 5-60 m (litter 5 m), so they appear at Niko's feet. The IDE
// loader (sub_825BF1C0, r3 = file path) parses each object line and stores its draw distance as
// a float at model info + 44, then calls sub_825B97D8 (r3 = model info) from each of the four
// section parsers. Overriding that call records every model info with its original distance, so
// the distances can be scaled at load. The game copies the distance during sub_825B97D8, so
// rewriting model info + 44 later (the live file) does not change what is on screen.
//
// Pause > Game > Graphics > "Draw distance (needs restart)" stores [Graphics] DrawDistance
// (1, 2, 4 or 8; default 1). It is applied at the next start to procobj.ide and to IDE files
// under /maps/props/. Buildings stay at their own distances: scaling those (8,all and 8,/maps/)
// makes Niko fall through the map.
//
// Experiments (dev builds), overriding the menu:
//   RELIBERTY_DRAW_DIST_SCALE=<k>[,all|,<text>]   scale at load: procobj.ide, every IDE file
//     (`all`), or the IDE files whose path contains <text> (case-insensitive, e.g. `,/maps/`)
//   live file draw_dist_scale: "<k>" or "<k> all"   rewrite model info + 44 of the running game
//     (checked every 30 frames; "1" restores the originals). No visible effect.

#include <stdafx.h>
#include "gta4_draw_distance.h"
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include <user/config.h>
#include <fstream>
#include <mutex>

namespace
{
    struct Model
    {
        uint32_t address;  // guest model info
        float distance;    // as loaded from the IDE
        bool procedural;   // from procobj.ide
    };

    std::mutex g_mutex;
    std::vector<Model> g_models;
    float g_scale = 1.0f;
    bool g_all = false;
    std::string g_filter; // load time: IDE paths containing this (lower case) are scaled

    thread_local bool t_procedural = false;
    thread_local bool t_inLoader = false;
    thread_local bool t_filtered = false;

    void ParseScale(const char* text, float& scale, bool& all)
    {
        scale = text != nullptr ? float(atof(text)) : 1.0f;
        if (!(scale > 0.0f && scale <= 100.0f))
            scale = 1.0f;
        all = text != nullptr && strstr(text, "all") != nullptr;
    }

    bool EndsWithNoCase(const char* text, const char* suffix)
    {
        const size_t length = strlen(text), suffixLength = strlen(suffix);
        if (length < suffixLength)
            return false;
        for (size_t i = 0; i < suffixLength; i++)
        {
            if (tolower(static_cast<unsigned char>(text[length - suffixLength + i])) != suffix[i])
                return false;
        }
        return true;
    }

    float ScaleFor(const Model& model)
    {
        return (model.procedural || g_all) ? g_scale : 1.0f;
    }

    be<float>* DistanceOf(uint32_t address)
    {
        return reinterpret_cast<be<float>*>(g_memory.base + address + 44);
    }
}

extern "C" PPC_FUNC(__imp__sub_825BF1C0);
PPC_FUNC(sub_825BF1C0)
{
    static const bool s_init = []
    {
        const char* value = Debug::Get("DRAW_DIST_SCALE");
        if (value != nullptr)
        {
            ParseScale(value, g_scale, g_all);
            if (const char* comma = strchr(value, ','); comma != nullptr && !g_all)
            {
                g_filter = comma + 1;
                for (auto& c : g_filter)
                    c = char(tolower(static_cast<unsigned char>(c)));
            }
            LOGF_IMPL(Utility, "DrawDistance", "debug switch {:g} ({}); overrides the graphics menu",
                g_scale, g_all ? "all objects" : (g_filter.empty() ? "procedural objects" : g_filter.c_str()));
            return true;
        }
        switch (int32_t(Config::DrawDistance))
        {
        case 2: g_scale = 2.0f; break;
        case 4: g_scale = 4.0f; break;
        case 8: g_scale = 8.0f; break;
        default: g_scale = 1.0f; break;
        }
        if (g_scale != 1.0f)
            g_filter = "/maps/props/";
        LOGF_IMPL(Utility, "DrawDistance", "menu x{:g}, ground clutter and street props. A change takes effect on the next start", g_scale);
        return true;
    }();
    (void)s_init;

    const std::string path(reinterpret_cast<const char*>(base + ctx.r3.u32));
    std::string lower(path);
    for (auto& c : lower)
        c = char(tolower(static_cast<unsigned char>(c)));
    t_procedural = EndsWithNoCase(path.c_str(), "procobj.ide");
    t_filtered = !g_filter.empty() && lower.find(g_filter) != std::string::npos;
    t_inLoader = true;
    __imp__sub_825BF1C0(ctx, base);
    t_inLoader = false;
    if (g_scale != 1.0f && (t_procedural || t_filtered || g_all))
        LOGF_IMPL(Utility, "DrawDistance", "{}: scaled by {:g}", path, g_scale);
}

extern "C" PPC_FUNC(__imp__sub_825B97D8);
PPC_FUNC(sub_825B97D8)
{
    if (t_inLoader)
    {
        std::lock_guard lock(g_mutex);
        be<float>* distance = DistanceOf(ctx.r3.u32);
        const Model model{ ctx.r3.u32, float(*distance), t_procedural };
        g_models.push_back(model);
        *distance = model.distance * (t_filtered ? g_scale : ScaleFor(model));
    }
    __imp__sub_825B97D8(ctx, base);
}

void DrawDistance::PollLive()
{
    if (!Debug::kEnabled)
        return;
    static uint32_t s_frame = 0;
    if ((++s_frame % 30) != 0)
        return;

    std::error_code ec;
    const auto path = Debug::Live("draw_dist_scale");
    if (!std::filesystem::exists(path, ec))
        return;
    std::string text;
    std::getline(std::ifstream(path), text);
    std::filesystem::remove(path, ec);

    std::lock_guard lock(g_mutex);
    ParseScale(text.c_str(), g_scale, g_all);
    uint32_t changed = 0, procedural = 0;
    for (const Model& model : g_models)
    {
        *DistanceOf(model.address) = model.distance * ScaleFor(model);
        changed += ScaleFor(model) != 1.0f;
        procedural += model.procedural;
    }
    LOGF_IMPL(Utility, "DrawDistance", "live: scale {:g} ({}): {} of {} models scaled ({} procedural)",
        g_scale, g_all ? "all objects" : "procedural objects", changed, g_models.size(), procedural);
}

// Removed buildings in the game's lists (issue #7). With raised prop distances far more map
// objects are created and deleted while driving, and the game crashes within minutes: a
// building it already deleted (CBuilding, model index -1) is still in a list that the main
// thread (sub_824E1F48) or a worker task (sub_82221530) walks. Both look up the model info with
// index -1, read the word in front of the model table (13) and call through it. At 1x the race
// was never seen. The loops already have a "skip this entity" path; these mid-function hooks
// (recomp/config/gta4.toml) take it for removed entities. sub_82221530's path also clears the
// stale list entry.
bool GTA4_SkipRemovedEntity(PPCRegister& r31)
{
    const int16_t model = int16_t(ByteSwap(*reinterpret_cast<const uint16_t*>(g_memory.base + r31.u32 + 46)));
    if (model != -1)
        return false;
    static std::atomic<uint32_t> s_skipped{ 0 };
    const uint32_t skipped = ++s_skipped;
    if ((skipped & (skipped - 1)) == 0) // 1, 2, 4, 8, ...
        LOGF_IMPL(Utility, "DrawDistance", "skipped a removed building in a game list (entity 0x{:08X}, {} so far)", r31.u32, skipped);
    return true;
}
