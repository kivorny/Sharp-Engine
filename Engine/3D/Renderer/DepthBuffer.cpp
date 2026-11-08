#include "Engine/3D/Renderer/DepthBuffer.hpp"
#include <algorithm>

namespace Sharp::Renderer {

DepthBuffer::DepthBuffer(int32_t width, int32_t height, float clearDepth) {
    Resize(width, height, clearDepth);
}

void DepthBuffer::Resize(int32_t width, int32_t height, float clearDepth) {
    m_Width = std::max(0, width);
    m_Height = std::max(0, height);
    m_Buffer.assign(static_cast<size_t>(m_Width * m_Height), clearDepth);
}

void DepthBuffer::Clear(float depthValue) {
    std::fill(m_Buffer.begin(), m_Buffer.end(), depthValue);
}

float DepthBuffer::GetDepth(int32_t x, int32_t y) const noexcept {
    if (!InBounds(x, y)) {
        return 1.0f;
    }
    return m_Buffer[static_cast<size_t>(y * m_Width + x)];
}

void DepthBuffer::SetDepth(int32_t x, int32_t y, float depth) noexcept {
    if (InBounds(x, y)) {
        m_Buffer[static_cast<size_t>(y * m_Width + x)] = depth;
    }
}

bool DepthBuffer::TestAndSet(int32_t x, int32_t y, float depth) noexcept {
    if (!InBounds(x, y)) {
        return false;
    }
    if (depth < 0.0f || depth > 1.0f) {
        return false;
    }
    size_t index = static_cast<size_t>(y * m_Width + x);
    if (depth < m_Buffer[index]) {
        m_Buffer[index] = depth;
        return true;
    }
    return false;
}

} // namespace Sharp::Renderer
