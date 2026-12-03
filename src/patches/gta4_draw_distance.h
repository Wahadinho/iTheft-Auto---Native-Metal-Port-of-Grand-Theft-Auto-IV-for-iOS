#pragma once

#include <cstdint>
#include <string>

namespace DrawDistance
{
    // Command processor thread, once per frame: applies the live file `draw_dist_scale` (dev builds).
    void PollLive();

    // "<IDE file>#<position in it> (IDE <distance as parsed>)" of a model info, "?" if not loaded
    // through an IDE file (traces).
    std::string ModelSource(uint32_t modelInfo);

    // The visibility worker sub_82221530's candidates [first, last) ({ entity, distance } pairs):
    // LOD children of scaled props get their authored distance back (issue #63).
    void RestoreLodChildren(uint32_t first, uint32_t last);
}
