#pragma once

#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/3D/Renderer/DepthBuffer.hpp"
#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"
#include "Engine/3D/Math/Transform3D.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Geometry/Mesh3D.hpp"
#include <memory>

namespace Sharp::Renderer {

enum class CullMode {
    None,
    Back,
    Front
};

class SoftwareRenderer3D {
public:
    SoftwareRenderer3D() = default;
    SoftwareRenderer3D(std::shared_ptr<Framebuffer> framebuffer, std::shared_ptr<DepthBuffer> depthBuffer);
    SoftwareRenderer3D(Framebuffer* framebuffer, DepthBuffer* depthBuffer);

    void SetFramebuffer(std::shared_ptr<Framebuffer> framebuffer) { m_Framebuffer = framebuffer; }
    void SetFramebuffer(Framebuffer* rawFramebuffer) { m_Framebuffer = std::shared_ptr<Framebuffer>(rawFramebuffer, [](Framebuffer*){}); }
    [[nodiscard]] std::shared_ptr<Framebuffer> GetFramebuffer() const noexcept { return m_Framebuffer; }

    void SetDepthBuffer(std::shared_ptr<DepthBuffer> depthBuffer) { m_DepthBuffer = depthBuffer; }
    void SetDepthBuffer(DepthBuffer* rawDepthBuffer) { m_DepthBuffer = std::shared_ptr<DepthBuffer>(rawDepthBuffer, [](DepthBuffer*){}); }
    [[nodiscard]] std::shared_ptr<DepthBuffer> GetDepthBuffer() const noexcept { return m_DepthBuffer; }

    void Clear(const Color& color = Color::Black, float depth = 1.0f);
    void ClearColor(const Color& color = Color::Black);
    void ClearDepth(float depth = 1.0f);

    void SetCullMode(CullMode mode) noexcept { m_CullMode = mode; }
    [[nodiscard]] CullMode GetCullMode() const noexcept { return m_CullMode; }

    void SetLightDirection(const Math::Vector3& dir) noexcept { m_LightDirection = dir.Normalized(); }
    [[nodiscard]] Math::Vector3 GetLightDirection() const noexcept { return m_LightDirection; }

    void SetAmbientIntensity(float ambient) noexcept { m_AmbientIntensity = ambient; }
    [[nodiscard]] float GetAmbientIntensity() const noexcept { return m_AmbientIntensity; }

    void DrawMesh(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Color& tint = Color::White);
    void DrawMesh(const Geometry::Mesh3D& mesh, const Math::Transform3D& transform, const Camera3D& camera, const Color& tint = Color::White);
    void DrawGrid(const Camera3D& camera, float spacing = 1.0f, const Color& color = Color(1.0f, 1.0f, 1.0f, 0.25f));

    void DrawTriangle(const Geometry::Vertex3D& v0,
                      const Geometry::Vertex3D& v1,
                      const Geometry::Vertex3D& v2,
                      const Math::Matrix4x4& modelMatrix,
                      const Camera3D& camera,
                      const Color& tint = Color::White);

private:
    std::shared_ptr<Framebuffer> m_Framebuffer;
    std::shared_ptr<DepthBuffer> m_DepthBuffer;

    CullMode m_CullMode = CullMode::Back;
    Math::Vector3 m_LightDirection{0.40824829f, -0.81649658f, 0.40824829f};
    float m_AmbientIntensity = 0.2f;
    float m_DiffuseStrength = 0.8f;
};

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::CullMode;
    using Renderer::SoftwareRenderer3D;
}
