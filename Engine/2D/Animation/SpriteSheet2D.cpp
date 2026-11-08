#include "Engine/2D/Animation/SpriteSheet2D.hpp"
#include <algorithm>

namespace Sharp::Animation {

SpriteSheet2D::SpriteSheet2D(std::shared_ptr<Renderer::Texture2D> texture, int32_t frameWidth, int32_t frameHeight)
    : m_Texture(std::move(texture)), m_FrameWidth(frameWidth), m_FrameHeight(frameHeight) {
    if (m_Texture && m_FrameWidth > 0 && m_FrameHeight > 0) {
        m_Columns = m_Texture->GetWidth() / m_FrameWidth;
        m_Rows = m_Texture->GetHeight() / m_FrameHeight;
        m_TotalFrames = m_Columns * m_Rows;
    }
}

SpriteSheet2D::SpriteSheet2D(std::shared_ptr<Renderer::Texture2D> texture, int32_t columns, int32_t rows, bool /*byGridDimensions*/)
    : m_Texture(std::move(texture)), m_Columns(columns), m_Rows(rows) {
    if (m_Texture && m_Columns > 0 && m_Rows > 0) {
        m_FrameWidth = m_Texture->GetWidth() / m_Columns;
        m_FrameHeight = m_Texture->GetHeight() / m_Rows;
        m_TotalFrames = m_Columns * m_Rows;
    }
}

std::shared_ptr<SpriteSheet2D> SpriteSheet2D::CreateFromFrameSize(
    std::shared_ptr<Renderer::Texture2D> texture, int32_t frameWidth, int32_t frameHeight
) {
    return std::make_shared<SpriteSheet2D>(std::move(texture), frameWidth, frameHeight);
}

std::shared_ptr<SpriteSheet2D> SpriteSheet2D::CreateFromGrid(
    std::shared_ptr<Renderer::Texture2D> texture, int32_t columns, int32_t rows
) {
    return std::make_shared<SpriteSheet2D>(std::move(texture), columns, rows, true);
}

bool SpriteSheet2D::GetFrameUV(int32_t frameIndex, float& u0, float& v0, float& u1, float& v1) const {
    if (!m_Texture || m_TotalFrames <= 0 || frameIndex < 0 || frameIndex >= m_TotalFrames || m_Columns <= 0 || m_Rows <= 0) {
        u0 = 0.0f; v0 = 0.0f;
        u1 = 1.0f; v1 = 1.0f;
        return false;
    }

    int32_t col = frameIndex % m_Columns;
    int32_t row = frameIndex / m_Columns;

    float texWidth = static_cast<float>(m_Texture->GetWidth());
    float texHeight = static_cast<float>(m_Texture->GetHeight());

    if (texWidth <= 0.0f || texHeight <= 0.0f) {
        u0 = 0.0f; v0 = 0.0f;
        u1 = 1.0f; v1 = 1.0f;
        return false;
    }

    float pixelX0 = static_cast<float>(col * m_FrameWidth);
    float pixelY0 = static_cast<float>(row * m_FrameHeight);
    float pixelX1 = pixelX0 + static_cast<float>(m_FrameWidth);
    float pixelY1 = pixelY0 + static_cast<float>(m_FrameHeight);

    u0 = pixelX0 / texWidth;
    v0 = pixelY0 / texHeight;
    u1 = pixelX1 / texWidth;
    v1 = pixelY1 / texHeight;

    return true;
}

} // namespace Sharp::Animation
