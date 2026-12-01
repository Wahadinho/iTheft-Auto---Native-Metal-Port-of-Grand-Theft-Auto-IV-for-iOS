#include <cstdint>
#include <cstring>

#ifdef _WIN32
#pragma comment(linker, "/include:__truncsfhf2")
#endif

// compiler-rt's __truncsfhf2. The recompiled game converts float to fp16, and the
// Windows cross link does not pull in Clang's builtins library.
extern "C" __attribute__((used)) uint16_t __truncsfhf2(float value)
{
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const int32_t exponent = int32_t((bits >> 23) & 0xFFu) - 127 + 15;
    uint32_t mantissa = bits & 0x7FFFFFu;

    if ((bits & 0x7FFFFFFFu) == 0)
        return uint16_t(sign);
    if (((bits >> 23) & 0xFFu) == 0xFFu)
        return uint16_t(sign | (mantissa == 0 ? 0x7C00u : 0x7E00u));
    if (exponent <= 0)
    {
        if (exponent < -10)
            return uint16_t(sign);
        mantissa |= 0x800000u;
        const uint32_t shift = uint32_t(14 - exponent);
        uint32_t half = mantissa >> shift;
        const uint32_t rest = mantissa & ((1u << shift) - 1u);
        if (rest > (1u << (shift - 1)) || (rest == (1u << (shift - 1)) && (half & 1u)))
            half++;
        return uint16_t(sign | half);
    }
    if (exponent >= 31)
        return uint16_t(sign | 0x7C00u);

    uint32_t half = (uint32_t(exponent) << 10) | (mantissa >> 13);
    const uint32_t rest = mantissa & 0x1FFFu;
    if (rest > 0x1000u || (rest == 0x1000u && (half & 1u)))
        half++;
    return uint16_t(sign | half);
}
