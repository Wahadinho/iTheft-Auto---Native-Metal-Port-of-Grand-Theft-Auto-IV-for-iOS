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
// Pause > Game > PC settings > "Draw distance (needs restart)" stores [Graphics] DrawDistance
// (1 or 2; default 1). It is applied at the next start to procobj.ide and to IDE files under
// /maps/props/. 4x and 8x are no longer offered: long 8x sessions ended in a fall pit and a
// loading-screen hang (issue #21); RELIBERTY_DRAW_DIST_SCALE still reaches them for tests.
// Buildings stay at their own distances: scaling those (8,all and 8,/maps/) makes Niko fall
// through the map.
// A placed prop that is the LOD child of a building keeps its authored distance: a scaled one hid
// the building's low-detail model early (issue #63, RestoreLodChild below).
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
#include <array>
#include <atomic>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace
{
    struct Model
    {
        uint32_t address;  // guest model info
        float distance;    // as loaded from the IDE
        bool procedural;   // from procobj.ide
        uint16_t file;     // index into g_files
        uint16_t ordinal;  // position in that file
        bool perEntity;    // a scaled prop: its placed LOD children get the authored distance back
    };

    std::mutex g_mutex;
    std::vector<Model> g_models;
    std::vector<std::string> g_files; // IDE paths, in load order
    std::unordered_map<uint32_t, size_t> g_modelIndex; // model info -> g_models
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

    uint16_t GuestU16(uint32_t address)
    {
        return ByteSwap(*reinterpret_cast<const uint16_t*>(g_memory.base + address));
    }

    uint32_t GuestU32(uint32_t address)
    {
        return ByteSwap(*reinterpret_cast<const uint32_t*>(g_memory.base + address));
    }

    bool GuestReadable(uint32_t address, uint32_t size)
    {
        return address >= 0x10000 && uint64_t(address) + size <= 0x100000000ull;
    }

    // Issue #21: a removed building (model -1) is skipped in the game lists but the main
    // walker's skip path does not unlink it, so the same entries are paid every walk. Track
    // them by address so a long run can show whether the dirty set grows or is re-skipped.
    std::mutex g_removedMutex;
    std::unordered_map<uint32_t, uint32_t> g_removedSkips;
    std::atomic<uint32_t> g_removedTotal{ 0 };
    std::atomic<uint32_t> g_removedUnlinked{ 0 };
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
    size_t first = 0;
    {
        std::lock_guard lock(g_mutex);
        first = g_models.size();
        g_files.push_back(path);
    }
    __imp__sub_825BF1C0(ctx, base);
    t_inLoader = false;
    // RELIBERTY_STREAM_TRACE: the distances this file gave its models, as the game parsed them
    // (before any scaling), to compare with the text of the IDE files (issue #34).
    static const bool s_trace = Debug::Get("STREAM_TRACE") != nullptr;
    if (s_trace)
    {
        std::vector<float> distances;
        {
            std::lock_guard lock(g_mutex);
            for (size_t i = first; i < g_models.size(); i++)
                distances.push_back(g_models[i].distance);
        }
        if (!distances.empty())
        {
            std::string head;
            for (size_t i = 0; i < distances.size() && i < 6; i++)
                head += fmt::format(" {:g}", distances[i]);
            std::sort(distances.begin(), distances.end());
            LOGF_IMPL(Utility, "DrawDistance", "{}: {} models, distance min {:g} p50 {:g} p90 {:g} max {:g}; first{}", path, distances.size(),
                distances.front(), distances[distances.size() / 2], distances[distances.size() * 9 / 10], distances.back(), head);
        }
    }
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
        const uint16_t file = uint16_t(g_files.size() - 1);
        uint16_t ordinal = 0;
        if (!g_models.empty() && g_models.back().file == file)
            ordinal = g_models.back().ordinal + 1;
        static const bool s_keepChildren = Debug::Get("DRAWDIST_SCALE_LOD_CHILDREN") == nullptr;
        const bool scaled = g_scale != 1.0f && (t_procedural || t_filtered || g_all);
        const bool perEntity = scaled && !t_procedural && s_keepChildren;
        const Model model{ ctx.r3.u32, float(*distance), t_procedural, file, ordinal, perEntity };
        g_modelIndex[model.address] = g_models.size();
        g_models.push_back(model);
        if (scaled)
            *distance = model.distance * g_scale;
    }
    __imp__sub_825B97D8(ctx, base);
}

std::string DrawDistance::ModelSource(uint32_t modelInfo)
{
    std::lock_guard lock(g_mutex);
    const auto it = g_modelIndex.find(modelInfo);
    if (it == g_modelIndex.end())
        return "?";
    const Model& model = g_models[it->second];
    std::string file = g_files[model.file];
    if (const size_t slash = file.rfind('/'); slash != std::string::npos)
        file = file.substr(slash + 1);
    return fmt::format("{}#{} (IDE {:g})", file, model.ordinal, model.distance);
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
    const uint32_t entity = r31.u32;
    const int16_t model = int16_t(ByteSwap(*reinterpret_cast<const uint16_t*>(g_memory.base + entity + 46)));
    if (model != -1)
        return false;
    const uint32_t total = ++g_removedTotal;
    uint32_t count = 0;
    size_t unique = 0;
    {
        std::lock_guard lock(g_removedMutex);
        count = ++g_removedSkips[entity];
        unique = g_removedSkips.size();
    }
    if ((total & (total - 1)) == 0) // 1, 2, 4, 8, ...
        LOGF_IMPL(Utility, "DrawDistance", "skipped a removed building in a game list (entity 0x{:08X}, {} so far)", entity, total);
    if ((total % 4096) == 0)
        LOGF_IMPL(Utility, "DrawDistance", "removed skips {} ({} unique entities), last 0x{:08X} skipped {} times", total, unique, entity, count);
    if (count >= 16 && (count & (count - 1)) == 0)
        LOGF_IMPL(Utility, "DrawDistance", "removed entity 0x{:08X} is still in a game list (skipped {} times)", entity, count);
    return true;
}

// LOD children keep their authored distance (issue #63). GTA IV groups a building and the props
// around it under one low-detail model, the LOD parent (entity +76); that model is hidden as soon
// as one of its children is within the child's own distance. A skip doubled to 200 m in the group
// of a 100 m building hid the building's LOD model 100 m before the building was drawn: for those
// 100 m nothing stood there. Scaled props are still scaled in their model infos at load, which is
// what places them in the world for the longer distance; a placed prop with a LOD parent gets
// entity +80 (its distance, copied from the model info when it is placed) set back to the
// authored one: in the walk below, which reaches the entities the game requests models for, and in
// the visibility worker's candidates (DrawDistance::RestoreLodChildren), which is where the LOD
// model is hidden; an entity whose model is loaded is not always in the walk.
// RELIBERTY_DRAWDIST_SCALE_LOD_CHILDREN scales them too, as before (A/B).
namespace
{
    // Per model index: the authored distance of a scaled prop, else 0.
    std::vector<float> g_childDistance;
    size_t g_childDistanceModels = 0;
    std::atomic<uint32_t> g_childrenRestored{ 0 };

    bool PrepareLodChildren()
    {
        std::lock_guard lock(g_mutex);
        if (g_childDistanceModels == g_models.size())
            return !g_childDistance.empty();
        g_childDistanceModels = g_models.size();
        g_childDistance.clear();
        bool any = false;
        for (const Model& model : g_models)
            any |= model.perEntity;
        if (!any)
            return false;
        constexpr uint32_t kModelTable = 0x82AAD8D0, kMaxModels = 32768;
        g_childDistance.assign(kMaxModels, 0.0f);
        for (uint32_t index = 0; index < kMaxModels; index++)
        {
            const uint32_t info = GuestU32(kModelTable + index * 4);
            if (info < 0x10000)
                continue;
            if (const auto it = g_modelIndex.find(info); it != g_modelIndex.end() && g_models[it->second].perEntity)
                g_childDistance[index] = g_models[it->second].distance;
        }
        return true;
    }

    void RestoreLodChild(uint32_t entity)
    {
        const int16_t model = int16_t(GuestU16(entity + 46));
        if (model < 0 || size_t(model) >= g_childDistance.size())
            return;
        const float authored = g_childDistance[size_t(model)];
        if (authored == 0.0f || GuestU32(entity + 76) == 0)
            return;
        be<float>* distance = reinterpret_cast<be<float>*>(g_memory.base + entity + 80);
        if (float(*distance) != authored * g_scale)
            return;
        *distance = authored;
        const uint32_t restored = ++g_childrenRestored;
        if ((restored & (restored - 1)) == 0)
            LOGF_IMPL(Utility, "DrawDistance", "LOD child 0x{:08X} keeps its own {:g} m ({} so far)", entity, authored, restored);
    }
}

void DrawDistance::RestoreLodChildren(uint32_t first, uint32_t last)
{
    if (!PrepareLodChildren() || first >= last || !GuestReadable(first, last - first))
        return;
    for (uint32_t entry = first; entry < last; entry += 8)
    {
        const uint32_t entity = GuestU32(entry);
        if (GuestReadable(entity, 84))
            RestoreLodChild(entity);
    }
}

// sub_824E1F48 walks a singly linked list { entity, next } whose head is at *(r4). Its midasm
// skip path (GTA4_SkipRemovedEntity) leaves the removed node in the list; unlink it here so a
// long raised-distance session does not keep paying for (and growing) the stale entries.
void StreamTraceRangeTest(uint32_t focus, uint32_t head); // gta4_streaming_trace.cpp

extern "C" PPC_FUNC(__imp__sub_824E1F48);
PPC_FUNC(sub_824E1F48)
{
    StreamTraceRangeTest(ctx.r3.u32, ctx.r4.u32);
    static const bool s_unlink = Debug::Get("DRAWDIST_NO_UNLINK") == nullptr;
    const bool lodChildren = PrepareLodChildren();
    if (s_unlink || lodChildren)
    {
        const uint32_t head = ctx.r4.u32;
        if (GuestReadable(head, 4))
        {
            uint32_t location = head;
            uint32_t node = GuestU32(location);
            uint32_t visited = 0, unlinked = 0;
            bool truncated = false;
            while (node != 0)
            {
                if (!GuestReadable(node, 8) || ++visited > 65536)
                {
                    truncated = true;
                    break;
                }
                const uint32_t entity = GuestU32(node);
                const uint32_t next = GuestU32(node + 4);
                if (s_unlink && GuestReadable(entity, 48) && int16_t(GuestU16(entity + 46)) == -1)
                {
                    *reinterpret_cast<be<uint32_t>*>(g_memory.base + location) = next;
                    ++unlinked;
                    node = next;
                    continue;
                }
                if (lodChildren && GuestReadable(entity, 84))
                    RestoreLodChild(entity);
                location = node + 4;
                node = next;
            }
            if (unlinked != 0)
            {
                const uint32_t total = g_removedUnlinked.fetch_add(unlinked) + unlinked;
                if ((total & (total - 1)) == 0)
                    LOGF_IMPL(Utility, "DrawDistance", "unlinked {} removed entities from the main list ({} total)", unlinked, total);
            }
            if (truncated)
            {
                static std::atomic<int> s_warn{ 0 };
                if (s_warn.fetch_add(1) < 5)
                    LOGF_IMPL(Utility, "DrawDistance", "main list walk stopped after {} nodes (unlinked {}, head 0x{:08X})", visited, unlinked, head);
            }
        }
    }
    __imp__sub_824E1F48(ctx, base);
}

// sub_828DC5A0 follows the 16-bit index chain of one LOD entry (array +112, head at entry +26).
// A repeated index makes it spin; the 2026-11-24 loading-screen hang was here (0x828DC5F4).
// Stop on a repeat or an unreadable node, log the chain and return a safe distance.
extern "C" PPC_FUNC(__imp__sub_828DC5A0);
PPC_FUNC(sub_828DC5A0)
{
    static const bool s_guard = Debug::Get("DRAWDIST_NO_CHAIN_GUARD") == nullptr;
    if (s_guard)
    {
        const uint32_t object = ctx.r3.u32;
        const uint32_t entryIndex = ctx.r4.u32;
        if (GuestReadable(object, 136))
        {
            const uint32_t entries = GuestU32(object + 132);
            const uint64_t entry64 = uint64_t(entries) + uint64_t(entryIndex) * 64;
            const uint32_t array = GuestU32(object + 112);
            if (entry64 <= 0xFFFFFFFFull && GuestReadable(uint32_t(entry64), 28))
            {
                const uint32_t entry = uint32_t(entry64);
                const uint32_t head = GuestU16(entry + 26);
                uint32_t index = head;
                thread_local std::array<uint32_t, 65536> seen{};
                thread_local uint32_t generation = 0;
                if (++generation == 0)
                {
                    seen.fill(0);
                    generation = 1;
                }
                uint32_t length = 0, repeated = 0;
                bool corrupt = false, unreadable = false;
                while (index != 0xFFFF)
                {
                    if (seen[index] == generation)
                    {
                        repeated = index;
                        corrupt = true;
                        break;
                    }
                    seen[index] = generation;
                    if (++length >= 65536)
                    {
                        corrupt = true;
                        break;
                    }
                    const uint64_t node64 = uint64_t(array) + uint64_t(index) * 8;
                    if (node64 > 0xFFFFFFFFull || !GuestReadable(uint32_t(node64), 8))
                    {
                        unreadable = true;
                        corrupt = true;
                        break;
                    }
                    index = GuestU16(uint32_t(node64));
                }
                if (corrupt)
                {
                    static std::atomic<int> s_logs{ 0 };
                    if (s_logs.fetch_add(1) < 5)
                        LOGF_IMPL(Utility, "DrawDistance", "chain stop obj=0x{:08X} entry={} head=0x{:X} length={} repeat=0x{:X} array=0x{:08X} unreadable={}",
                            object, entryIndex, head, length, repeated, array, unreadable);
                    ctx.f1.f64 = 0.0;
                    return;
                }
                if (length >= 4096)
                {
                    static std::atomic<int> s_long{ 0 };
                    if (s_long.fetch_add(1) < 5)
                        LOGF_IMPL(Utility, "DrawDistance", "long chain obj=0x{:08X} entry={} length={} head=0x{:X}", object, entryIndex, length, head);
                }
            }
        }
    }
    __imp__sub_828DC5A0(ctx, base);
}
