// Draw distance of procedural ground objects (issue #7).
//
// Litter, weeds and small plants scattered on pavements and waste ground are objects from
// procobj.ide with draw distances of 5-35 m (litter 5 m), so they appear at Niko's feet. The IDE
// loader (sub_825BF1C0, r3 = file path) parses each object line and stores its draw distance as
// a float at model info + 44, then calls sub_825B97D8 (r3 = model info) from each of the four
// section parsers. Overriding that call scales the distance right after it is stored.
//
// Experiment: RELIBERTY_DRAW_DIST_SCALE=<k> scales procobj.ide; `<k>,all` scales every IDE file.

#include <stdafx.h>
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <os/logger.h>

namespace
{
    struct Stats
    {
        uint32_t count = 0;
        float minBefore = 1e9f, maxBefore = 0.0f;
    };

    thread_local bool t_scaleFile = false;
    thread_local Stats t_stats;

    float Scale(bool& all)
    {
        static const char* s_value = Debug::Get("DRAW_DIST_SCALE");
        all = s_value != nullptr && strstr(s_value, ",all") != nullptr;
        const float scale = s_value != nullptr ? float(atof(s_value)) : 1.0f;
        return scale > 0.0f ? scale : 1.0f;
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
}

extern "C" PPC_FUNC(__imp__sub_825BF1C0);
PPC_FUNC(sub_825BF1C0)
{
    bool all = false;
    const float scale = Scale(all);
    const char* path = reinterpret_cast<const char*>(base + ctx.r3.u32);
    const std::string name(path);
    t_scaleFile = scale != 1.0f && (all || EndsWithNoCase(path, "procobj.ide"));
    t_stats = {};
    __imp__sub_825BF1C0(ctx, base);
    if (t_scaleFile && t_stats.count != 0)
        LOGF_IMPL(Utility, "DrawDistance", "{}: {} objects, {:g}-{:g} m scaled by {:g}", name, t_stats.count, t_stats.minBefore, t_stats.maxBefore, scale);
    t_scaleFile = false;
}

extern "C" PPC_FUNC(__imp__sub_825B97D8);
PPC_FUNC(sub_825B97D8)
{
    if (t_scaleFile)
    {
        bool all = false;
        const float scale = Scale(all);
        be<float>* distance = reinterpret_cast<be<float>*>(base + ctx.r3.u32 + 44);
        const float before = *distance;
        t_stats.count++;
        t_stats.minBefore = std::min(t_stats.minBefore, before);
        t_stats.maxBefore = std::max(t_stats.maxBefore, before);
        *distance = before * scale;
    }
    __imp__sub_825B97D8(ctx, base);
}
