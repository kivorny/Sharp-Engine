#pragma once

#include "Engine/2D/Renderer/Texture2D.hpp"
#include <memory>
#include <cstdint>

namespace Sharp::Animation {

class SpriteSheet2D {
public:
    SpriteSheet2D() = default;

    // Construct sprite sheet by frame dimensions (frameWidth, frameHeight in pixels)
    SpriteSheet2D(std::shared_ptr<Renderer::Texture2D> texture, int32_t frameWidth, int32_t frameHeight);

    // Construct sprite sheet by grid columns and rows
    SpriteSheet2D(std::shared_ptr<Renderer::Texture2D> texture, int32_t columns, int32_t rows, bool byGridDimensions);

    static std::shared_ptr<SpriteSheet2D> CreateFromFrameSize(
        std::shared_ptr<Renderer::Texture2D> texture, int32_t frameWidth, int32_t frameHeight
    );

    static std::shared_ptr<SpriteSheet2D> CreateFromGrid(
        std::shared_ptr<Renderer::Texture2D> texture, int32_t columns, int32_t rows
    );

    // Calculate normalized UV coordinates for frameIndex (row-major order)
    bool GetFrameUV(int32_t frameIndex, float& u0, float& v0, float& u1, float& v1) const;

    [[nodiscard]] std::shared_ptr<Renderer::Texture2D> GetTexture() const noexcept { return m_Texture; }
    [[nodiscard]] int32_t GetColumns() const noexcept { return m_Columns; }
    [[nodiscard]] int32_t GetRows() const noexcept { return m_Rows; }
    [[nodiscard]] int32_t GetTotalFrames() const noexcept { return m_TotalFrames; }
    [[nodiscard]] int32_t GetFrameWidth() const noexcept { return m_FrameWidth; }
    [[nodiscard]] int32_t GetFrameHeight() const noexcept { return m_FrameHeight; }

private:
    std::shared_ptr<Renderer::Texture2D> m_Texture = nullptr;
    int32_t m_FrameWidth = 0;
    int32_t m_FrameHeight = 0;
    int32_t m_Columns = 0;
    int32_t m_Rows = 0;
    int32_t m_TotalFrames = 0;
};

} // namespace Sharp::Animation

namespace Sharp {
    using SpriteSheet2D = Animation::SpriteSheet2D;
}
