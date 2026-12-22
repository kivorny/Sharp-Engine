#include "Engine/3D/Engine3D.hpp"
#include "Engine/3D/Loaders/OBJLoader.hpp"
#include <iostream>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <cstdint>

#ifndef SHARP_COMBINED_TESTS
#define STB_IMAGE_WRITE_IMPLEMENTATION
#endif
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "Engine/Vendor/stb_image_write.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

using namespace Sharp;

namespace {

bool WriteTestPNG(const std::filesystem::path& path,
                  const std::vector<std::uint8_t>& pixels,
                  int width, int height, int channels = 4) {
    return stbi_write_png(path.string().c_str(), width, height, channels,
                          pixels.data(), width * channels) != 0;
}

bool WriteTestJPG(const std::filesystem::path& path,
                  const std::vector<std::uint8_t>& pixels,
                  int width, int height, int channels = 3) {
    return stbi_write_jpg(path.string().c_str(), width, height, channels,
                          pixels.data(), 100) != 0;
}

} // namespace

void TestVector3Math() {
    std::cout << "[Test] 3D Vector3 Math..." << std::endl;

    Math::Vector3 a(1.0f, 2.0f, 3.0f);
    Math::Vector3 b(4.0f, -5.0f, 6.0f);

    // Addition & Subtraction
    Math::Vector3 sum = a + b;
    assert(sum.x == 5.0f && sum.y == -3.0f && sum.z == 9.0f);

    Math::Vector3 diff = a - b;
    assert(diff.x == -3.0f && diff.y == 7.0f && diff.z == -3.0f);

    // Scalar mult & div
    Math::Vector3 scaled = a * 2.0f;
    assert(scaled.x == 2.0f && scaled.y == 4.0f && scaled.z == 6.0f);

    Math::Vector3 div = scaled / 2.0f;
    assert(div == a);

    // Dot product
    float dot = a.Dot(b);
    assert(std::abs(dot - (1.0f * 4.0f + 2.0f * -5.0f + 3.0f * 6.0f)) < 1e-5f);
    assert(std::abs(dot - 12.0f) < 1e-5f);

    float staticDot = Math::Vector3::Dot(a, b);
    assert(std::abs(staticDot - 12.0f) < 1e-5f);

    // Cross product
    Math::Vector3 xUnit(1.0f, 0.0f, 0.0f);
    Math::Vector3 yUnit(0.0f, 1.0f, 0.0f);
    Math::Vector3 zUnit = Math::Vector3::Cross(xUnit, yUnit);
    assert(std::abs(zUnit.x - 0.0f) < 1e-5f);
    assert(std::abs(zUnit.y - 0.0f) < 1e-5f);
    assert(std::abs(zUnit.z - 1.0f) < 1e-5f);

    Math::Vector3 negZUnit = Math::Vector3::Cross(yUnit, xUnit);
    assert(negZUnit == -zUnit);

    // Length and Normalization
    Math::Vector3 v(0.0f, 3.0f, 4.0f);
    assert(std::abs(v.LengthSquared() - 25.0f) < 1e-5f);
    assert(std::abs(v.Length() - 5.0f) < 1e-5f);

    Math::Vector3 norm = v.Normalized();
    assert(std::abs(norm.Length() - 1.0f) < 1e-5f);
    assert(std::abs(norm.x - 0.0f) < 1e-5f);
    assert(std::abs(norm.y - 0.6f) < 1e-5f);
    assert(std::abs(norm.z - 0.8f) < 1e-5f);

    // Distance
    float dist = Math::Vector3::Distance(Math::Vector3(0.0f, 0.0f, 0.0f), Math::Vector3(1.0f, 2.0f, 2.0f));
    assert(std::abs(dist - 3.0f) < 1e-5f);

    // Lerp
    Math::Vector3 p0(0.0f, 10.0f, 20.0f);
    Math::Vector3 p1(10.0f, 20.0f, 30.0f);
    Math::Vector3 mid = Math::Vector3::Lerp(p0, p1, 0.5f);
    assert(std::abs(mid.x - 5.0f) < 1e-5f);
    assert(std::abs(mid.y - 15.0f) < 1e-5f);
    assert(std::abs(mid.z - 25.0f) < 1e-5f);

    // Constants
    assert(Math::Vector3::Zero == Math::Vector3(0.0f, 0.0f, 0.0f));
    assert(Math::Vector3::One == Math::Vector3(1.0f, 1.0f, 1.0f));
    assert(Math::Vector3::Up == Math::Vector3(0.0f, 1.0f, 0.0f));
    assert(Math::Vector3::Down == Math::Vector3(0.0f, -1.0f, 0.0f));
    assert(Math::Vector3::Forward == Math::Vector3(0.0f, 0.0f, 1.0f));
    assert(Math::Vector3::Back == Math::Vector3(0.0f, 0.0f, -1.0f));
    assert(Math::Vector3::Left == Math::Vector3(-1.0f, 0.0f, 0.0f));
    assert(Math::Vector3::Right == Math::Vector3(1.0f, 0.0f, 0.0f));

    // Vector4 test
    Math::Vector4 v4(1.0f, 2.0f, 3.0f, 4.0f);
    assert(v4.x == 1.0f && v4.y == 2.0f && v4.z == 3.0f && v4.w == 4.0f);
    Math::Vector3 v3From4 = v4.ToVector3();
    assert(v3From4.x == 1.0f && v3From4.y == 2.0f && v3From4.z == 3.0f);
    Math::Vector3 persDiv = v4.PerspectiveDivided();
    assert(std::abs(persDiv.x - 0.25f) < 1e-5f);

    std::cout << "  ✓ Vector3 and Vector4 tests passed!" << std::endl;
}

void TestMatrix4x4() {
    std::cout << "[Test] 3D Matrix4x4..." << std::endl;

    // Identity
    Math::Matrix4x4 ident = Math::Matrix4x4::Identity();
    Math::Vector3 pt(3.0f, 7.0f, 11.0f);
    Math::Vector3 ptIdent = ident.MultiplyPoint(pt);
    assert(std::abs(ptIdent.x - 3.0f) < 1e-5f);
    assert(std::abs(ptIdent.y - 7.0f) < 1e-5f);
    assert(std::abs(ptIdent.z - 11.0f) < 1e-5f);

    // Translation
    Math::Matrix4x4 trans = Math::Matrix4x4::Translation({5.0f, -2.0f, 4.0f});
    Math::Vector3 ptTrans = trans.MultiplyPoint(pt);
    assert(std::abs(ptTrans.x - 8.0f) < 1e-5f);
    assert(std::abs(ptTrans.y - 5.0f) < 1e-5f);
    assert(std::abs(ptTrans.z - 15.0f) < 1e-5f);

    // Scale
    Math::Matrix4x4 scale = Math::Matrix4x4::Scale({2.0f, 3.0f, 0.5f});
    Math::Vector3 ptScale = scale.MultiplyPoint(pt);
    assert(std::abs(ptScale.x - 6.0f) < 1e-5f);
    assert(std::abs(ptScale.y - 21.0f) < 1e-5f);
    assert(std::abs(ptScale.z - 5.5f) < 1e-5f);

    // Rotation around Z (90 degrees = pi / 2)
    Math::Matrix4x4 rotZ = Math::Matrix4x4::RotationZ(1.5707963f);
    Math::Vector3 rotated = rotZ.MultiplyPoint({1.0f, 0.0f, 0.0f});
    assert(std::abs(rotated.x - 0.0f) < 1e-4f);
    assert(std::abs(rotated.y - 1.0f) < 1e-4f);
    assert(std::abs(rotated.z - 0.0f) < 1e-4f);

    // LookAt Matrix
    Math::Vector3 eye(0.0f, 0.0f, 5.0f);
    Math::Vector3 target(0.0f, 0.0f, 0.0f);
    Math::Vector3 up(0.0f, 1.0f, 0.0f);
    Math::Matrix4x4 view = Math::Matrix4x4::LookAt(eye, target, up);

    // Target in view space should be at (0, 0, -5)
    Math::Vector3 viewTarget = view.MultiplyPoint(target);
    assert(std::abs(viewTarget.x) < 1e-4f);
    assert(std::abs(viewTarget.y) < 1e-4f);
    assert(std::abs(viewTarget.z - (-5.0f)) < 1e-4f);

    // Eye in view space should be at (0, 0, 0)
    Math::Vector3 viewEye = view.MultiplyPoint(eye);
    assert(std::abs(viewEye.x) < 1e-4f);
    assert(std::abs(viewEye.y) < 1e-4f);
    assert(std::abs(viewEye.z) < 1e-4f);

    // Perspective Projection
    float fov = 1.04719755f; // 60 degrees
    float aspect = 4.0f / 3.0f;
    float nearP = 0.1f;
    float farP = 100.0f;
    Math::Matrix4x4 proj = Math::Matrix4x4::Perspective(fov, aspect, nearP, farP);

    // Point on near plane along center: (0, 0, -nearP)
    Math::Vector4 nearPoint(0.0f, 0.0f, -nearP, 1.0f);
    Math::Vector4 clipNear = proj * nearPoint;
    assert(std::abs(clipNear.w - nearP) < 1e-4f);
    float ndcNearZ = clipNear.z / clipNear.w;
    assert(std::abs(ndcNearZ - (-1.0f)) < 1e-4f); // Maps to -1 in NDC

    // Point on far plane along center: (0, 0, -farP)
    Math::Vector4 farPoint(0.0f, 0.0f, -farP, 1.0f);
    Math::Vector4 clipFar = proj * farPoint;
    float ndcFarZ = clipFar.z / clipFar.w;
    assert(std::abs(ndcFarZ - 1.0f) < 1e-4f); // Maps to +1 in NDC

    // Orthographic Projection
    Math::Matrix4x4 ortho = Math::Matrix4x4::Orthographic(-10.0f, 10.0f, -5.0f, 5.0f, 0.1f, 100.0f);
    Math::Vector3 orthoPt = ortho.MultiplyPoint({10.0f, 5.0f, -0.1f});
    assert(std::abs(orthoPt.x - 1.0f) < 1e-4f);
    assert(std::abs(orthoPt.y - 1.0f) < 1e-4f);
    assert(std::abs(orthoPt.z - (-1.0f)) < 1e-4f);

    // Matrix Inversion
    Math::Matrix4x4 trs = trans * (rotZ * scale);
    Math::Matrix4x4 invTRS = trs.Inversed();
    Math::Matrix4x4 prod = trs * invTRS;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float expected = (row == col) ? 1.0f : 0.0f;
            assert(std::abs(prod(row, col) - expected) < 1e-4f);
        }
    }

    std::cout << "  ✓ Matrix4x4 tests passed!" << std::endl;
}

void TestTransform3D() {
    std::cout << "[Test] 3D Transform3D & Quaternion..." << std::endl;

    // Quaternion Identity
    Math::Quaternion qIdent = Math::Quaternion::Identity();
    assert(qIdent.x == 0.0f && qIdent.y == 0.0f && qIdent.z == 0.0f && qIdent.w == 1.0f);

    // Quaternion FromEuler (90 deg around Y)
    Math::Quaternion qRotY = Math::Quaternion::FromEuler(0.0f, 1.5707963f, 0.0f);
    Math::Vector3 forwardRot = qRotY * Math::Vector3(0.0f, 0.0f, 1.0f);
    assert(std::abs(forwardRot.x - 1.0f) < 1e-4f);
    assert(std::abs(forwardRot.y - 0.0f) < 1e-4f);
    assert(std::abs(forwardRot.z - 0.0f) < 1e-4f);

    // Quaternion Slerp
    Math::Quaternion qSlerp = Math::Quaternion::Slerp(qIdent, qRotY, 0.5f);
    // At t=0.5, 45 deg rotation around Y
    Math::Vector3 forwardHalf = qSlerp * Math::Vector3(0.0f, 0.0f, 1.0f);
    assert(std::abs(forwardHalf.x - std::sin(0.785398f)) < 1e-3f);
    assert(std::abs(forwardHalf.z - std::cos(0.785398f)) < 1e-3f);

    // Transform3D
    Math::Transform3D transform({10.0f, 20.0f, 30.0f}, qRotY, {2.0f, 2.0f, 2.0f});
    Math::Matrix4x4 worldMat = transform.GetWorldMatrix();
    assert(worldMat.m[15] == 1.0f);

    // Local point (0, 0, 1) scaled by 2 -> (0, 0, 2), rotated 90 deg around Y -> (2, 0, 0), translated -> (12, 20, 30)
    Math::Vector3 localPt(0.0f, 0.0f, 1.0f);
    Math::Vector3 worldPt = worldMat.MultiplyPoint(localPt);
    assert(std::abs(worldPt.x - 12.0f) < 1e-4f);
    assert(std::abs(worldPt.y - 20.0f) < 1e-4f);
    assert(std::abs(worldPt.z - 30.0f) < 1e-4f);

    Math::Vector3 backToLocal = transform.InverseTransformPoint(worldPt);
    assert(std::abs(backToLocal.x - localPt.x) < 1e-4f);
    assert(std::abs(backToLocal.y - localPt.y) < 1e-4f);
    assert(std::abs(backToLocal.z - localPt.z) < 1e-4f);

    std::cout << "  ✓ Transform3D and Quaternion tests passed!" << std::endl;
}

void TestMesh3D() {
    std::cout << "[Test] 3D Mesh3D Procedural Creation..." << std::endl;

    // Cube
    auto cube = Geometry::Mesh3D::CreateCube(2.0f);
    assert(cube.GetVertexCount() == 24);
    assert(cube.GetIndexCount() == 36);
    assert(cube.GetTriangleCount() == 12);

    // Front face (vertices 0..3) normal should be +Z
    for (size_t i = 0; i < 4; ++i) {
        assert(cube.vertices[i].normal == Math::Vector3(0.0f, 0.0f, 1.0f));
    }

    // Top face (vertices 8..11) normal should be +Y
    for (size_t i = 8; i < 12; ++i) {
        assert(cube.vertices[i].normal == Math::Vector3(0.0f, 1.0f, 0.0f));
    }

    // Plane
    auto plane = Geometry::Mesh3D::CreatePlane(10.0f, 10.0f);
    assert(plane.GetVertexCount() == 4);
    assert(plane.GetIndexCount() == 6);
    assert(plane.GetTriangleCount() == 2);
    for (const auto& v : plane.vertices) {
        assert(v.normal == Math::Vector3(0.0f, 1.0f, 0.0f));
    }

    std::cout << "  ✓ Mesh3D procedural generation passed!" << std::endl;
}

void TestDepthBuffer() {
    std::cout << "[Test] 3D DepthBuffer..." << std::endl;

    Renderer::DepthBuffer depthBuf(80, 60, 1.0f);
    assert(depthBuf.GetWidth() == 80);
    assert(depthBuf.GetHeight() == 60);
    assert(depthBuf.GetPixelCount() == 4800);
    assert(depthBuf.IsValid());

    // Initially clear at 1.0f
    assert(depthBuf.GetDepth(40, 30) == 1.0f);
    assert(depthBuf.GetDepth(0, 0) == 1.0f);

    // Test and Set closer depth (0.5 < 1.0) -> must succeed
    bool pass1 = depthBuf.TestAndSet(40, 30, 0.5f);
    assert(pass1);
    assert(depthBuf.GetDepth(40, 30) == 0.5f);

    // Test and Set further depth (0.7 >= 0.5) -> must fail and keep 0.5f
    bool pass2 = depthBuf.TestAndSet(40, 30, 0.7f);
    assert(!pass2);
    assert(depthBuf.GetDepth(40, 30) == 0.5f);

    // Test and Set even closer depth (0.2 < 0.5) -> must succeed and update
    bool pass3 = depthBuf.TestAndSet(40, 30, 0.2f);
    assert(pass3);
    assert(depthBuf.GetDepth(40, 30) == 0.2f);

    // Out of bounds checks
    assert(!depthBuf.TestAndSet(-1, 30, 0.1f));
    assert(!depthBuf.TestAndSet(80, 30, 0.1f));
    assert(!depthBuf.TestAndSet(40, -1, 0.1f));
    assert(!depthBuf.TestAndSet(40, 60, 0.1f));

    // Depth value out of [0, 1] range checks
    assert(!depthBuf.TestAndSet(40, 30, -0.1f));
    assert(!depthBuf.TestAndSet(40, 30, 1.1f));

    // Clear
    depthBuf.Clear(0.8f);
    assert(depthBuf.GetDepth(40, 30) == 0.8f);

    std::cout << "  ✓ DepthBuffer tests passed!" << std::endl;
}

void TestSoftwareRenderer3D() {
    std::cout << "[Test] 3D SoftwareRenderer3D Cube Rasterization..." << std::endl;

    const int32_t width = 128;
    const int32_t height = 128;

    auto fb = std::make_shared<Renderer::Framebuffer>(width, height, Renderer::Color::Black);
    auto depthBuf = std::make_shared<Renderer::DepthBuffer>(width, height, 1.0f);

    Renderer::SoftwareRenderer3D renderer(fb, depthBuf);
    renderer.SetLightDirection(Math::Vector3(0.5f, 1.0f, 0.5f));
    renderer.SetAmbientIntensity(0.3f);
    renderer.SetCullMode(Renderer::CullMode::Back);

    // Setup camera
    Renderer::Camera3D camera;
    camera.position = Math::Vector3(0.0f, 0.0f, 3.0f);
    camera.target = Math::Vector3(0.0f, 0.0f, 0.0f);
    camera.up = Math::Vector3(0.0f, 1.0f, 0.0f);
    camera.fov = 1.04719755f; // 60 deg
    camera.aspectRatio = 1.0f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 100.0f;

    // Create cube and rotated transform
    auto cube = Geometry::Mesh3D::CreateCube(1.0f);
    Math::Transform3D transform(
        Math::Vector3(0.0f, 0.0f, 0.0f),
        Math::Quaternion::FromEuler(0.4f, 0.6f, 0.0f),
        Math::Vector3(1.0f, 1.0f, 1.0f)
    );

    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawMesh(cube, transform, camera, Renderer::Color::Red);

    // Center pixel of framebuffer (64, 64) should have been rendered with cube pixels!
    uint32_t centerPixel = fb->GetPixel(64, 64);
    Renderer::Color centerCol = fb->GetPixelColor(64, 64);
    float centerDepth = depthBuf->GetDepth(64, 64);

    // Pixel must not be black, and depth must be less than 1.0
    assert(centerPixel != Renderer::Color::Black.ToRGBA8());
    assert(centerCol.r > 0.1f);
    assert(centerDepth < 1.0f && centerDepth > 0.0f);

    // Far corner pixel (5, 5) should remain untouched (black and depth 1.0f)
    uint32_t cornerPixel = fb->GetPixel(5, 5);
    float cornerDepth = depthBuf->GetDepth(5, 5);
    assert(cornerPixel == Renderer::Color::Black.ToRGBA8());
    assert(cornerDepth == 1.0f);

    // Count rendered non-black pixels to ensure significant portion of cube is drawn
    size_t renderedPixelCount = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (fb->GetPixel(x, y) != Renderer::Color::Black.ToRGBA8()) {
                renderedPixelCount++;
            }
        }
    }
    // Cube at distance 3 with 60 deg FOV on 128x128 buffer should take hundreds to thousands of pixels
    assert(renderedPixelCount > 300);

    // Test Occlusion: Render a closer green plane/cube in front of the red cube
    // Any overlap with closer object should overwrite the red pixels with green and update depth
    auto frontCube = Geometry::Mesh3D::CreateCube(0.5f);
    Math::Transform3D frontTransform(
        Math::Vector3(0.0f, 0.0f, 0.8f), // closer to camera at (0, 0, 3)
        Math::Quaternion::Identity(),
        Math::Vector3(1.0f, 1.0f, 1.0f)
    );

    float preDepth = depthBuf->GetDepth(64, 64);
    renderer.DrawMesh(frontCube, frontTransform, camera, Renderer::Color::Green);
    float postDepth = depthBuf->GetDepth(64, 64);
    Renderer::Color postCol = fb->GetPixelColor(64, 64);

    // Front cube is closer, so depth must decrease and green component must dominate
    assert(postDepth < preDepth);
    assert(postCol.g > postCol.r);

    std::cout << "  ✓ SoftwareRenderer3D rasterization & depth buffering passed!" << std::endl;
}

void TestSoftwareRenderer3DGrid() {
    std::cout << "[Test] 3D SoftwareRenderer3D infinite grid..." << std::endl;

    constexpr int32_t size = 96;
    auto framebuffer = std::make_shared<Renderer::Framebuffer>(size, size, Renderer::Color::Black);
    auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(size, size, 1.0f);
    Renderer::SoftwareRenderer3D renderer(framebuffer, depthBuffer);

    Renderer::Camera3D camera;
    camera.position = Math::Vector3(0.0f, 3.0f, 5.0f);
    camera.target = Math::Vector3(0.0f, 0.0f, 0.0f);
    camera.aspectRatio = 1.0f;
    camera.farPlane = 30.0f;

    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawGrid(camera);

    size_t gridPixels = 0;
    bool hasXAxisColor = false;
    bool hasZAxisColor = false;
    for (const uint32_t pixel : framebuffer->GetBuffer()) {
        if (pixel != Renderer::Color::Black.ToRGBA8()) {
            ++gridPixels;
            const Renderer::Color color = Renderer::Color::FromRGBA8(pixel);
            assert(color.a == 1.0f);
            hasXAxisColor = hasXAxisColor || color.r > color.b * 2.0f;
            hasZAxisColor = hasZAxisColor || color.b > color.r * 2.0f;
        }
    }
    assert(gridPixels > 0);
    assert(hasXAxisColor);
    assert(hasZAxisColor);

    renderer.Clear(Renderer::Color::Black, 1.0f);
    camera.position = Math::Vector3(0.0f, 5.0f, 0.0f);
    camera.target = Math::Vector3(0.0f, 6.0f, 0.0f);
    camera.up = Math::Vector3(0.0f, 0.0f, 1.0f);
    renderer.DrawGrid(camera);
    for (const uint32_t pixel : framebuffer->GetBuffer()) {
        assert(pixel == Renderer::Color::Black.ToRGBA8());
    }

    std::cout << "  ✓ SoftwareRenderer3D infinite grid passed!" << std::endl;
}

void TestSoftwareRenderer3DLightingAndNearClipping() {
    std::cout << "[Test] 3D SoftwareRenderer3D lighting and near-plane clipping..." << std::endl;

    constexpr int32_t size = 128;
    auto framebuffer = std::make_shared<Renderer::Framebuffer>(size, size, Renderer::Color::Black);
    auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(size, size, 1.0f);
    Renderer::SoftwareRenderer3D renderer;
    renderer.SetFramebuffer(framebuffer);
    renderer.SetDepthBuffer(depthBuffer);
    renderer.SetCullMode(Renderer::CullMode::None);

    Renderer::Camera3D camera;
    camera.position = Math::Vector3(0.0f, 0.0f, 0.0f);
    camera.target = Math::Vector3(0.0f, 0.0f, -1.0f);
    camera.aspectRatio = 1.0f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 10.0f;

    const Math::Vector3 litNormal(0.0f, 1.0f, 0.0f);
    const Geometry::Vertex3D a(Math::Vector3(-0.6f, -0.6f, -1.0f), litNormal);
    const Geometry::Vertex3D b(Math::Vector3(0.6f, -0.6f, -1.0f), litNormal);
    const Geometry::Vertex3D c(Math::Vector3(0.0f, 0.6f, -1.0f), litNormal);
    renderer.DrawTriangle(a, b, c, Math::Matrix4x4::Identity(), camera);

    const Renderer::Color center = framebuffer->GetPixelColor(size / 2, size / 2);
    assert(center.r > 0.85f && center.r < 1.0f);
    assert(center.g > 0.85f && center.g < 1.0f);
    assert(center.b > 0.85f && center.b < 1.0f);
    assert(std::abs(renderer.GetAmbientIntensity() - 0.2f) < 1e-5f);

    const auto countRenderedPixels = [&]() {
        size_t count = 0;
        for (const uint32_t pixel : framebuffer->GetBuffer()) {
            if (pixel != Renderer::Color::Black.ToRGBA8()) {
                ++count;
            }
        }
        return count;
    };

    renderer.Clear(Renderer::Color::Black, 1.0f);
    const Geometry::Vertex3D behind(Math::Vector3(-0.5f, -0.5f, -0.05f), litNormal);
    const Geometry::Vertex3D lower(Math::Vector3(0.5f, -0.5f, -1.0f), litNormal);
    const Geometry::Vertex3D upper(Math::Vector3(0.0f, 0.5f, -1.0f), litNormal);
    renderer.DrawTriangle(behind, lower, upper, Math::Matrix4x4::Identity(), camera);
    assert(countRenderedPixels() > 0);

    renderer.Clear(Renderer::Color::Black, 1.0f);
    const Geometry::Vertex3D behindLeft(Math::Vector3(-0.5f, -0.5f, -0.05f), litNormal);
    const Geometry::Vertex3D behindRight(Math::Vector3(0.5f, -0.5f, -0.05f), litNormal);
    renderer.DrawTriangle(behindLeft, behindRight, upper, Math::Matrix4x4::Identity(), camera);
    assert(countRenderedPixels() > 0);

    std::cout << "  ✓ SoftwareRenderer3D lighting and near-plane clipping passed!" << std::endl;
}

void TestSoftwareRenderer3DPerspectiveColorAndFrustumClipping() {
    std::cout << "[Test] 3D SoftwareRenderer3D perspective color and frustum clipping..." << std::endl;

    constexpr int32_t size = 128;
    auto framebuffer = std::make_shared<Renderer::Framebuffer>(size, size, Renderer::Color::Black);
    auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(size, size, 1.0f);
    Renderer::SoftwareRenderer3D renderer(framebuffer, depthBuffer);
    renderer.SetCullMode(Renderer::CullMode::None);
    renderer.SetAmbientIntensity(1.0f);
    renderer.SetDiffuseStrength(0.0f);
    renderer.SetSpecularStrength(0.0f);

    Renderer::Camera3D camera;
    camera.position = Math::Vector3(0.0f, 0.0f, 0.0f);
    camera.target = Math::Vector3(0.0f, 0.0f, -1.0f);
    camera.aspectRatio = 1.0f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 10.0f;

    const Geometry::Vertex3D red(
        Math::Vector3(-1.0f, -1.0f, -2.0f), Math::Vector3::Up,
        Math::Vector2(0.0f, 0.0f), Renderer::Color::Red.ToRGBA8());
    const Geometry::Vertex3D green(
        Math::Vector3(1.0f, -1.0f, -2.0f), Math::Vector3::Up,
        Math::Vector2(1.0f, 0.0f), Renderer::Color::Green.ToRGBA8());
    const Geometry::Vertex3D blue(
        Math::Vector3(0.0f, 1.0f, -2.0f), Math::Vector3::Up,
        Math::Vector2(0.5f, 1.0f), Renderer::Color::Blue.ToRGBA8());

    renderer.DrawTriangle(red, green, blue, Math::Matrix4x4::Identity(), camera);
    const Renderer::Color interpolated = framebuffer->GetPixelColor(size / 2, size / 2);
    assert(interpolated.r > 0.1f);
    assert(interpolated.g > 0.1f);
    assert(interpolated.b > 0.1f);

    renderer.Clear(Renderer::Color::Black, 1.0f);
    const Geometry::Vertex3D leftA(Math::Vector3(-0.5f, -0.5f, -2.0f), Math::Vector3::Up);
    const Geometry::Vertex3D leftB(Math::Vector3(0.5f, -0.5f, -2.0f), Math::Vector3::Up);
    const Geometry::Vertex3D outsideRight(Math::Vector3(30.0f, 0.0f, -2.0f), Math::Vector3::Up);
    renderer.DrawTriangle(leftA, leftB, outsideRight, Math::Matrix4x4::Identity(), camera);
    size_t clippedPixelCount = 0;
    for (const uint32_t pixel : framebuffer->GetBuffer()) {
        if (pixel != Renderer::Color::Black.ToRGBA8()) {
            ++clippedPixelCount;
        }
    }
    assert(clippedPixelCount > 0);

    renderer.Clear(Renderer::Color::Black, 1.0f);
    const Geometry::Vertex3D outsideA(Math::Vector3(20.0f, -0.5f, -2.0f), Math::Vector3::Up);
    const Geometry::Vertex3D outsideB(Math::Vector3(21.0f, 0.5f, -2.0f), Math::Vector3::Up);
    const Geometry::Vertex3D outsideC(Math::Vector3(22.0f, -0.5f, -2.0f), Math::Vector3::Up);
    renderer.DrawTriangle(outsideA, outsideB, outsideC, Math::Matrix4x4::Identity(), camera);
    for (const uint32_t pixel : framebuffer->GetBuffer()) {
        assert(pixel == Renderer::Color::Black.ToRGBA8());
    }

    camera.farPlane = 5.0f;
    const Geometry::Vertex3D farA(Math::Vector3(-1.0f, -1.0f, -10.0f), Math::Vector3::Up);
    const Geometry::Vertex3D farB(Math::Vector3(1.0f, -1.0f, -10.0f), Math::Vector3::Up);
    const Geometry::Vertex3D farC(Math::Vector3(0.0f, 1.0f, -10.0f), Math::Vector3::Up);
    renderer.DrawTriangle(farA, farB, farC, Math::Matrix4x4::Identity(), camera);
    for (const uint32_t pixel : framebuffer->GetBuffer()) {
        assert(pixel == Renderer::Color::Black.ToRGBA8());
    }

    std::cout << "  ✓ Perspective color interpolation and frustum clipping passed!" << std::endl;
}

void TestSkyRenderer() {
    std::cout << "[Test] Atmospheric sky renderer..." << std::endl;

    constexpr int32_t width = 256;
    constexpr int32_t height = 144;
    auto framebuffer = std::make_shared<Renderer::Framebuffer>(width, height, Renderer::Color::Black);

    Renderer::Camera3D camera;
    camera.position = Math::Vector3(0.0f, 2.0f, 7.0f);
    camera.target = Math::Vector3(0.0f, 1.6f, 0.0f);
    camera.up = Math::Vector3(0.0f, 1.0f, 0.0f);
    camera.fov = 1.04719755f;
    camera.aspectRatio = static_cast<float>(width) / static_cast<float>(height);
    camera.nearPlane = 0.1f;
    camera.farPlane = 1500.0f;

    Renderer::SkySettings sky;
    sky.sunDirection = Math::Vector3(0.42f, 0.66f, 0.36f);
    sky.time = 1.0f;
    sky.exposure = 0.62f;

    Renderer::SkyRenderer renderer;
    renderer.Render(camera, *framebuffer, sky);

    const Renderer::Color zenith = framebuffer->GetPixelColor(width / 2, 8);
    assert(zenith.b > zenith.r);
    assert(zenith.b > 0.2f);
    assert(zenith.r < 0.85f);

    const Renderer::Color horizon = framebuffer->GetPixelColor(width / 2, height / 2 - 12);
    assert(horizon.b > 0.2f);
    assert(horizon.r > 0.15f);

    const Renderer::Color ground = framebuffer->GetPixelColor(width / 2, height - 8);
    assert(ground.r > 0.3f && ground.g > 0.3f && ground.b > 0.3f);

    bool hasVariation = false;
    const Renderer::Color first = framebuffer->GetPixelColor(0, 0);
    for (const uint32_t pixel : framebuffer->GetBuffer()) {
        const Renderer::Color color = Renderer::Color::FromRGBA8(pixel);
        if (std::abs(color.r - first.r) > 0.02f ||
            std::abs(color.g - first.g) > 0.02f ||
            std::abs(color.b - first.b) > 0.02f) {
            hasVariation = true;
            break;
        }
    }
    assert(hasVariation);

    const std::vector<uint32_t> firstView = framebuffer->GetBuffer();
    const Math::Vector3 cameraOffset(2500.0f, 0.0f, 0.0f);
    camera.position = camera.position + cameraOffset;
    camera.target = camera.target + cameraOffset;
    renderer.Render(camera, *framebuffer, sky);
    float cameraTranslationDifference = 0.0f;
    for (size_t i = 0; i < firstView.size(); ++i) {
        const Renderer::Color before = Renderer::Color::FromRGBA8(firstView[i]);
        const Renderer::Color after =
            Renderer::Color::FromRGBA8(framebuffer->GetBuffer()[i]);
        cameraTranslationDifference += std::abs(before.r - after.r) +
            std::abs(before.g - after.g) + std::abs(before.b - after.b);
    }
    assert(cameraTranslationDifference < 1e-5f);

    // Point the camera straight at the sun: the centre must contain the sun disc.
    camera.position = Math::Vector3(0.0f, 0.0f, 0.0f);
    camera.target = sky.sunDirection.Normalized() * 10.0f;
    renderer.Render(camera, *framebuffer, sky);
    const Renderer::Color sun = framebuffer->GetPixelColor(width / 2, height / 2);
    assert(sun.r > 0.85f && sun.g > 0.70f && sun.b > 0.45f);

    const Renderer::Color sampled = Renderer::SampleSky(Math::Vector3(0.0f, 1.0f, 0.0f), sky);
    assert(std::isfinite(sampled.r) && std::isfinite(sampled.g) && std::isfinite(sampled.b));
    assert(sky.sunDiscSize >= 0.01f);
    assert(sky.enableGodRays);
    assert(sky.godRaysIntensity > 0.0f);

    std::cout << "  ✓ Atmospheric sky renderer passed!" << std::endl;
}

void TestMeshPrimitives() {
    std::cout << "[Test] Procedural mesh primitives..." << std::endl;

    const auto sphere = Geometry::Mesh3D::CreateSphere(1.0f, 24, 16);
    assert(sphere.GetVertexCount() == 25u * 17u);
    assert(sphere.GetTriangleCount() == 24u * 16u * 2u);
    for (const auto& vertex : sphere.vertices) {
        assert(std::abs(vertex.normal.Length() - 1.0f) < 1e-3f);
        assert(std::abs(vertex.position.Length() - 1.0f) < 1e-3f);
    }

    const auto cylinder = Geometry::Mesh3D::CreateCylinder(0.5f, 1.5f, 24);
    assert(cylinder.GetVertexCount() == 24u * 2u + 2u);
    assert(cylinder.GetTriangleCount() == 24u * 4u);

    const auto cone = Geometry::Mesh3D::CreateCone(0.5f, 1.0f, 24);
    assert(cone.GetVertexCount() == 24u + 2u);
    assert(cone.GetTriangleCount() == 24u * 2u);

    const auto torus = Geometry::Mesh3D::CreateTorus(0.6f, 0.2f, 32, 16);
    assert(torus.GetVertexCount() == 33u * 17u);
    assert(torus.GetTriangleCount() == 32u * 16u * 2u);

    const auto disc = Geometry::Mesh3D::CreateDisc(0.5f, 32);
    assert(disc.GetVertexCount() == 33u);
    assert(disc.GetTriangleCount() == 32u);

    const auto checker = Geometry::Mesh3D::CreateCheckerboard(10.0f, 10.0f, 5, 5);
    assert(checker.GetVertexCount() == 25u * 4u);
    assert(checker.GetTriangleCount() == 25u * 2u);

    const auto visiblePixels = [](const Geometry::Mesh3D& mesh) {
        auto framebuffer = std::make_shared<Renderer::Framebuffer>(96, 96, Renderer::Color::Black);
        auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(96, 96, 1.0f);
        Renderer::SoftwareRenderer3D renderer(framebuffer, depthBuffer);
        renderer.SetCullMode(Renderer::CullMode::Back);
        renderer.SetAmbientIntensity(1.0f);
        renderer.SetDiffuseStrength(0.0f);
        renderer.SetSpecularStrength(0.0f);

        Renderer::Camera3D camera;
        camera.position = Math::Vector3(0.0f, 1.5f, 4.0f);
        camera.target = Math::Vector3(0.0f, 0.3f, 0.0f);
        camera.aspectRatio = 1.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;

        renderer.Clear(Renderer::Color::Black, 1.0f);
        renderer.DrawMesh(mesh, Math::Matrix4x4::Identity(), camera, Renderer::Color::White);

        size_t count = 0;
        for (const uint32_t pixel : framebuffer->GetBuffer()) {
            if (pixel != Renderer::Color::Black.ToRGBA8()) {
                ++count;
            }
        }
        return count;
    };

    assert(visiblePixels(sphere) > 200);
    assert(visiblePixels(cylinder) > 100);
    assert(visiblePixels(cone) > 50);
    assert(visiblePixels(torus) > 100);
    assert(visiblePixels(disc) > 50);

    std::cout << "  ✓ Procedural mesh primitives passed!" << std::endl;
}

void TestMaterialFogAndTonemap() {
    std::cout << "[Test] Materials, fog and output transform..." << std::endl;

    auto framebuffer = std::make_shared<Renderer::Framebuffer>(64, 64, Renderer::Color::Black);
    auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(64, 64, 1.0f);
    Renderer::SoftwareRenderer3D renderer(framebuffer, depthBuffer);
    renderer.SetCullMode(Renderer::CullMode::None);
    renderer.SetAmbientIntensity(1.0f);
    renderer.SetDiffuseStrength(0.0f);
    renderer.SetSpecularStrength(0.0f);

    Renderer::Camera3D camera;
    camera.position = Math::Vector3(0.0f, 0.0f, 0.0f);
    camera.target = Math::Vector3(0.0f, 0.0f, -1.0f);
    camera.aspectRatio = 1.0f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 10.0f;

    const Geometry::Vertex3D a(Math::Vector3(-1.0f, -1.0f, -2.0f));
    const Geometry::Vertex3D b(Math::Vector3(1.0f, -1.0f, -2.0f));
    const Geometry::Vertex3D c(Math::Vector3(0.0f, 1.0f, -2.0f));

    Renderer::Material3D redMaterial;
    redMaterial.albedo = Renderer::Color::Red;
    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawTriangle(a, b, c, Math::Matrix4x4::Identity(), camera, redMaterial);
    Renderer::Color center = framebuffer->GetPixelColor(32, 32);
    assert(center.r > 0.8f && center.g < 0.2f && center.b < 0.2f);

    Renderer::FogSettings fog;
    fog.enabled = true;
    fog.color = Renderer::Color::Blue;
    fog.density = 1.0f;
    fog.start = 0.0f;
    fog.end = 100.0f;
    renderer.SetFog(fog);
    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawTriangle(a, b, c, Math::Matrix4x4::Identity(), camera, redMaterial);
    center = framebuffer->GetPixelColor(32, 32);
    assert(center.b > center.r);

    renderer.SetFogEnabled(false);
    renderer.SetToneMappingEnabled(true);
    renderer.SetExposure(1.0f);
    renderer.SetGammaCorrectionEnabled(true);
    Renderer::Material3D whiteMaterial;
    whiteMaterial.albedo = Renderer::Color::White;
    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawTriangle(a, b, c, Math::Matrix4x4::Identity(), camera, whiteMaterial);
    center = framebuffer->GetPixelColor(32, 32);
    assert(center.r > 0.5f && center.r < 0.99f);

    std::cout << "  ✓ Materials, fog and output transform passed!" << std::endl;
}


void TestMeshTangentsAndLOD() {
 std::cout << "[Test] Tangents and LOD..." << std::endl;
 Geometry::Mesh3D cube=Geometry::Mesh3D::CreateCube(2.0f);
 for(const auto& v:cube.vertices){assert(std::abs(v.tangent.Length()-1.0f)<1e-3f);assert(std::abs(v.bitangent.Length()-1.0f)<1e-3f);assert(std::abs(v.normal.Dot(v.tangent))<1e-3f);}
 cube.GenerateAutoLODs(20.0f,50.0f);assert(cube.GetLODCount()==2);assert(cube.SelectLOD(5.0f)==nullptr);assert(cube.SelectLOD(25.0f)!=nullptr);assert(cube.SelectLOD(60.0f)!=nullptr);
 std::cout << "  ✓ Tangents and LOD passed!" << std::endl;
}

void TestSkyGroundWithoutHaze() {
    Renderer::SkySettings sky;
    const auto below = Renderer::SampleSky(Math::Vector3(0.0f, -1.0f, 0.0f), sky);
    assert(std::abs(below.r - sky.horizonColor.r * 0.70f) < 0.0001f);
    assert(std::abs(below.g - sky.horizonColor.g * 0.70f) < 0.0001f);
    assert(std::abs(below.b - sky.horizonColor.b * 0.70f) < 0.0001f);
}

void TestSunDiscReadableOnMobile() {
    Renderer::SkySettings sky;
    sky.sunDirection = Math::Vector3(0.0f, 0.6f, -1.0f);
    Renderer::Camera3D camera;
    camera.position = Math::Vector3::Zero;
    camera.target = sky.sunDirection;
    camera.aspectRatio = 1.0f;
    camera.fov = 1.04719755f;
    Renderer::Framebuffer frame(256, 256, Renderer::Color::Black);
    Renderer::SkyRenderer renderer;
    renderer.Render(camera, frame, sky);
    const auto onDisc = frame.GetPixelColor(130, 128);
    const auto onLargerDisc = frame.GetPixelColor(134, 128);
    sky.enableSunDisc = false;
    renderer.Render(camera, frame, sky);
    const auto withoutDisc = frame.GetPixelColor(130, 128);
    const auto outsideOldDisc = frame.GetPixelColor(134, 128);
    assert(onDisc.r > withoutDisc.r + 0.15f);
    assert(onLargerDisc.r > outsideOldDisc.r + 0.15f);
}

void TestCollision3DAndPhysicsWorld() {
    std::cout << "[Test] 3D collisions and fixed-step physics..." << std::endl;

    const Collision::SphereCollider3D sphereA{{0.0f, 0.0f, 0.0f}, 1.0f};
    const Collision::SphereCollider3D sphereB{{1.5f, 0.0f, 0.0f}, 1.0f};
    const auto sphereContact = Collision::Collision3D::TestSphereVsSphere(sphereA, sphereB);
    assert(sphereContact.hasCollision);
    assert(std::abs(sphereContact.penetrationDepth - 0.5f) < 1e-5f);
    assert(sphereContact.normal == Math::Vector3::Right);

    const Collision::AABBCollider3D boxA{{0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
    const Collision::AABBCollider3D boxB{{1.5f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
    const auto boxContact = Collision::Collision3D::TestAABBVsAABB(boxA, boxB);
    assert(boxContact.hasCollision);
    assert(std::abs(boxContact.penetrationDepth - 0.5f) < 1e-5f);
    assert(boxContact.normal == Math::Vector3::Right);

    const auto sphereBoxContact = Collision::Collision3D::TestSphereVsAABB(
        Collision::SphereCollider3D{{1.4f, 0.0f, 0.0f}, 0.5f}, boxA);
    assert(sphereBoxContact.hasCollision);
    assert(sphereBoxContact.normal.x < 0.0f);
    assert(!Collision::Collision3D::TestAABBVsAABB(
        boxA, Collision::AABBCollider3D{{4.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}).hasCollision);

    Collision::RaycastHit3D hit;
    assert(Collision::Collision3D::RaycastSphere(
        Collision::Ray3D{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -2.0f}, 10.0f},
        Collision::SphereCollider3D{{0.0f, 0.0f, -5.0f}, 1.0f}, hit));
    assert(std::abs(hit.distance - 4.0f) < 1e-5f);
    assert(hit.normal == Math::Vector3::Forward);
    assert(Collision::Collision3D::RaycastAABB(
        Collision::Ray3D{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, 10.0f},
        Collision::AABBCollider3D{{0.0f, 0.0f, -5.0f}, {0.5f, 0.5f, 0.5f}}, hit));
    assert(std::abs(hit.distance - 4.5f) < 1e-5f);
    assert(!Collision::Collision3D::RaycastSphere(
        Collision::Ray3D{{0.0f, 0.0f, 0.0f}, Math::Vector3::Zero, 10.0f},
        sphereB, hit));
    assert(!hit.hit);

    Physics::PhysicsWorld3D world;
    world.SetFixedTimeStep(1.0f / 120.0f);
    world.SetMaxSubSteps(16);
    auto fallingBody = world.CreateBody();
    fallingBody->position = {0.0f, 2.0f, 0.0f};
    fallingBody->radius = 0.5f;
    for (int i = 0; i < 240; ++i) world.Step(1.0f / 60.0f);
    assert(std::abs(fallingBody->position.y - 0.5f) < 0.01f);
    assert(std::abs(fallingBody->velocity.y) < 0.01f);

    Physics::PhysicsWorld3D collisionWorld(Math::Vector3::Zero);
    collisionWorld.ClearGroundPlane();
    auto bodyA = collisionWorld.CreateBody();
    auto bodyB = collisionWorld.CreateBody();
    bodyA->position = {-0.49f, 0.0f, 0.0f};
    bodyB->position = {0.49f, 0.0f, 0.0f};
    bodyA->velocity = {1.0f, 0.0f, 0.0f};
    bodyB->velocity = {-1.0f, 0.0f, 0.0f};
    bodyA->restitution = 1.0f;
    bodyB->restitution = 1.0f;
    int collisionEvents = 0;
    collisionWorld.onCollision = [&](Physics::RigidBody3D&, Physics::RigidBody3D&,
                                     const Collision::CollisionManifold3D&) {
        ++collisionEvents;
    };
    collisionWorld.Step(1.0f / 60.0f);
    assert(collisionEvents > 0);
    assert(bodyA->velocity.x < 0.0f && bodyB->velocity.x > 0.0f);
    collisionWorld.RemoveBody(bodyB);
    assert(collisionWorld.GetBodies().size() == 1u);

    Physics::PhysicsWorld3D waterWorld(Math::Vector3::Zero);
    waterWorld.ClearGroundPlane();
    Physics::WaterSurface3D surface;
    surface.height = 0.0f;
    surface.density = 1.0f;
    surface.drag = 4.0f;
    surface.flow = {2.0f, 0.0f, 0.0f};
    surface.waveHeight = 0.05f;
    surface.waveSpeed = 1.0f;
    waterWorld.SetWater(surface);
    auto buoyantBody = waterWorld.CreateBody();
    buoyantBody->position = {0.0f, -0.25f, 0.0f};
    buoyantBody->radius = 0.5f;
    buoyantBody->SetMass(0.5f);
    buoyantBody->velocity = {0.0f, 0.0f, 0.0f};
    int waterEvents = 0;
    waterWorld.onWaterInteraction = [&](Physics::RigidBody3D&,
                                        const Physics::WaterInteraction3D& interaction) {
        if (interaction.entered) ++waterEvents;
    };
    for (int i = 0; i < 60; ++i) waterWorld.Step(1.0f / 60.0f);
    assert(waterEvents > 0);
    assert(buoyantBody->position.y >= -0.5f);
    assert(buoyantBody->velocity.x > 0.25f);

    std::cout << "  ✓ 3D collision queries and physics integration passed!" << std::endl;
}

void TestSoftwareRenderer3DShadows() {
    std::cout << "[Test] 3D software directional shadows..." << std::endl;

    constexpr int width = 128;
    constexpr int height = 128;
    auto framebuffer = std::make_shared<Renderer::Framebuffer>(
        width, height, Renderer::Color::Black);
    auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(width, height);
    Renderer::SoftwareRenderer3D renderer(framebuffer, depthBuffer);
    renderer.SetLightDirection({0.5f, -1.0f, 0.25f});

    Renderer::Camera3D camera;
    camera.position = {3.0f, 3.0f, 5.0f};
    camera.target = {0.0f, 0.0f, 0.0f};
    camera.aspectRatio = 1.0f;
    camera.fov = 1.04719755f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 100.0f;

    const auto cube = Geometry::Mesh3D::CreateCube(1.0f);
    const Math::Transform3D transform(
        {0.0f, 1.5f, 0.0f}, Math::Quaternion::Identity(), {1.0f, 1.0f, 1.0f});
    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawShadow(cube, transform.GetWorldMatrix(), camera, 0.0f, 0.7f);

    size_t shadowPixelCount = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (framebuffer->GetPixel(x, y) != Renderer::Color::Black.ToRGBA8()) {
                ++shadowPixelCount;
            }
        }
    }
    assert(shadowPixelCount > 0);

    std::cout << "  ✓ Directional shadows rasterize on the receiver plane!" << std::endl;
}

void TestOBJMaterialsAndBounds() {
    std::cout << "[Test] OBJ .mtl materials, vertex colors and Mesh3D bounds..." << std::endl;
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "sharp_obj_mtl_test";
    fs::create_directories(dir);

    // .mtl com duas cores e uma textura PNG válida.
    {
        std::ofstream mtl(dir / "test.mtl");
        mtl << "newmtl Vermelho\nKd 1.0 0.0 0.0\nKa 0.2 0.0 0.0\n"
            << "map_Kd tex.png\n"
            << "newmtl Azul\nKd 0.0 0.0 1.0\n";
    }
    if (!WriteTestPNG(dir / "tex.png", {255, 255, 255, 255}, 1, 1)) {
        throw std::runtime_error("Could not write OBJ material test PNG.");
    }
    {
        std::ofstream obj(dir / "test.obj");
        obj << "mtllib test.mtl\n"
            << "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\n"
            << "usemtl Vermelho\nf 1 2 3\n"
            << "usemtl Azul\nf 1 3 4\n";
    }
    const Loaders::OBJResult res = Loaders::LoadOBJ((dir / "test.obj").string());
    assert(res.success);
    assert(res.materials.size() == 2);
    assert(res.materials[0].name == "Vermelho");
    assert(std::abs(res.materials[0].diffuse[0] - 1.0f) < 1e-5f);
    assert(res.materials[0].hasDiffuseTexture);
    assert(res.diffuseTextureExists);
    assert(res.diffuseTexturePath.size() >= 7 &&
           res.diffuseTexturePath.compare(res.diffuseTexturePath.size() - 7, 7, "tex.png") == 0);
    // Cor difusa (Kd) aplicada na cor por vértice de cada face.
    // São 6 vértices: v1 e v3 aparecem nos dois materiais e a
    // deduplicação separa por material.
    assert(res.mesh.vertices.size() == 6);
    const auto red = Renderer::Color::FromRGBA8(res.mesh.vertices[0].color);
    assert(std::abs(red.r - 1.0f) < 1e-5f && std::abs(red.g) < 1e-5f);
    const auto blue = Renderer::Color::FromRGBA8(res.mesh.vertices[3].color);
    assert(std::abs(blue.b - 1.0f) < 1e-5f && std::abs(blue.r) < 1e-5f);

    // .mtl ausente: carrega mesmo assim, com aviso, sem cores.
    {
        std::ofstream obj(dir / "no_mtl.obj");
        obj << "mtllib falta.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl Nada\nf 1 2 3\n";
    }
    const Loaders::OBJResult noMtl = Loaders::LoadOBJ((dir / "no_mtl.obj").string());
    assert(noMtl.success);
    assert(noMtl.materials.empty());
    assert(!noMtl.materialWarning.empty());

    // Textura referenciada mas ausente: aviso, sem falhar.
    {
        std::ofstream mtl(dir / "missing_tex.mtl");
        mtl << "newmtl ComTextura\nKd 0.5 0.5 0.5\nmap_Kd falta.png\n";
        std::ofstream obj(dir / "missing_tex.obj");
        obj << "mtllib missing_tex.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl ComTextura\nf 1 2 3\n";
    }
    const Loaders::OBJResult noTex = Loaders::LoadOBJ((dir / "missing_tex.obj").string());
    assert(noTex.success);
    assert(!noTex.diffuseTextureExists);
    assert(!noTex.materialWarning.empty());

    // Bounds e escala para a altura-alvo (usados pela prévia/importação).
    const auto cube = Geometry::Mesh3D::CreateCube(2.0f);
    const auto cubeBounds = cube.ComputeBounds();
    assert(cubeBounds.valid);
    assert(std::abs(cubeBounds.min.x + 1.0f) < 1e-5f);
    assert(std::abs(cubeBounds.max.x - 1.0f) < 1e-5f);
    assert(std::abs(cubeBounds.largestExtent - 2.0f) < 1e-5f);
    assert(std::abs(Geometry::Mesh3D::ScaleToHeight(cubeBounds, 2.0f) - 1.0f) < 1e-5f);
    assert(std::abs(Geometry::Mesh3D::ScaleToHeight(cubeBounds, 4.0f) - 2.0f) < 1e-5f);
    Geometry::Mesh3D tall(
        {Geometry::Vertex3D({-1.0f, 0.0f, -1.0f}), Geometry::Vertex3D({1.0f, 0.0f, 1.0f}),
         Geometry::Vertex3D({0.0f, 4.0f, 0.0f})},
        {0, 1, 2});
    const auto tallBounds = tall.ComputeBounds();
    assert(std::abs(tallBounds.extent.y - 4.0f) < 1e-5f);
    assert(std::abs(Geometry::Mesh3D::ScaleToHeight(tallBounds, 2.0f) - 0.5f) < 1e-5f);
    assert(std::abs(Geometry::Mesh3D::ScaleToHeight(Geometry::Mesh3D::Bounds{}, 2.0f) - 1.0f) < 1e-5f);

    fs::remove_all(dir);
    std::cout << "  ✓ OBJ materials and bounds tests passed!" << std::endl;
}

void TestOBJPBRTextures() {
    std::cout << "[Test] OBJ MTL PBR maps, relative paths and UV coordinates..." << std::endl;
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "sharp_obj_pbr_textures_test";
    fs::create_directories(dir / "materials");
    fs::create_directories(dir / "textures");

    if (!WriteTestPNG(dir / "textures" / "albedo map.png",
                      {255, 0, 0, 255, 0, 255, 0, 255,
                       0, 0, 255, 255, 255, 255, 255, 255}, 2, 2) ||
        !WriteTestJPG(dir / "textures" / "metallic.jpg",
                      {64, 64, 64}, 1, 1) ||
        !WriteTestPNG(dir / "textures" / "roughness.png",
                      {204, 204, 204, 255}, 1, 1)) {
        throw std::runtime_error("Could not write OBJ PBR map test images.");
    }

    {
        std::ofstream mtl(dir / "materials" / "surface library.mtl");
        mtl << "newmtl PaintedSurface\n"
            << "Kd 0.8 0.7 0.6\nPm 0.75\nPr 0.4\n"
            << "map_Kd -s 1 1 1 \"../textures/albedo map.png\"\n"
            << "map_Pm \"../textures/metallic.jpg\"\n"
            << "map_Pr \"../textures/roughness.png\"\n"
            << "newmtl PlainSurface\nKd 0.2 0.3 0.4\n";
    }
    {
        std::ofstream obj(dir / "textured.obj");
        obj << "mtllib \"materials/surface library.mtl\"\n"
            << "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
            << "v 2 0 0\nv 3 0 0\nv 2 1 0\n"
            << "vt 0 0\nvt 1 0\nvt 0 1\n"
            << "vt 0.25 0.25\nvt 0.75 0.25\nvt 0.25 0.75\n"
            << "g combined\nusemtl PaintedSurface\nf 1/1 2/2 3/3\n"
            << "usemtl PlainSurface\nf 4/4 5/5 6/6\n";
    }

    const Loaders::OBJResult result = Loaders::LoadOBJ((dir / "textured.obj").string());
    assert(result.success);
    assert(result.materials.size() == 2);
    const auto& painted = result.materials[0];
    assert(painted.hasDiffuseTexture && painted.diffuseTexture &&
           painted.diffuseTexture->IsValid());
    assert(painted.hasMetallicTexture && painted.metallicTexture &&
           painted.metallicTexture->IsValid());
    assert(painted.hasRoughnessTexture && painted.roughnessTexture &&
           painted.roughnessTexture->IsValid());
    assert(painted.diffuseTexture->GetWidth() == 2);
    assert(std::abs(painted.metallicTexture->GetPixelColor(0, 0).r - 64.0f / 255.0f) < 0.08f);
    assert(std::abs(painted.roughnessTexture->GetPixelColor(0, 0).r - 0.8f) < 0.01f);
    assert(std::abs(painted.metallic - 0.75f) < 1e-5f);
    assert(std::abs(painted.roughness - 0.4f) < 1e-5f);
    assert(result.diffuseTextureExists);
    assert(result.diffuseTexturePath.find("textures/albedo map.png") != std::string::npos);
    assert(result.parts.size() == 1);
    assert(result.materialRanges.size() == 2);
    assert(result.materialRanges[0].materialIndex == 0);
    assert(result.materialRanges[1].materialIndex == 1);
    assert(result.materialRanges[0].indexCount == 3);
    assert(result.materialRanges[1].indexCount == 3);
    assert(result.mesh.vertices.size() == 6);
    assert(result.mesh.vertices[1].uv == Math::Vector2(1.0f, 0.0f));
    assert(result.mesh.vertices[3].uv == Math::Vector2(0.25f, 0.25f));

    auto framebuffer = std::make_shared<Renderer::Framebuffer>(
        64, 64, Renderer::Color::Black);
    auto depthBuffer = std::make_shared<Renderer::DepthBuffer>(64, 64);
    Renderer::SoftwareRenderer3D renderer(framebuffer, depthBuffer);
    renderer.SetCullMode(Renderer::CullMode::None);
    renderer.SetAmbientIntensity(1.0f);
    renderer.SetDiffuseStrength(0.0f);
    renderer.SetToneMappingEnabled(false);
    renderer.SetGammaCorrectionEnabled(false);
    Renderer::Camera3D camera;
    camera.position = {0.0f, 0.0f, 3.0f};
    camera.target = Math::Vector3::Zero;
    camera.aspectRatio = 1.0f;
    camera.farPlane = 10.0f;
    Geometry::Mesh3D triangle(
        {Geometry::Vertex3D({-1.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f},
                            {0.0f, 0.0f}),
         Geometry::Vertex3D({1.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f},
                            {0.0f, 0.0f}),
         Geometry::Vertex3D({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f},
                            {0.0f, 0.0f})},
        {0, 1, 2});
    Renderer::Material3D renderMaterial;
    renderMaterial.albedoMap = painted.diffuseTexture;
    renderMaterial.metallic = painted.metallic;
    renderMaterial.metallicMap = painted.metallicTexture;
    renderMaterial.roughness = painted.roughness;
    renderMaterial.roughnessMap = painted.roughnessTexture;
    renderer.Clear(Renderer::Color::Black, 1.0f);
    renderer.DrawMesh(triangle, Math::Matrix4x4::Identity(), camera, renderMaterial);
    const Renderer::Color renderedCenter = framebuffer->GetPixelColor(32, 32);
    assert(renderedCenter.b > renderedCenter.r + 0.1f);

    fs::remove_all(dir);
    std::cout << "  ✓ OBJ PBR map tests passed!" << std::endl;
}

void TestOBJParts() {
    std::cout << "[Test] OBJ groups/materials split into mesh parts..." << std::endl;
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "sharp_obj_parts_test";
    fs::create_directories(dir);

    // .obj com objeto, grupos e um grupo com nome de esqueleto.
    // Cada parte vira um trecho contíguo do buffer de índices.
    {
        std::ofstream obj(dir / "modelo.obj");
        obj << "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nv 1 1 0\nv 1 0 1\n"
            << "o Corpo\n"
            << "f 1 2 3\nf 1 3 4\n"
            << "g Braco\n"
            << "f 1 2 5\n"
            << "g Armature\n"
            << "f 2 5 6\n";
    }
    const Loaders::OBJResult res = Loaders::LoadOBJ((dir / "modelo.obj").string());
    assert(res.success);
    assert(res.parts.size() == 3);
    assert(res.parts[0].name == "Corpo");
    assert(res.parts[0].indexStart == 0);
    assert(res.parts[0].indexCount == 6);   // 2 triângulos
    assert(res.parts[1].name == "Braco");
    assert(res.parts[1].indexStart == 6);
    assert(res.parts[1].indexCount == 3);   // 1 triângulo
    assert(res.parts[2].name == "Armature");
    assert(res.parts[2].indexStart == 9);
    assert(res.parts[2].indexCount == 3);
    // As partes cobrem o buffer inteiro, sem buraco e sem sobreposição.
    assert(res.mesh.indices.size() == 12);
    assert(res.mesh.parts.size() == res.parts.size());
    for (size_t i = 0; i < res.parts.size(); ++i) {
        assert(res.mesh.parts[i].name == res.parts[i].name);
        assert(res.mesh.parts[i].indexStart == res.parts[i].indexStart);
        assert(res.mesh.parts[i].indexCount == res.parts[i].indexCount);
    }

    // Sem grupos nem objetos: as faces são separadas pelo material.
    {
        std::ofstream mtl(dir / "cores.mtl");
        mtl << "newmtl Vermelho\nKd 1.0 0.0 0.0\n"
            << "newmtl Azul\nKd 0.0 0.0 1.0\n";
        std::ofstream obj(dir / "cores.obj");
        obj << "mtllib cores.mtl\n"
            << "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\n"
            << "usemtl Vermelho\nf 1 2 3\n"
            << "usemtl Azul\nf 1 3 4\n";
    }
    const Loaders::OBJResult byMaterial = Loaders::LoadOBJ((dir / "cores.obj").string());
    assert(byMaterial.success);
    assert(byMaterial.parts.size() == 2);
    assert(byMaterial.parts[0].name == "Vermelho");
    assert(byMaterial.parts[1].name == "Azul");
    assert(byMaterial.parts[0].indexCount == 3);
    assert(byMaterial.parts[1].indexCount == 3);

    // Sem grupo, objeto ou material: uma única parte.
    {
        std::ofstream obj(dir / "simples.obj");
        obj << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    }
    const Loaders::OBJResult single = Loaders::LoadOBJ((dir / "simples.obj").string());
    assert(single.success);
    assert(single.parts.size() == 1);
    assert(single.parts[0].name == "Modelo");
    assert(single.parts[0].indexStart == 0);
    assert(single.parts[0].indexCount == 3);

    // STL: sem grupos, uma única parte com o nome do arquivo.
    {
        std::ofstream stl(dir / "peca.stl");
        stl << "solid peca\n"
            << "  facet normal 0 0 1\n"
            << "    outer loop\n"
            << "      vertex 0 0 0\n"
            << "      vertex 1 0 0\n"
            << "      vertex 0 1 0\n"
            << "    endloop\n"
            << "  endfacet\n"
            << "endsolid peca\n";
    }
    const Loaders::OBJResult stlRes = Loaders::LoadSTL((dir / "peca.stl").string());
    assert(stlRes.success);
    assert(stlRes.parts.size() == 1);
    assert(stlRes.parts[0].name == "peca");
    assert(stlRes.parts[0].indexCount == 3);

    fs::remove_all(dir);
    std::cout << "  ✓ OBJ parts tests passed!" << std::endl;
}

void TestGLTFAndGLBLoading() {
    std::cout << "[Test] glTF JSON and GLB model loading..." << std::endl;
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "sharp_gltf_loader_test";
    fs::create_directories(dir);

    std::vector<std::uint8_t> binary;
    const auto appendFloat = [&binary](float value) {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(&value);
        binary.insert(binary.end(), bytes, bytes + sizeof(value));
    };
    for (float value : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}) {
        appendFloat(value);
    }
    for (std::uint16_t value : {0, 1, 2}) {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(&value);
        binary.insert(binary.end(), bytes, bytes + sizeof(value));
    }
    {
        std::ofstream file(dir / "triangle.bin", std::ios::binary);
        file.write(reinterpret_cast<const char*>(binary.data()),
                   static_cast<std::streamsize>(binary.size()));
    }

    const auto makeJson = [](bool includeUri) {
        std::string json =
            R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
            R"("nodes":[{"mesh":0,"translation":[2,0,0]}],)"
            R"("meshes":[{"name":"Triangle","primitives":[{"attributes":{"POSITION":0},)"
            R"("indices":1,"material":0}]}],)"
            R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1]}}],)"
            R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
            R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],)"
            R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},)"
            R"({"buffer":0,"byteOffset":36,"byteLength":6}],)";
        json += includeUri
            ? R"("buffers":[{"uri":"triangle.bin","byteLength":42}]})"
            : R"("buffers":[{"byteLength":42}]})";
        return json;
    };
    {
        std::ofstream file(dir / "triangle.gltf");
        file << makeJson(true);
    }
    const Loaders::OBJResult gltf = Loaders::Load3DModel((dir / "triangle.gltf").string());
    assert(gltf.success);
    assert(gltf.mesh.vertices.size() == 3);
    assert(gltf.mesh.indices == std::vector<std::uint32_t>({0, 1, 2}));
    assert(gltf.parts.size() == 1 && gltf.parts[0].name == "Triangle");
    assert(std::abs(gltf.mesh.vertices[0].position.x - 2.0f) < 1e-5f);
    const auto tint = Renderer::Color::FromRGBA8(gltf.mesh.vertices[0].color);
    assert(std::abs(tint.r - 0.5f) < 0.01f);
    assert(std::abs(tint.g - 0.25f) < 0.01f);

    std::string json = makeJson(false);
    while (json.size() % 4 != 0) json.push_back(' ');
    std::vector<std::uint8_t> glb;
    const auto appendU32 = [&glb](std::uint32_t value) {
        glb.push_back(static_cast<std::uint8_t>(value & 0xff));
        glb.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
        glb.push_back(static_cast<std::uint8_t>((value >> 16) & 0xff));
        glb.push_back(static_cast<std::uint8_t>((value >> 24) & 0xff));
    };
    const std::size_t paddedBinarySize = (binary.size() + 3) & ~std::size_t(3);
    appendU32(0x46546c67);
    appendU32(2);
    appendU32(static_cast<std::uint32_t>(12 + 8 + json.size() +
                                         8 + paddedBinarySize));
    appendU32(static_cast<std::uint32_t>(json.size()));
    appendU32(0x4e4f534a);
    glb.insert(glb.end(), json.begin(), json.end());
    appendU32(static_cast<std::uint32_t>(paddedBinarySize));
    appendU32(0x004e4942);
    glb.insert(glb.end(), binary.begin(), binary.end());
    glb.resize(glb.size() + paddedBinarySize - binary.size(), 0);
    {
        std::ofstream file(dir / "triangle.glb", std::ios::binary);
        file.write(reinterpret_cast<const char*>(glb.data()),
                   static_cast<std::streamsize>(glb.size()));
    }
    const Loaders::OBJResult binaryGltf = Loaders::Load3DModel((dir / "triangle.glb").string());
    assert(binaryGltf.success);
    assert(binaryGltf.mesh.vertices.size() == 3);
    assert(std::abs(binaryGltf.mesh.vertices[1].position.x - 3.0f) < 1e-5f);
    assert(binaryGltf.mesh.parts.size() == 1);

    {
        std::ofstream invalid(dir / "invalid.glb", std::ios::binary);
        invalid << "not a glb";
    }
    assert(!Loaders::Load3DModel((dir / "invalid.glb").string()).success);
    fs::remove_all(dir);
    std::cout << "  ✓ glTF and GLB loading tests passed!" << std::endl;
}

void TestWaterBuoyancyAndImpact() {
    std::cout << "[Test] Water buoyancy by density + impact events..." << std::endl;

    auto makeWorld = []() {
        Physics::PhysicsWorld3D world;
        world.SetFixedTimeStep(1.0f / 120.0f);
        world.SetGroundPlane(-10.0f);
        Physics::WaterSurface3D surface;
        surface.height = 0.0f;
        surface.density = 1.0f;
        surface.drag = 2.5f;
        surface.waveHeight = 0.0f;
        surface.waveSpeed = 0.0f;
        world.SetWater(surface);
        return world;
    };

    // Leve (densidade 0.5): cai de 3 m, entra na água com impacto e
    // para flutuando com o centro perto da superfície (metade fora).
    {
        auto world = makeWorld();
        auto body = world.CreateBody();
        body->position = {0.0f, 3.0f, 0.0f};
        body->radius = 0.5f;
        body->SetMass(0.5f);
        body->density = 0.5f;
        int entered = 0;
        float impact = 0.0f;
        world.onWaterInteraction = [&](Physics::RigidBody3D&,
                                       const Physics::WaterInteraction3D& in) {
            if (in.entered) {
                ++entered;
                impact = in.impactSpeed;
            }
        };
        for (int i = 0; i < 600; ++i) world.Step(1.0f / 60.0f);
        // >= 1: o corpo pode sair da água e entrar de novo enquanto
        // balança antes de assentar (o impacto é o da primeira entrada).
        assert(entered >= 1);
        assert(impact > 1.0f); // de 3 m: ~7.7 m/s na entrada
        assert(body->position.y > -0.3f && body->position.y < 0.3f);
        assert(std::abs(body->velocity.y) < 0.5f);
    }

    // Neutro (densidade 1.0): afunda até parar totalmente submerso
    // (o arrasto mata o embalo da queda a ~3 m de profundidade) e
    // fica parado ali — nem volta à superfície, nem vai ao chão.
    {
        auto world = makeWorld();
        auto body = world.CreateBody();
        body->position = {0.0f, 3.0f, 0.0f};
        body->radius = 0.5f;
        body->SetMass(1.0f);
        body->density = 1.0f;
        for (int i = 0; i < 600; ++i) world.Step(1.0f / 60.0f);
        assert(body->position.y <= -0.5f && body->position.y > -9.0f);
        assert(std::abs(body->velocity.y) < 0.5f);
    }

    // Pesado (densidade 1.5): afunda até o chão, sem parar na superfície.
    {
        auto world = makeWorld();
        auto body = world.CreateBody();
        body->position = {0.0f, 3.0f, 0.0f};
        body->radius = 0.5f;
        body->SetMass(1.5f);
        body->density = 1.5f;
        for (int i = 0; i < 600; ++i) world.Step(1.0f / 60.0f);
        assert(body->position.y < -1.0f);
    }

    // Avanco horizontal tambem abre a agua: corpo voando para a
    // frente rente a superficie reporta impacto mesmo caindo pouco.
    {
        auto world = makeWorld();
        auto body = world.CreateBody();
        body->position = {0.0f, 0.4f, 0.0f};
        body->radius = 0.5f;
        body->SetMass(1.0f);
        body->density = 0.8f;
        body->velocity = {10.0f, 0.0f, 0.0f};
        float impact = 0.0f;
        float horizontal = 0.0f;
        world.onWaterInteraction = [&](Physics::RigidBody3D&,
                                       const Physics::WaterInteraction3D& in) {
            if (in.entered && impact == 0.0f) {
                impact = in.impactSpeed;
                horizontal = in.horizontalSpeed;
            }
        };
        for (int i = 0; i < 120; ++i) world.Step(1.0f / 60.0f);
        assert(horizontal > 5.0f);
        assert(impact > 3.0f); // 0,65 x avanco, mesmo sem queda alta
    }

    // Slam: queda de 8 m nao atravessa a agua ate o fundo -- o
    // arrasto quadratico + empuxo matam o embalo em poucos metros
    // e o corpo leve volta a boiar sem quicar para fora.
    {
        auto world = makeWorld();
        auto body = world.CreateBody();
        body->position = {0.0f, 8.0f, 0.0f};
        body->radius = 0.5f;
        body->SetMass(0.6f);
        body->density = 0.6f;
        float minY = 8.0f;
        float maxYAfterEntry = -100.0f;
        bool entered = false;
        world.onWaterInteraction = [&](Physics::RigidBody3D&,
                                       const Physics::WaterInteraction3D& in) {
            if (in.entered) entered = true;
        };
        for (int i = 0; i < 600; ++i) {
            world.Step(1.0f / 60.0f);
            minY = std::min(minY, body->position.y);
            if (entered) maxYAfterEntry = std::max(maxYAfterEntry, body->position.y);
        }
        assert(entered);
        assert(minY > -4.5f);
        assert(maxYAfterEntry < 1.0f); // nao quica de volta ao ar
        assert(body->position.y > -0.4f && body->position.y < 0.4f);
    }

    std::cout << "  ✓ Water buoyancy by density + impact events passed!" << std::endl;
}

void TestSoftwareWaterRipples() {
    std::cout << "[Test] Software water impact ripples..." << std::endl;

    constexpr int width = 128;
    constexpr int height = 128;
    auto renderBrightness = [width, height](bool withRipple, float time) {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(width, height);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        if (withRipple) renderer.AddWaterRipple({0.0f, 0.0f, 0.0f}, 1.5f, 1.0f);
        Renderer::Camera3D camera;
        camera.position = {0.0f, 6.0f, 8.0f};
        camera.target = {0.0f, 0.0f, 0.0f};
        camera.aspectRatio = 1.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;
        renderer.Clear(Renderer::Color::Black, 1.0f);
        renderer.DrawWater({0.0f, 0.0f, 0.0f}, 10.0f, 10.0f,
                           Renderer::Color(0.10f, 0.58f, 0.62f, 0.8f),
                           0.9f, 0.3f, time, camera);
        double sum = 0.0;
        double centerSum = 0.0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const Renderer::Color px = fb->GetPixelColor(x, y);
                sum += px.r + px.g + px.b;
                // Regiao central (perto do impacto): o splash novo e
                // LOCALIZADO — a espuma fica em volta do ponto de
                // impacto, nao num anel que cobre o plano todo como
                // o antigo. O ganho de brilho se mede aqui, nao no
                // total da tela.
                if (x >= 24 && x < 104 && y >= 24 && y < 104) {
                    centerSum += px.r + px.g + px.b;
                }
            }
        }
        return std::make_tuple(sum, centerSum, renderer.GetWaterRippleCount(time));
    };

    // Limite de 8 impactos: 10 adicionados, no máximo 8 vivos.
    {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(width, height);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        for (int i = 0; i < 10; ++i) {
            renderer.AddWaterRipple({static_cast<float>(i), 0.0f, 0.0f},
                                    1.0f, 1.0f);
        }
        assert(renderer.GetWaterRippleCount(1.2f) == 8);
        assert(renderer.GetWaterRippleCount(6.0f) == 0); // expirou (> 4.5 s)
        renderer.ClearWaterRipples();
        assert(renderer.GetWaterRippleCount(1.2f) == 0);
    }

    // O splash jovem clareia a água (espuma) perto do impacto em
    // relação a sem impacto, e depois de expirar a água volta a ser
    // a mesma de antes.
    // Medido com 1 s de idade (frente a ~2.4 m): a espuma ja cobre
    // um anel grande e o ganho de brilho e claro. Com 0.3 s o splash
    // ainda e pequeno demais para um limiar global.
    const auto plain = renderBrightness(false, 2.0f);
    const auto rippled = renderBrightness(true, 2.0f);
    assert(std::get<2>(rippled) == 1);
    assert(std::get<1>(rippled) > std::get<1>(plain) * 1.03);
    const auto expired = renderBrightness(true, 6.0f);
    assert(std::get<2>(expired) == 0);
    // Mesmo instante, sem ripple vivo: a água é idêntica à sem impacto.
    const auto plain6 = renderBrightness(false, 6.0f);
    assert(std::abs(std::get<0>(expired) - std::get<0>(plain6)) < std::get<0>(plain6) * 0.001);

    std::cout << "  ✓ Software water impact ripples passed!" << std::endl;
}

void TestWaterImpactSplashShape() {
    std::cout << "[Test] Water impact splash shape (displacement + noisy foam)..." << std::endl;

    auto makeRenderer = []() {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            128, 128, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(128, 128);
        auto renderer = std::make_shared<Renderer::SoftwareRenderer3D>(fb, db);
        renderer->AddWaterRipple({0.0f, 0.0f, 0.0f}, 1.5f, 1.0f);
        return renderer;
    };

    // Sem impacto: deslocamento e espuma sao zero.
    {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            128, 128, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(128, 128);
        Renderer::SoftwareRenderer3D plain(fb, db);
        assert(plain.RippleDisplacement(0.0f, 0.0f, 1.3f) == 0.0f);
        assert(plain.RippleFoam(0.0f, 0.0f, 1.3f) == 0.0f);
    }

    // Coroa em anel: logo apos o impacto (idade 0.3 s) a agua
    // LEVANTA ao redor do corpo (raio padrao 0.4 -> anel a ~0.5 m),
    // mais alto que o centro (cavidade) — nao e so clareamento nem
    // um calombo no meio.
    {
        auto r = makeRenderer();
        const float crown = r->RippleDisplacement(0.51f, 0.0f, 1.3f);
        const float center = r->RippleDisplacement(0.0f, 0.0f, 1.3f);
        assert(crown > 0.15f);
        assert(crown > center + 0.1f);
        // ... e vira espuma no anel.
        assert(r->RippleFoam(0.51f, 0.0f, 1.3f) > 0.05f);
    }

    // Frente em expansao: com idade 1.0 s a frente esta a ~2.4 m do
    // centro, levantada; 2 m alem dela nao ha mais nada.
    {
        auto r = makeRenderer();
        const float front = r->RippleDisplacement(2.4f, 0.0f, 2.0f);
        assert(front > 0.15f);
        assert(r->RippleDisplacement(4.4f, 0.0f, 2.0f) < 0.01f);
    }

    // O anel NAO e um circulo perfeito: a espuma varia com o angulo
    // (ruido angular) ao longo da mesma frente.
    {
        auto r = makeRenderer();
        float minFoam = 10.0f;
        float maxFoam = 0.0f;
        for (int k = 0; k < 8; ++k) {
            const float ang = static_cast<float>(k) * 0.78539816f;
            const float foam = r->RippleFoam(2.4f * std::cos(ang),
                                             2.4f * std::sin(ang), 2.0f);
            minFoam = std::min(minFoam, foam);
            maxFoam = std::max(maxFoam, foam);
        }
        assert(maxFoam > 0.05f);
        assert(maxFoam - minFoam > 0.03f);
    }

    // Churn persistente: 1,5 s depois do impacto ainda ha espuma
    // densa no centro (a agua fervendo onde o corpo entrou), nao
    // so o anel da frente.
    {
        auto r = makeRenderer();
        assert(r->RippleFoam(0.0f, 0.0f, 2.5f) > 0.03f);
    }

    // A espuma se desfaz: perto do fim da vida (idade 4.4 s) quase
    // nao resta nada, sem precisar de fade uniforme.
    {
        auto r = makeRenderer();
        const float young = r->RippleFoam(0.0f, 0.0f, 1.3f);
        const float old = r->RippleFoam(0.0f, 0.0f, 5.4f);
        assert(old < 0.02f);
        assert(old < young * 0.2f);
        assert(r->RippleDisplacement(0.0f, 0.0f, 6.0f) == 0.0f); // idade 5.0 s > 4.5 s: expirado
    }

    std::cout << "  ✓ Water impact splash shape passed!" << std::endl;
}

void TestSoftwareWaterColorFollowsInspector() {
    std::cout << "[Test] Software water color follows inspector (shallow/deep) + tinted foam..." << std::endl;

    constexpr int width = 128;
    constexpr int height = 128;
    struct WaterMean {
        double r = 0.0, g = 0.0, b = 0.0;
        double brightR = 0.0, brightG = 0.0, brightB = 0.0;
        double brightness = 0.0;
        int count = 0;
    };
    // Renderiza a agua com um esquema de cores e devolve a media RGB
    // dos pixels de agua e a media dos 25% mais claros (onde esta a
    // espuma). A agua tem que seguir a cor escolhida: verde tem que
    // ser verde, vermelha tem que ser vermelha — nao azul fixo.
    auto renderMean = [width, height](const Renderer::Color& shallow,
                                      const Renderer::Color& deep,
                                      float foamIntensity, float time) {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(width, height);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        Renderer::Camera3D camera;
        camera.position = {0.0f, 6.0f, 8.0f};
        camera.target = {0.0f, 0.0f, 0.0f};
        camera.aspectRatio = 1.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;
        renderer.Clear(Renderer::Color::Black, 1.0f);
        renderer.DrawWater({0.0f, 0.0f, 0.0f}, 10.0f, 10.0f, shallow, deep,
                           0.9f, 0.3f, 0.8f, 0.55f, 1.6f,
                           Math::Vector3::Zero, foamIntensity, time, camera);
        std::vector<std::array<double, 3>> pixels;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const Renderer::Color px = fb->GetPixelColor(x, y);
                const double sum = px.r + px.g + px.b;
                if (sum > 0.02) pixels.push_back({px.r, px.g, px.b});
            }
        }
        WaterMean mean;
        mean.count = static_cast<int>(pixels.size());
        assert(mean.count > 500);  // a agua cobre boa parte da tela
        for (const auto& px : pixels) {
            mean.r += px[0];
            mean.g += px[1];
            mean.b += px[2];
        }
        mean.r /= pixels.size();
        mean.g /= pixels.size();
        mean.b /= pixels.size();
        mean.brightness = mean.r + mean.g + mean.b;
        std::sort(pixels.begin(), pixels.end(),
                  [](const std::array<double, 3>& a, const std::array<double, 3>& b) {
                      return (a[0] + a[1] + a[2]) > (b[0] + b[1] + b[2]);
                  });
        const size_t brightCount = std::max<size_t>(1, pixels.size() / 4);
        for (size_t i = 0; i < brightCount; ++i) {
            mean.brightR += pixels[i][0];
            mean.brightG += pixels[i][1];
            mean.brightB += pixels[i][2];
        }
        mean.brightR /= brightCount;
        mean.brightG /= brightCount;
        mean.brightB /= brightCount;
        return mean;
    };

    const Renderer::Color tealShallow(0.14f, 0.77f, 0.73f, 0.38f);
    const Renderer::Color tealDeep(0.015f, 0.09f, 0.24f, 0.78f);
    const Renderer::Color greenShallow(0.10f, 0.85f, 0.25f, 0.38f);
    const Renderer::Color greenDeep(0.045f, 0.38f, 0.11f, 0.78f);
    const Renderer::Color redShallow(0.85f, 0.15f, 0.12f, 0.38f);
    const Renderer::Color redDeep(0.38f, 0.07f, 0.05f, 0.78f);

    const WaterMean teal = renderMean(tealShallow, tealDeep, 1.0f, 2.0f);
    assert(teal.b > teal.r * 1.2);  // azul domina o vermelho
    assert(teal.g > teal.r);        // verde-azulado, nao azul puro
    const WaterMean green = renderMean(greenShallow, greenDeep, 1.0f, 2.0f);
    assert(green.g > green.b);      // verde domina o azul
    assert(green.g > green.r);
    assert(green.g > teal.g);       // a troca de cor aparece de verdade
    const WaterMean red = renderMean(redShallow, redDeep, 1.0f, 2.0f);
    assert(red.r > red.g);
    assert(red.r > red.b);

    // Espuma tingida com a cor da agua: com espuma forte, os pixels
    // mais claros da agua verde continuam verdes (nao brancos/azuis).
    const WaterMean greenFoamy = renderMean(greenShallow, greenDeep, 2.0f, 2.0f);
    assert(greenFoamy.brightG > greenFoamy.brightB);
    assert(greenFoamy.brightG > greenFoamy.brightR);
    // E a espuma clareia a agua em vez de some-la.
    const WaterMean greenCalm = renderMean(greenShallow, greenDeep, 0.0f, 2.0f);
    assert(greenFoamy.brightness > greenCalm.brightness * 1.02);

    // A sobrecarga antiga (uma cor so) tambem segue a cor escolhida.
    {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(width, height);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        Renderer::Camera3D camera;
        camera.position = {0.0f, 6.0f, 8.0f};
        camera.target = {0.0f, 0.0f, 0.0f};
        camera.aspectRatio = 1.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;
        renderer.Clear(Renderer::Color::Black, 1.0f);
        renderer.DrawWater({0.0f, 0.0f, 0.0f}, 10.0f, 10.0f,
                           Renderer::Color(0.10f, 0.85f, 0.25f, 0.8f),
                           0.9f, 0.3f, 2.0f, camera);
        double r = 0.0, g = 0.0, b = 0.0;
        int count = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const Renderer::Color px = fb->GetPixelColor(x, y);
                if (px.r + px.g + px.b > 0.02) {
                    r += px.r;
                    g += px.g;
                    b += px.b;
                    ++count;
                }
            }
        }
        assert(count > 500);
        assert(g / count > b / count);
        assert(g / count > r / count);
    }

    std::cout << "  ✓ Software water color follows inspector passed!" << std::endl;
}

void TestSoftwareWaterSizeFollowsWidthLength() {
    std::cout << "[Test] Software water size follows width/length..." << std::endl;

    // Câmera do editor (baixa, rasante, como no celular do Theo).
    auto countWaterPixels = [](float width, float length) {
        constexpr int fbWidth = 256;
        constexpr int fbHeight = 192;
        auto fb = std::make_shared<Renderer::Framebuffer>(
            fbWidth, fbHeight, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(fbWidth, fbHeight);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        Renderer::Camera3D camera;
        camera.position = {0.0f, 2.4f, 7.0f};
        camera.target = {0.0f, 0.0f, 0.0f};
        camera.aspectRatio = static_cast<float>(fbWidth) / static_cast<float>(fbHeight);
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;
        renderer.Clear(Renderer::Color::Black, 1.0f);
        renderer.DrawWater({0.0f, 0.0f, 0.0f}, width, length,
                           Renderer::Color(0.14f, 0.77f, 0.73f, 0.38f),
                           Renderer::Color(0.015f, 0.09f, 0.24f, 0.78f),
                           0.9f, 0.3f, 0.8f, 0.55f, 1.6f,
                           Math::Vector3::Zero, 1.0f, 2.0f, camera);
        int count = 0;
        for (int y = 0; y < fbHeight; ++y) {
            for (int x = 0; x < fbWidth; ++x) {
                const Renderer::Color px = fb->GetPixelColor(x, y);
                if (px.r + px.g + px.b > 0.02) ++count;
            }
        }
        return count;
    };

    const int tiny = countWaterPixels(5.0f, 5.0f);
    const int normal = countWaterPixels(20.0f, 20.0f);
    const int huge = countWaterPixels(100.0f, 100.0f);
    const int wide = countWaterPixels(60.0f, 20.0f);
    const int longWater = countWaterPixels(20.0f, 60.0f);
    assert(tiny > 100);
    assert(tiny * 2 < normal);       // água pequena cobre bem menos tela
    assert(huge > normal);           // água gigante cobre mais tela
    assert(wide > normal);           // mais larga cobre mais tela
    assert(longWater > normal);      // mais comprida cobre mais tela

    std::cout << "  ✓ Software water size follows width/length passed!" << std::endl;
}

void TestPointLightHelpers() {
    std::cout << "[Test] Point light attenuation + cone factor..." << std::endl;

    // Atenuação: 1 na lâmpada, 0 no alcance, suave no meio.
    assert(std::abs(Renderer::PointLightAttenuation(0.0f, 8.0f) - 1.0f) < 0.001f);
    assert(std::abs(Renderer::PointLightAttenuation(8.0f, 8.0f)) < 0.001f);
    assert(std::abs(Renderer::PointLightAttenuation(9.0f, 8.0f)) < 0.001f);
    assert(std::abs(Renderer::PointLightAttenuation(4.0f, 8.0f) - 0.25f) < 0.001f);
    assert(std::abs(Renderer::PointLightAttenuation(2.0f, 8.0f) - 0.7119f) < 0.001f);
    assert(std::abs(Renderer::PointLightAttenuation(0.0f, 0.0f) - 1.0f) < 0.001f);

    // Cone: ponto sempre ilumina; spot só dentro do cone.
    const Math::Vector3 down(0.0f, -1.0f, 0.0f);
    const float cos45 = std::cos(45.0f * 0.01745329252f);
    assert(Renderer::PointLightConeFactor(Math::Vector3(0.0f, 1.0f, 0.0f), down,
                                          Renderer::kPointLightNoCone) == 1.0f);
    assert(Renderer::PointLightConeFactor(Math::Vector3(0.0f, 1.0f, 0.0f), down, cos45) == 1.0f);
    assert(Renderer::PointLightConeFactor(Math::Vector3(1.0f, 0.0f, 0.0f), down, cos45) == 0.0f);
    assert(Renderer::PointLightConeFactor(Math::Vector3(0.0f, -1.0f, 0.0f), down, cos45) == 0.0f);
    // Na borda do cone o fator fica entre 0 e 1 (borda suave): luz a
    // 40° do eixo, dentro do cone de 45° mas fora do núcleo.
    const float edge = Renderer::PointLightConeFactor(
        Math::Vector3(0.6428f, 0.7660f, 0.0f), down, cos45);
    assert(edge > 0.0f && edge < 1.0f);

    std::cout << "  ✓ Point light attenuation + cone factor passed!" << std::endl;
}

void TestSoftwarePointLightIlluminates() {
    std::cout << "[Test] Software point light illuminates a mesh..." << std::endl;

    // Cubo branco de frente para a câmera, com o sol atrás dele (a face
    // da frente só recebe ambiente): sem a luz de ponto ele fica
    // escuro; com a lâmpada na frente, o brilho médio tem que subir.
    auto renderMeanBrightness = [](bool withLight) {
        constexpr int width = 128;
        constexpr int height = 128;
        auto fb = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(width, height);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        Renderer::Camera3D camera;
        camera.position = {0.0f, 0.0f, 5.0f};
        camera.target = {0.0f, 0.0f, 0.0f};
        camera.aspectRatio = 1.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;
        renderer.SetAmbientIntensity(0.05f);
        renderer.SetDiffuseStrength(0.8f);
        renderer.Clear(Renderer::Color::Black, 1.0f);
        if (withLight) {
            Renderer::PointLight3D light;
            light.position = Math::Vector3(0.0f, 0.0f, 2.0f);
            light.color = Math::Vector3(1.0f, 1.0f, 1.0f);
            light.intensity = 3.0f;
            light.range = 10.0f;
            light.cosConeAngle = Renderer::kPointLightNoCone;
            renderer.SetPointLights({light});
        }
        const auto cube = Geometry::Mesh3D::CreateCube(1.0f);
        Renderer::Material3D material;
        material.albedo = Renderer::Color(1.0f, 1.0f, 1.0f, 1.0f);
        renderer.DrawMesh(cube, Math::Matrix4x4::Identity(), camera, material);
        double sum = 0.0;
        int count = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const Renderer::Color px = fb->GetPixelColor(x, y);
                if (px.r + px.g + px.b > 0.02) {
                    sum += px.r + px.g + px.b;
                    ++count;
                }
            }
        }
        assert(count > 100);
        return sum / count;
    };

    const double dark = renderMeanBrightness(false);
    const double lit = renderMeanBrightness(true);
    assert(lit > dark * 1.5);

    // Mais de 8 luzes: só as 8 primeiras valem.
    {
        Renderer::SoftwareRenderer3D renderer;
        std::vector<Renderer::PointLight3D> many(12);
        renderer.SetPointLights(many);
        assert(renderer.GetPointLights().size() == 8u);
    }

    std::cout << "  ✓ Software point light illuminates a mesh passed!" << std::endl;
}

void TestSoftwareBillboardDraws() {
    std::cout << "[Test] Software billboard draws a textured quad..." << std::endl;

    constexpr int width = 128;
    constexpr int height = 128;
    auto renderRedPixels = [&](const Renderer::Texture2D& texture, float size) {
        auto fb = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        auto db = std::make_shared<Renderer::DepthBuffer>(width, height);
        Renderer::SoftwareRenderer3D renderer(fb, db);
        Renderer::Camera3D camera;
        camera.position = {0.0f, 0.0f, 5.0f};
        camera.target = {0.0f, 0.0f, 0.0f};
        camera.aspectRatio = 1.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 100.0f;
        renderer.Clear(Renderer::Color::Black, 1.0f);
        renderer.DrawBillboard(texture, Math::Vector3::Zero, size, camera);
        int red = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const Renderer::Color px = fb->GetPixelColor(x, y);
                if (px.r > 0.5f && px.g < 0.2f && px.b < 0.2f) ++red;
            }
        }
        return red;
    };

    auto redTexture = Renderer::Texture2D::Create(
        16, 16, Renderer::Color32{255, 0, 0, 255});
    assert(redTexture && redTexture->IsValid());
    const int redPixels = renderRedPixels(*redTexture, 1.0f);
    assert(redPixels > 100);
    // Billboard maior cobre mais tela.
    assert(renderRedPixels(*redTexture, 2.0f) > redPixels);
    // Textura transparente não pinta nada.
    auto clearTexture = Renderer::Texture2D::Create(
        16, 16, Renderer::Color32{255, 0, 0, 0});
    assert(renderRedPixels(*clearTexture, 1.0f) == 0);
    // Textura inválida não quebra nada.
    Renderer::Texture2D invalid;
    assert(renderRedPixels(invalid, 1.0f) == 0);

    std::cout << "  ✓ Software billboard draws a textured quad passed!" << std::endl;
}

void RunEngine3DTests() {
    std::cout << "Running Sharp Engine 3D Test Suite..." << std::endl;
    TestVector3Math();
    TestMatrix4x4();
    TestTransform3D();
    TestMesh3D();
    TestOBJMaterialsAndBounds();
    TestOBJPBRTextures();
    TestOBJParts();
    TestGLTFAndGLBLoading();
    TestMeshPrimitives();
    TestDepthBuffer();
    TestSoftwareRenderer3D();
    TestSoftwareRenderer3DGrid();
    TestSoftwareRenderer3DLightingAndNearClipping();
    TestSoftwareRenderer3DPerspectiveColorAndFrustumClipping();
    TestMaterialFogAndTonemap();
    TestMeshTangentsAndLOD();
    TestSkyRenderer();
    TestSkyGroundWithoutHaze();
    TestSunDiscReadableOnMobile();
    TestCollision3DAndPhysicsWorld();
    TestWaterBuoyancyAndImpact();
    TestSoftwareWaterRipples();
    TestWaterImpactSplashShape();
    TestSoftwareWaterColorFollowsInspector();
    TestSoftwareWaterSizeFollowsWidthLength();
    TestPointLightHelpers();
    TestSoftwarePointLightIlluminates();
    TestSoftwareBillboardDraws();
    TestSoftwareRenderer3DShadows();
    std::cout << "All Sharp Engine 3D tests completed successfully!" << std::endl;
}

#ifndef SHARP_COMBINED_TESTS
int main() {
    RunEngine3DTests();
    return 0;
}
#endif
