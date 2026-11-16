// RenderTypes.cpp
// P06: vertex-layout validation shared by all draw calls.
#include "Engine/Render/RenderTypes.hpp"

#include "Engine/Core/Log.hpp"

#include <array>

namespace Engine::Render {

VertexLayout::VertexLayout(std::initializer_list<VertexAttribute> attributes, std::uint32_t stride)
    : m_Attributes(attributes), m_Stride(stride) {
    std::array<bool, 16> locations{};
    m_Valid = stride > 0 && !m_Attributes.empty();
    for (const VertexAttribute &attribute : m_Attributes) {
        if (attribute.location >= locations.size() || locations[attribute.location] ||
            attribute.components == 0 || attribute.components > 4 ||
            attribute.offset % sizeof(float) != 0 ||
            attribute.offset + attribute.components * sizeof(float) > stride) {
            m_Valid = false;
            break;
        }
        locations[attribute.location] = true;
    }
    if (!m_Valid) {
        Log::Error("VertexLayout rejected: empty/invalid attributes or stride");
    }
}

} // namespace Engine::Render
