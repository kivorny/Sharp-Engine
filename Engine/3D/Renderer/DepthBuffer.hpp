#pragma once

#include <vector>
#include <cstdint>
#include <cstddef>

namespace Sharp::Renderer {

class DepthBuffer {
public:
    DepthBuffer() = default;
    DepthBuffer(int32_t width, int32_t height, float clearDepth = 1.0f);
    ~DepthBuffer() = default;

    void Resize(int32_t width, int32_t height, float clearDepth = 1.0f);
    void Clear(float depthValue = 1.0f);

    [[nodiscard]] int32_t GetWidth() const noexcept { return m_Width; }
    [[nodiscard]] int32_t GetHeight() const noexcept { return m_Height; }
    [[nodiscard]] size_t GetPixelCount() const noexcept { return static_cast<size_t>(m_Width * m_Height); }
    [[nodiscard]] bool IsValid() const noexcept { return m_Width > 0 && m_Height > 0 && !m_Buffer.empty(); }

    [[nodiscard]] float* GetData() noexcept { return m_Buffer.data(); }
    [[nodiscard]] const float* GetData() const noexcept { return m_Buffer.data(); }
    [[nodiscard]] const std::vector<float>& GetBuffer() const noexcept { return m_Buffer; }

    [[nodiscard]] bool InBounds(int32_t x, int32_t y) const noexcept {
        return x >= 0 && x < m_Width && y >= 0 && y < m_Height;
    }

    [[nodiscard]] float GetDepth(int32_t x, int32_t y) const noexcept;
    void SetDepth(int32_t x, int32_t y, float depth) noexcept;

    bool TestAndSet(int32_t x, int32_t y, float depth) noexcept;

private:
    int32_t m_Width = 0;
    int32_t m_Height = 0;
    std::vector<float> m_Buffer;
};

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::DepthBuffer;
}
