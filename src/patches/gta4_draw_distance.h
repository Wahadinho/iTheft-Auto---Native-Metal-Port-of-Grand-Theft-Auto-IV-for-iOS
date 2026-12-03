#pragma once

#include <cstdint>
#include <string>

namespace DrawDistance
{
    // "<IDE file>#<position in it> (IDE <distance as parsed>)" of a model info, "?" if it was not
    // recorded (IDE files are recorded with RELIBERTY_STREAM_TRACE; traces only).
    std::string ModelSource(uint32_t modelInfo);
}
