#pragma once

namespace DrawDistance
{
    // Command processor thread, once per frame: applies the live file `draw_dist_scale` (dev builds).
    void PollLive();
}
