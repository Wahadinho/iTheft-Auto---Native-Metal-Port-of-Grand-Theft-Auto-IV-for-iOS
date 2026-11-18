#pragma once

#include <Liberty.inl>
#include <hk330/hkpShape.h>

namespace hk330
{
    class hkpCdBody
    {
    public:
        xpointer<hkpShape> m_shape;
        be<uint32_t> m_shapeKey;
        xpointer<void> m_motion;
        xpointer<hk330::hkpCdBody> m_parent;
    };

    RELIBERTY_ASSERT_OFFSETOF(hkpCdBody, m_shape, 0x00);
    RELIBERTY_ASSERT_OFFSETOF(hkpCdBody, m_shapeKey, 0x04);
    RELIBERTY_ASSERT_OFFSETOF(hkpCdBody, m_motion, 0x08);
    RELIBERTY_ASSERT_OFFSETOF(hkpCdBody, m_parent, 0x0C);
}
