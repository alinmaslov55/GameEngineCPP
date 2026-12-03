#include "Engine/Renderer/RHI/BufferLayout.h"

namespace Engine {

BufferLayout::BufferLayout(std::initializer_list<BufferElement> elements)
    : m_Elements(elements) {
    CalculateOffsetsAndStride();
}

uint32_t BufferLayout::GetStride() const noexcept {
    return m_Stride;
}

const std::vector<BufferElement>& BufferLayout::GetElements() const noexcept {
    return m_Elements;
}

std::vector<BufferElement>::iterator BufferLayout::begin() noexcept {
    return m_Elements.begin();
}

std::vector<BufferElement>::iterator BufferLayout::end() noexcept {
    return m_Elements.end();
}

std::vector<BufferElement>::const_iterator BufferLayout::begin() const noexcept {
    return m_Elements.begin();
}

std::vector<BufferElement>::const_iterator BufferLayout::end() const noexcept {
    return m_Elements.end();
}

void BufferLayout::CalculateOffsetsAndStride() {
    size_t offset = 0;
    m_Stride = 0;
    for (auto& element : m_Elements) {
        element.Offset = offset;
        offset += element.Size;
        m_Stride += element.Size;
    }
}

} // namespace Engine
