#pragma once

#include "Engine/2D/Animation/SpriteSheet2D.hpp"
#include <vector>
#include <memory>
#include <cstdint>

namespace Sharp::Animation {

enum class AnimationPlayMode {
    Loop,
    Once,
    PingPong
};

class SpriteAnimation2D {
public:
    SpriteAnimation2D() = default;

    SpriteAnimation2D(
        std::shared_ptr<SpriteSheet2D> spriteSheet,
        std::vector<int32_t> frameIndices,
        float framesPerSecond = 10.0f,
        AnimationPlayMode mode = AnimationPlayMode::Loop
    );

    // Playback control
    void Play();
    void Pause();
    void Stop();
    void Restart();

    // Advance animation time
    void Update(float deltaTime);

    // UV query for current frame (takes flipping into account)
    bool GetCurrentFrameUV(float& u0, float& v0, float& u1, float& v1) const;

    // Get current raw frame index from sprite sheet
    [[nodiscard]] int32_t GetCurrentFrameIndex() const;

    // Status queries
    [[nodiscard]] bool IsPlaying() const noexcept { return m_IsPlaying; }
    [[nodiscard]] bool IsPaused() const noexcept { return m_IsPaused; }
    [[nodiscard]] bool IsFinished() const noexcept { return m_IsFinished; }

    // Configuration accessors
    void SetSpriteSheet(std::shared_ptr<SpriteSheet2D> sheet) { m_SpriteSheet = std::move(sheet); }
    [[nodiscard]] std::shared_ptr<SpriteSheet2D> GetSpriteSheet() const noexcept { return m_SpriteSheet; }

    void SetFrames(std::vector<int32_t> frames);
    [[nodiscard]] const std::vector<int32_t>& GetFrames() const noexcept { return m_Frames; }

    void SetFramesPerSecond(float fps) noexcept { m_FramesPerSecond = (fps > 0.0f) ? fps : 1.0f; }
    [[nodiscard]] float GetFramesPerSecond() const noexcept { return m_FramesPerSecond; }

    void SetPlayMode(AnimationPlayMode mode) noexcept { m_PlayMode = mode; }
    [[nodiscard]] AnimationPlayMode GetPlayMode() const noexcept { return m_PlayMode; }

    void SetFlipHorizontal(bool flip) noexcept { m_FlipHorizontal = flip; }
    [[nodiscard]] bool IsFlippedHorizontal() const noexcept { return m_FlipHorizontal; }

    void SetFlipVertical(bool flip) noexcept { m_FlipVertical = flip; }
    [[nodiscard]] bool IsFlippedVertical() const noexcept { return m_FlipVertical; }

    [[nodiscard]] size_t GetCurrentFrameSequenceIndex() const noexcept { return m_CurrentFrameIdx; }

private:
    std::shared_ptr<SpriteSheet2D> m_SpriteSheet = nullptr;
    std::vector<int32_t> m_Frames;
    float m_FramesPerSecond = 10.0f;
    AnimationPlayMode m_PlayMode = AnimationPlayMode::Loop;

    bool m_FlipHorizontal = false;
    bool m_FlipVertical = false;

    bool m_IsPlaying = true;
    bool m_IsPaused = false;
    bool m_IsFinished = false;

    size_t m_CurrentFrameIdx = 0;
    float m_Timer = 0.0f;
    int32_t m_PingPongDirection = 1; // 1 for forward, -1 for backward
};

} // namespace Sharp::Animation

namespace Sharp {
    using SpriteAnimation2D = Animation::SpriteAnimation2D;
    using AnimationPlayMode = Animation::AnimationPlayMode;
}
