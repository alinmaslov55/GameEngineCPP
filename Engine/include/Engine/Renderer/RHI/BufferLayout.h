#ifndef RENDERER_BUFFERLAYOUT_H
#define RENDERER_BUFFERLAYOUT_H

#include "Engine/Renderer/RHI/BufferElement.h"

#include <cstdint>
#include <initializer_list>
#include <vector>

namespace Engine {

class BufferLayout {
public:
    BufferLayout() = default;
    BufferLayout(std::initializer_list<BufferElement> elements);

    [[nodiscard]] uint32_t GetStride() const noexcept;
    [[nodiscard]] const std::vector<BufferElement>& GetElements() const noexcept;

    [[nodiscard]] std::vector<BufferElement>::iterator begin() noexcept;
    [[nodiscard]] std::vector<BufferElement>::iterator end() noexcept;
    [[nodiscard]] std::vector<BufferElement>::const_iterator begin() const noexcept;
    [[nodiscard]] std::vector<BufferElement>::const_iterator end() const noexcept;

private:
    void CalculateOffsetsAndStride();

private:
    std::vector<BufferElement> m_Elements;
    uint32_t m_Stride = 0;
};

} // namespace Engine

#endif // RENDERER_BUFFERLAYOUT_H
