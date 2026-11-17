// GpuTimer.cpp
// P19: non-blocking timestamp-query ring.
#include "Engine/Render/GpuTimer.hpp"

#include "RenderCounters.hpp"

#include <glad/gl.h>

namespace Engine::Render {

GpuTimer::~GpuTimer() { Destroy(); }

bool GpuTimer::Create() {
    Destroy();
    for (Slot &slot : m_Slots) {
        GLuint ids[2] = {0, 0};
        glGenQueries(2, ids);
        if (ids[0] == 0 || ids[1] == 0) {
            glDeleteQueries(2, ids);
            Destroy();
            return false;
        }
        slot = Slot{ids[0], ids[1], false, 0};
        Detail::AddResource(Detail::ResourceKind::Query);
        Detail::AddResource(Detail::ResourceKind::Query);
    }
    m_Valid = true;
    return true;
}

void GpuTimer::Destroy() noexcept {
    for (Slot &slot : m_Slots) {
        if (slot.start != 0) {
            glDeleteQueries(1, &slot.start);
            Detail::RemoveResource(Detail::ResourceKind::Query);
        }
        if (slot.end != 0) {
            glDeleteQueries(1, &slot.end);
            Detail::RemoveResource(Detail::ResourceKind::Query);
        }
        slot = Slot{};
    }
    m_Valid = false;
    m_Open = false;
    m_HasResult = false;
    m_Frame = 0;
}

void GpuTimer::Collect() noexcept {
    for (Slot &slot : m_Slots) {
        if (!slot.pending) {
            continue;
        }
        GLint available = 0;
        glGetQueryObjectiv(slot.end, GL_QUERY_RESULT_AVAILABLE, &available);
        if (available == 0) {
            continue;
        }
        GLuint64 start = 0;
        GLuint64 end = 0;
        glGetQueryObjectui64v(slot.start, GL_QUERY_RESULT, &start);
        glGetQueryObjectui64v(slot.end, GL_QUERY_RESULT, &end);
        slot.pending = false;
        if (!m_HasResult || slot.frame >= m_ResultFrame) {
            m_Milliseconds = end >= start ? static_cast<double>(end - start) / 1.0e6 : 0.0;
            m_ResultFrame = slot.frame;
            m_HasResult = true;
        }
    }
}

void GpuTimer::Begin() noexcept {
    if (!m_Valid || m_Open) {
        return;
    }
    Collect();
    Slot &slot = m_Slots[static_cast<std::size_t>(m_Frame % kRing)];
    ++m_Frame;
    if (slot.pending) {
        return; // the GPU is more than kRing frames behind: skip this sample
    }
    glQueryCounter(slot.start, GL_TIMESTAMP);
    slot.frame = m_Frame;
    m_Open = true;
}

void GpuTimer::End() noexcept {
    if (!m_Valid || !m_Open) {
        return;
    }
    Slot &slot = m_Slots[static_cast<std::size_t>((m_Frame - 1) % kRing)];
    glQueryCounter(slot.end, GL_TIMESTAMP);
    slot.pending = true;
    m_Open = false;
}

} // namespace Engine::Render
