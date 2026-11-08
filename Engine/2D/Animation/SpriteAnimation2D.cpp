#include "Engine/2D/Animation/SpriteAnimation2D.hpp"
#include <utility>

namespace Sharp::Animation {

SpriteAnimation2D::SpriteAnimation2D(
    std::shared_ptr<SpriteSheet2D> spriteSheet,
    std::vector<int32_t> frameIndices,
    float framesPerSecond,
    AnimationPlayMode mode
)
    : m_SpriteSheet(std::move(spriteSheet)),
      m_Frames(std::move(frameIndices)),
      m_FramesPerSecond(framesPerSecond > 0.0f ? framesPerSecond : 1.0f),
      m_PlayMode(mode) {
}

void SpriteAnimation2D::Play() {
    m_IsPlaying = true;
    m_IsPaused = false;
    if (m_IsFinished) {
        Restart();
    }
}

void SpriteAnimation2D::Pause() {
    m_IsPaused = true;
}

void SpriteAnimation2D::Stop() {
    m_IsPlaying = false;
    m_IsPaused = false;
    m_CurrentFrameIdx = 0;
    m_Timer = 0.0f;
    m_PingPongDirection = 1;
    m_IsFinished = false;
}

void SpriteAnimation2D::Restart() {
    m_CurrentFrameIdx = 0;
    m_Timer = 0.0f;
    m_PingPongDirection = 1;
    m_IsFinished = false;
    m_IsPlaying = true;
    m_IsPaused = false;
}

void SpriteAnimation2D::SetFrames(std::vector<int32_t> frames) {
    m_Frames = std::move(frames);
    if (m_CurrentFrameIdx >= m_Frames.size()) {
        m_CurrentFrameIdx = 0;
    }
}

int32_t SpriteAnimation2D::GetCurrentFrameIndex() const {
    if (m_Frames.empty()) return 0;
    if (m_CurrentFrameIdx >= m_Frames.size()) return m_Frames.back();
    return m_Frames[m_CurrentFrameIdx];
}

void SpriteAnimation2D::Update(float deltaTime) {
    if (!m_IsPlaying || m_IsPaused || m_IsFinished || m_Frames.empty()) {
        return;
    }

    if (deltaTime <= 0.0f) {
        return;
    }

    float frameDuration = (m_FramesPerSecond > 0.0f) ? (1.0f / m_FramesPerSecond) : 0.1f;
    m_Timer += deltaTime;

    while (m_Timer >= frameDuration) {
        m_Timer -= frameDuration;

        if (m_PlayMode == AnimationPlayMode::Loop) {
            m_CurrentFrameIdx = (m_CurrentFrameIdx + 1) % m_Frames.size();
        } else if (m_PlayMode == AnimationPlayMode::Once) {
            if (m_CurrentFrameIdx + 1 < m_Frames.size()) {
                m_CurrentFrameIdx++;
            } else {
                m_IsFinished = true;
                m_IsPlaying = false;
                break;
            }
        } else if (m_PlayMode == AnimationPlayMode::PingPong) {
            if (m_Frames.size() <= 1) {
                m_CurrentFrameIdx = 0;
                break;
            }

            int32_t next = static_cast<int32_t>(m_CurrentFrameIdx) + m_PingPongDirection;
            if (next >= static_cast<int32_t>(m_Frames.size())) {
                m_PingPongDirection = -1;
                m_CurrentFrameIdx = m_Frames.size() - 2;
            } else if (next < 0) {
                m_PingPongDirection = 1;
                m_CurrentFrameIdx = 1;
            } else {
                m_CurrentFrameIdx = static_cast<size_t>(next);
            }
        }
    }
}

bool SpriteAnimation2D::GetCurrentFrameUV(float& u0, float& v0, float& u1, float& v1) const {
    if (!m_SpriteSheet) {
        u0 = 0.0f; v0 = 0.0f;
        u1 = 1.0f; v1 = 1.0f;
        return false;
    }

    int32_t frame = GetCurrentFrameIndex();
    bool success = m_SpriteSheet->GetFrameUV(frame, u0, v0, u1, v1);

    if (m_FlipHorizontal) {
        std::swap(u0, u1);
    }
    if (m_FlipVertical) {
        std::swap(v0, v1);
    }

    return success;
}

} // namespace Sharp::Animation
