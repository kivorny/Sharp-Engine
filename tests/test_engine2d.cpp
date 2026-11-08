#include "Engine/2D/Engine2D.hpp"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "Engine/Vendor/stb_image_write.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace Sharp;

void TestMath() {
    std::cout << "[Test] 2D Math..." << std::endl;

    Math::Vector2 a(3.0f, 4.0f);
    assert(std::abs(a.Length() - 5.0f) < 1e-5f);
    assert(std::abs(a.LengthSquared() - 25.0f) < 1e-5f);

    Math::Vector2 norm = a.Normalized();
    assert(std::abs(norm.Length() - 1.0f) < 1e-5f);

    Math::Vector2 b(1.0f, 2.0f);
    Math::Vector2 sum = a + b;
    assert(sum.x == 4.0f && sum.y == 6.0f);

    Math::Vector2 sub = a - b;
    assert(sub.x == 2.0f && sub.y == 2.0f);

    float dot = a.Dot(b);
    assert(dot == 11.0f);

    float cross = a.Cross(b);
    assert(cross == (3.0f * 2.0f - 4.0f * 1.0f));

    Math::Transform2D t({10.0f, 20.0f}, 0.0f, {2.0f, 2.0f});
    Math::Vector2 localPt(1.0f, 1.0f);
    Math::Vector2 worldPt = t.TransformPoint(localPt);
    assert(std::abs(worldPt.x - 12.0f) < 1e-4f);
    assert(std::abs(worldPt.y - 22.0f) < 1e-4f);

    Math::Vector2 backToLocal = t.InverseTransformPoint(worldPt);
    assert(std::abs(backToLocal.x - 1.0f) < 1e-4f);
    assert(std::abs(backToLocal.y - 1.0f) < 1e-4f);

    std::cout << "  ✓ Math tests passed!" << std::endl;
}

void TestCollision() {
    std::cout << "[Test] 2D Collision..." << std::endl;

    // Circle vs Circle
    Collision::CircleCollider2D c1({0.0f, 0.0f}, 1.0f);
    Collision::CircleCollider2D c2({1.5f, 0.0f}, 1.0f);
    Collision::CircleCollider2D c3({5.0f, 0.0f}, 1.0f);

    auto m1 = Collision::Collision2D::TestCircleVsCircle(c1, c2);
    assert(m1.hasCollision);
    assert(std::abs(m1.penetrationDepth - 0.5f) < 1e-4f);

    auto m2 = Collision::Collision2D::TestCircleVsCircle(c1, c3);
    assert(!m2.hasCollision);

    // Box vs Box (AABB)
    Collision::BoxCollider2D b1({0.0f, 0.0f}, {2.0f, 2.0f});
    Collision::BoxCollider2D b2({1.0f, 0.0f}, {2.0f, 2.0f});
    Collision::BoxCollider2D b3({10.0f, 0.0f}, {2.0f, 2.0f});

    auto m3 = Collision::Collision2D::TestBoxVsBox(b1, b2);
    assert(m3.hasCollision);

    auto m4 = Collision::Collision2D::TestBoxVsBox(b1, b3);
    assert(!m4.hasCollision);

    // Circle vs Box
    Collision::CircleCollider2D cBox({0.0f, 1.2f}, 0.5f);
    auto m5 = Collision::Collision2D::TestCircleVsBox(cBox, b1);
    assert(m5.hasCollision);

    // Raycast Circle
    Collision::Ray2D ray({-5.0f, 0.0f}, {1.0f, 0.0f}, 10.0f);
    Collision::RaycastHit2D hit;
    bool didHit = Collision::Collision2D::RaycastCircle(ray, c1, hit);
    assert(didHit);
    assert(std::abs(hit.distance - 4.0f) < 1e-4f);

    // Raycast Box
    didHit = Collision::Collision2D::RaycastBox(ray, b1, hit);
    assert(didHit);
    assert(std::abs(hit.distance - 4.0f) < 1e-4f);

    std::cout << "  ✓ Collision tests passed!" << std::endl;
}

void TestPhysics() {
    std::cout << "[Test] 2D Physics..." << std::endl;

    Physics::PhysicsWorld2D world({0.0f, -9.8f});

    auto ground = world.CreateBody(Physics::BodyType2D::Static);
    ground->position = {0.0f, 0.0f};
    auto groundCol = std::make_shared<Collision::BoxCollider2D>(Math::Vector2{0.0f, 0.0f}, Math::Vector2{20.0f, 2.0f});
    ground->collider = groundCol;
    ground->UpdateColliderTransform();

    auto fallingBody = world.CreateBody(Physics::BodyType2D::Dynamic);
    fallingBody->position = {0.0f, 10.0f};
    auto bodyCol = std::make_shared<Collision::CircleCollider2D>(Math::Vector2{0.0f, 10.0f}, 0.5f);
    fallingBody->collider = bodyCol;
    fallingBody->UpdateColliderTransform();

    // Step physics for 0.5s
    for (int i = 0; i < 30; ++i) {
        world.Step(1.0f / 60.0f);
    }

    // Body should have fallen due to gravity
    assert(fallingBody->position.y < 10.0f);
    assert(fallingBody->linearVelocity.y < 0.0f);

    // Step until body lands on ground
    for (int i = 0; i < 200; ++i) {
        world.Step(1.0f / 60.0f);
    }

    // Body should be resting around ground top surface (y = 1.0 + 0.5 = 1.5)
    assert(fallingBody->position.y >= 1.4f && fallingBody->position.y <= 1.6f);

    // Raycast query on physics world
    Collision::Ray2D downRay({0.0f, 20.0f}, {0.0f, -1.0f}, 50.0f);
    Collision::RaycastHit2D hit;
    std::shared_ptr<Physics::RigidBody2D> hitBody;
    bool rayHit = world.Raycast(downRay, hit, hitBody);
    assert(rayHit);
    assert(hitBody == fallingBody);

    std::cout << "  ✓ Physics tests passed!" << std::endl;
}

void TestCollisionLifecycleEvents() {
    std::cout << "[Test] Collision Lifecycle Events (Enter, Stay, Exit)..." << std::endl;

    Physics::PhysicsWorld2D world({0.0f, 0.0f});

    int solidEnterCount = 0;
    int solidStayCount = 0;
    int solidExitCount = 0;

    int triggerEnterCount = 0;
    int triggerStayCount = 0;
    int triggerExitCount = 0;

    world.onCollisionEnter = [&](Physics::RigidBody2D&, Physics::RigidBody2D&, const Collision::CollisionManifold2D&) {
        solidEnterCount++;
    };
    world.onCollisionStay = [&](Physics::RigidBody2D&, Physics::RigidBody2D&, const Collision::CollisionManifold2D&) {
        solidStayCount++;
    };
    world.onCollisionExit = [&](Physics::RigidBody2D&, Physics::RigidBody2D&) {
        solidExitCount++;
    };

    world.onTriggerEnter = [&](Physics::RigidBody2D&, Physics::RigidBody2D&, const Collision::CollisionManifold2D&) {
        triggerEnterCount++;
    };
    world.onTriggerStay = [&](Physics::RigidBody2D&, Physics::RigidBody2D&, const Collision::CollisionManifold2D&) {
        triggerStayCount++;
    };
    world.onTriggerExit = [&](Physics::RigidBody2D&, Physics::RigidBody2D&) {
        triggerExitCount++;
    };

    // Solid collision test
    auto solidA = world.CreateBody(Physics::BodyType2D::Kinematic);
    solidA->position = {0.0f, 0.0f};
    solidA->collider = std::make_shared<Collision::CircleCollider2D>(Math::Vector2{0.0f, 0.0f}, 1.0f);
    solidA->UpdateColliderTransform();

    auto solidB = world.CreateBody(Physics::BodyType2D::Kinematic);
    solidB->position = {1.5f, 0.0f}; // Overlapping: 1.5 < 1.0 + 1.0
    solidB->collider = std::make_shared<Collision::CircleCollider2D>(Math::Vector2{1.5f, 0.0f}, 1.0f);
    solidB->UpdateColliderTransform();

    // Frame 1: Initial contact -> onCollisionEnter
    world.Step(1.0f / 60.0f);
    assert(solidEnterCount == 1);
    assert(solidStayCount == 0);
    assert(solidExitCount == 0);

    // Frame 2: Still touching -> onCollisionStay
    world.Step(1.0f / 60.0f);
    assert(solidEnterCount == 1);
    assert(solidStayCount == 1);
    assert(solidExitCount == 0);

    // Frame 3: Still touching -> onCollisionStay again
    world.Step(1.0f / 60.0f);
    assert(solidEnterCount == 1);
    assert(solidStayCount == 2);
    assert(solidExitCount == 0);

    // Move solidB away so they separate
    solidB->position = {10.0f, 0.0f};
    solidB->UpdateColliderTransform();

    // Frame 4: Separation -> onCollisionExit
    world.Step(1.0f / 60.0f);
    assert(solidEnterCount == 1);
    assert(solidStayCount == 2);
    assert(solidExitCount == 1);

    // Frame 5: Fully separated -> no more events
    world.Step(1.0f / 60.0f);
    assert(solidEnterCount == 1);
    assert(solidStayCount == 2);
    assert(solidExitCount == 1);

    // Now test Trigger events
    world.Clear();
    auto trigA = world.CreateBody(Physics::BodyType2D::Kinematic);
    trigA->position = {0.0f, 0.0f};
    auto trigColA = std::make_shared<Collision::BoxCollider2D>(Math::Vector2{0.0f, 0.0f}, Math::Vector2{2.0f, 2.0f});
    trigColA->isTrigger = true;
    trigA->collider = trigColA;
    trigA->UpdateColliderTransform();

    auto trigB = world.CreateBody(Physics::BodyType2D::Kinematic);
    trigB->position = {0.5f, 0.0f};
    auto trigColB = std::make_shared<Collision::BoxCollider2D>(Math::Vector2{0.5f, 0.0f}, Math::Vector2{2.0f, 2.0f});
    trigB->collider = trigColB;
    trigB->UpdateColliderTransform();

    // Frame 1: onTriggerEnter
    world.Step(1.0f / 60.0f);
    assert(triggerEnterCount == 1);
    assert(triggerStayCount == 0);
    assert(triggerExitCount == 0);

    // Frame 2: onTriggerStay
    world.Step(1.0f / 60.0f);
    assert(triggerEnterCount == 1);
    assert(triggerStayCount == 1);
    assert(triggerExitCount == 0);

    // Move apart
    trigB->position = {10.0f, 0.0f};
    trigB->UpdateColliderTransform();

    // Frame 3: onTriggerExit
    world.Step(1.0f / 60.0f);
    assert(triggerEnterCount == 1);
    assert(triggerStayCount == 1);
    assert(triggerExitCount == 1);

    std::cout << "  ✓ Collision lifecycle events passed!" << std::endl;
}

void TestBroadphaseFiltering() {
    std::cout << "[Test] Broadphase Spatial Hash Filtering..." << std::endl;

    Collision::SpatialHashGrid2D grid(2.0f);

    // Insert 2 far apart bodies: (0, 0) and (100, 100)
    grid.Insert(1, Collision::AABB{ {-0.5f, -0.5f}, {0.5f, 0.5f} }, false);
    grid.Insert(2, Collision::AABB{ {99.5f, 99.5f}, {100.5f, 100.5f} }, false);

    auto pairs = grid.ComputeOverlappingPairs();
    assert(pairs.empty()); // Distant objects filtered!

    // Insert a body close to body 1: (0.8, 0) overlapping with body 1
    grid.Insert(3, Collision::AABB{ {0.3f, -0.5f}, {1.3f, 0.5f} }, false);
    pairs = grid.ComputeOverlappingPairs();
    assert(pairs.size() == 1);
    assert((pairs[0].idA == 1 && pairs[0].idB == 3) || (pairs[0].idA == 3 && pairs[0].idB == 1));

    // Verify Static vs Static filtering:
    grid.Clear();
    grid.Insert(10, Collision::AABB{ {-1.0f, -1.0f}, {1.0f, 1.0f} }, true); // Static
    grid.Insert(11, Collision::AABB{ {0.0f, 0.0f}, {2.0f, 2.0f} }, true);   // Static
    pairs = grid.ComputeOverlappingPairs();
    assert(pairs.empty()); // Static vs Static must be skipped!

    // But Static vs Dynamic should be reported
    grid.Insert(12, Collision::AABB{ {0.0f, 0.0f}, {2.0f, 2.0f} }, false);  // Dynamic
    pairs = grid.ComputeOverlappingPairs();
    assert(pairs.size() == 2); // (10, 12) and (11, 12)

    std::cout << "  ✓ Broadphase filtering passed!" << std::endl;
}

void TestTextureRGBA() {
    std::cout << "[Test] CPU Texture Loading & RGBA Pixels..." << std::endl;

    // Create a 4x4 image in memory with known RGBA colors
    int width = 4;
    int height = 4;
    std::vector<uint8_t> rawPixels(width * height * 4, 0);

    // Top-left = Red
    rawPixels[0] = 255; rawPixels[1] = 0; rawPixels[2] = 0; rawPixels[3] = 255;
    // Bottom-right (x=3, y=3) = Blue
    size_t brIndex = (3 * width + 3) * 4;
    rawPixels[brIndex + 0] = 0; rawPixels[brIndex + 1] = 0; rawPixels[brIndex + 2] = 255; rawPixels[brIndex + 3] = 255;

    // Encode to PNG memory buffer via stb_image_write
    int pngLen = 0;
    unsigned char* pngData = stbi_write_png_to_mem(rawPixels.data(), width * 4, width, height, 4, &pngLen);
    assert(pngData != nullptr);
    assert(pngLen > 0);

    // Decode using our Texture2D::LoadFromMemory
    auto texture = Renderer::Texture2D::LoadFromMemory(pngData, static_cast<size_t>(pngLen));
    STBIW_FREE(pngData);

    assert(texture != nullptr);
    assert(texture->GetWidth() == 4);
    assert(texture->GetHeight() == 4);
    assert(texture->GetChannels() == 4);
    assert(texture->GetByteSize() == 4 * 4 * 4);

    // Verify GetPixel
    Renderer::Color32 c00 = texture->GetPixel(0, 0);
    assert(c00.r == 255 && c00.g == 0 && c00.b == 0 && c00.a == 255);

    Renderer::Color32 c33 = texture->GetPixel(3, 3);
    assert(c33.r == 0 && c33.g == 0 && c33.b == 255 && c33.a == 255);

    // Test SetPixel and GetPixelColor
    texture->SetPixel(1, 1, Renderer::Color32{128, 64, 32, 255});
    Renderer::Color col11 = texture->GetPixelColor(1, 1);
    assert(std::abs(col11.r - (128.0f / 255.0f)) < 1e-2f);
    assert(std::abs(col11.g - (64.0f / 255.0f)) < 1e-2f);

    std::cout << "  ✓ Texture RGBA tests passed!" << std::endl;
}

void TestCapsuleCollision() {
    std::cout << "[Test] Capsule2D Collision & Raycast..." << std::endl;

    // Capsule: center (0, 0), height = 4.0, radius = 0.5. Segment from (0, -1.5) to (0, 1.5).
    Collision::CapsuleCollider2D cap({0.0f, 0.0f}, 4.0f, 0.5f);

    // Circle at (0.8, 0), radius 0.5 -> distance to segment is 0.8 < 0.5 + 0.5 = 1.0 (Collide!)
    Collision::CircleCollider2D circleNear({0.8f, 0.0f}, 0.5f);
    auto m1 = Collision::Collision2D::TestCapsuleVsCircle(cap, circleNear);
    assert(m1.hasCollision);
    assert(std::abs(m1.penetrationDepth - 0.2f) < 1e-3f);

    // Circle far away (5, 0)
    Collision::CircleCollider2D circleFar({5.0f, 0.0f}, 0.5f);
    auto m2 = Collision::Collision2D::TestCapsuleVsCircle(cap, circleFar);
    assert(!m2.hasCollision);

    // Capsule vs Box
    Collision::BoxCollider2D boxNear({0.8f, 0.0f}, {1.0f, 1.0f});
    auto m3 = Collision::Collision2D::TestCapsuleVsBox(cap, boxNear);
    assert(m3.hasCollision);

    // Capsule vs Capsule
    Collision::CapsuleCollider2D cap2({0.8f, 0.0f}, 4.0f, 0.5f);
    auto m4 = Collision::Collision2D::TestCapsuleVsCapsule(cap, cap2);
    assert(m4.hasCollision);

    // Raycast Capsule
    Collision::Ray2D ray({-5.0f, 0.0f}, {1.0f, 0.0f}, 10.0f);
    Collision::RaycastHit2D hit;
    bool didHit = Collision::Collision2D::RaycastCapsule(ray, cap, hit);
    assert(didHit);
    assert(std::abs(hit.distance - 4.5f) < 1e-3f); // -5 to -0.5 is 4.5
    assert(hit.normal.x < 0.0f);

    // Miss ray
    Collision::Ray2D missRay({-5.0f, 10.0f}, {1.0f, 0.0f}, 10.0f);
    didHit = Collision::Collision2D::RaycastCapsule(missRay, cap, hit);
    assert(!didHit);

    std::cout << "  ✓ Capsule2D collision & raycast passed!" << std::endl;
}

void TestRenderBatchOutput() {
    std::cout << "[Test] RenderBatch2D Output Preparation..." << std::endl;

    Renderer::Renderer2D::Init();
    Renderer::Camera2D cam(800.0f, 600.0f);

    auto texA = Renderer::Texture2D::Create(2, 2, {255, 0, 0, 255});
    auto texB = Renderer::Texture2D::Create(2, 2, {0, 255, 0, 255});

    Renderer::Renderer2D::BeginScene(cam);

    // Draw 2 quads with texA (should merge into 1 batch)
    Renderer::Renderer2D::DrawQuad({0.0f, 0.0f}, {10.0f, 10.0f}, texA);
    Renderer::Renderer2D::DrawQuad({20.0f, 0.0f}, {10.0f, 10.0f}, texA);

    // Draw 1 quad with texB (should form a new batch)
    Renderer::Renderer2D::DrawQuad({50.0f, 0.0f}, {10.0f, 10.0f}, texB);

    Renderer::Renderer2D::EndScene();

    const auto& batches = Renderer::Renderer2D::GetBatches();
    assert(batches.size() == 2);

    assert(batches[0].texture == texA);
    assert(batches[0].vertexCount == 8);
    assert(batches[0].indexCount == 12);

    assert(batches[1].texture == texB);
    assert(batches[1].vertexCount == 4);
    assert(batches[1].indexCount == 6);

    const auto& vb = Renderer::Renderer2D::GetVertexBuffer();
    assert(vb.size() == 12);

    Renderer::Renderer2D::Shutdown();

    std::cout << "  ✓ RenderBatch output passed!" << std::endl;
}

void TestRenderer() {
    std::cout << "[Test] 2D Renderer..." << std::endl;

    Renderer::Renderer2D::Init();

    Renderer::Camera2D camera(800.0f, 600.0f);
    camera.position = {0.0f, 0.0f};
    camera.zoom = 1.0f;

    Math::Vector2 screenCenter(400.0f, 300.0f);
    Math::Vector2 worldPos = camera.ScreenToWorld(screenCenter);
    assert(std::abs(worldPos.x) < 1e-3f);
    assert(std::abs(worldPos.y) < 1e-3f);

    Math::Vector2 screenBack = camera.WorldToScreen(worldPos);
    assert(std::abs(screenBack.x - 400.0f) < 1e-3f);
    assert(std::abs(screenBack.y - 300.0f) < 1e-3f);

    bool callbackCalled = false;
    size_t flushVertexCount = 0;
    size_t flushIndexCount = 0;

    Renderer::Renderer2D::SetBackendFlushCallback([&](const std::vector<Renderer::Vertex2D>& verts, const std::vector<uint32_t>& inds) {
        callbackCalled = true;
        flushVertexCount = verts.size();
        flushIndexCount = inds.size();
    });

    Renderer::Renderer2D::BeginScene(camera);

    // Draw quad
    Renderer::Renderer2D::DrawQuad({0.0f, 0.0f}, {100.0f, 100.0f}, Renderer::Color::Red);
    // Draw rotated quad
    Renderer::Renderer2D::DrawRotatedQuad({50.0f, 50.0f}, {50.0f, 50.0f}, 0.785f, Renderer::Color::Blue);
    // Draw line
    Renderer::Renderer2D::DrawLine({-100.0f, 0.0f}, {100.0f, 0.0f}, Renderer::Color::Green);
    // Draw wire rect
    Renderer::Renderer2D::DrawWireRect({0.0f, 0.0f}, {200.0f, 200.0f}, Renderer::Color::Yellow);
    // Draw circle
    Renderer::Renderer2D::DrawCircle({0.0f, 0.0f}, 50.0f, Renderer::Color::Cyan, 16);

    Renderer::Renderer2D::EndScene();

    assert(callbackCalled);
    assert(flushVertexCount > 0);
    assert(flushIndexCount > 0);

    const auto& stats = Renderer::Renderer2D::GetStats();
    assert(stats.quadCount == 2);
    assert(stats.circleCount == 1);
    assert(stats.drawCalls >= 1);

    Renderer::Renderer2D::Shutdown();

    std::cout << "  ✓ Renderer tests passed!" << std::endl;
}

void TestFramebuffer() {
    std::cout << "[Test] Framebuffer Operations & Memory..." << std::endl;

    Renderer::Framebuffer fb(100, 100, Renderer::Color::Black);
    assert(fb.GetWidth() == 100);
    assert(fb.GetHeight() == 100);
    assert(fb.GetPixelCount() == 10000);
    assert(fb.GetByteSize() == 40000);
    assert(fb.IsValid());

    // Initially all black (0xFF000000)
    assert(fb.GetPixel(0, 0) == Renderer::Color::Black.ToRGBA8());
    assert(fb.GetPixel(50, 50) == Renderer::Color::Black.ToRGBA8());

    // Set pixel
    fb.SetPixel(10, 10, Renderer::Color::Red);
    assert(fb.GetPixel(10, 10) == Renderer::Color::Red.ToRGBA8());
    Renderer::Color col10 = fb.GetPixelColor(10, 10);
    assert(col10.r == 1.0f && col10.g == 0.0f && col10.b == 0.0f);

    // Bounds clipping: writing outside bounds must not crash or modify internal memory
    fb.SetPixel(-5, 10, Renderer::Color::Green);
    fb.SetPixel(10, -5, Renderer::Color::Green);
    fb.SetPixel(105, 10, Renderer::Color::Green);
    fb.SetPixel(10, 105, Renderer::Color::Green);
    assert(fb.GetPixel(-5, 10) == 0);
    assert(fb.GetPixel(105, 10) == 0);

    // Clear with another color
    fb.Clear(Renderer::Color::Blue);
    assert(fb.GetPixel(0, 0) == Renderer::Color::Blue.ToRGBA8());
    assert(fb.GetPixel(10, 10) == Renderer::Color::Blue.ToRGBA8());

    // Fast pointer access
    uint32_t* ptr = fb.GetPixels32();
    assert(ptr != nullptr);
    assert(ptr[0] == Renderer::Color::Blue.ToRGBA8());

    // Alpha blending helper test
    // Blend Red over Green
    uint32_t bgGreen = Renderer::Color(0.0f, 1.0f, 0.0f, 1.0f).ToRGBA8();
    uint32_t halfRed = Renderer::Color(1.0f, 0.0f, 0.0f, 0.5f).ToRGBA8();
    uint32_t blended = Renderer::Framebuffer::BlendPixel(bgGreen, halfRed);
    Renderer::Color blendedColor = Renderer::Color::FromRGBA8(blended);
    assert(std::abs(blendedColor.r - 0.5f) < 0.05f);
    assert(std::abs(blendedColor.g - 0.5f) < 0.05f);
    assert(blendedColor.b == 0.0f);

    std::cout << "  ✓ Framebuffer tests passed!" << std::endl;
}

void TestSoftwareRendererPrimitives() {
    std::cout << "[Test] SoftwareRenderer2D Primitives (Lines, Circles, Quads, Clipping)..." << std::endl;

    auto fb = std::make_shared<Renderer::Framebuffer>(200, 200, Renderer::Color::Black);
    Renderer::SoftwareRenderer2D renderer(fb);

    // 1. Line drawing
    renderer.DrawLine(10, 10, 50, 10, Renderer::Color::Red);
    // Pixels on horizontal segment must be red
    assert(fb->GetPixelColor(10, 10) == Renderer::Color::Red);
    assert(fb->GetPixelColor(30, 10) == Renderer::Color::Red);
    assert(fb->GetPixelColor(50, 10) == Renderer::Color::Red);
    assert(fb->GetPixelColor(30, 11) == Renderer::Color::Black); // Outside the line

    // 2. Line with clipping (starts off-screen, ends on-screen)
    renderer.DrawLine(-50, 20, 20, 20, Renderer::Color::Green);
    assert(fb->GetPixelColor(10, 20) == Renderer::Color::Green);
    assert(fb->GetPixelColor(20, 20) == Renderer::Color::Green);

    // 3. Circle drawing
    renderer.DrawCircle(100, 100, 20, Renderer::Color::Blue);
    assert(fb->GetPixelColor(120, 100) == Renderer::Color::Blue);
    assert(fb->GetPixelColor(80, 100) == Renderer::Color::Blue);
    assert(fb->GetPixelColor(100, 120) == Renderer::Color::Blue);
    assert(fb->GetPixelColor(100, 80) == Renderer::Color::Blue);
    assert(fb->GetPixelColor(100, 100) == Renderer::Color::Black); // Center unfilled

    // 4. Filled circle
    renderer.DrawFilledCircle(100, 100, 10, Renderer::Color::Yellow);
    assert(fb->GetPixelColor(100, 100) == Renderer::Color::Yellow); // Center filled
    assert(fb->GetPixelColor(105, 100) == Renderer::Color::Yellow);

    // 5. Quad rasterization with rotation and scale
    fb->Clear(Renderer::Color::Black);
    renderer.DrawQuad({100.0f, 100.0f}, {40.0f, 40.0f}, Renderer::Color::Cyan);
    assert(fb->GetPixelColor(100, 100) == Renderer::Color::Cyan);
    assert(fb->GetPixelColor(90, 90) == Renderer::Color::Cyan);
    assert(fb->GetPixelColor(110, 110) == Renderer::Color::Cyan);
    assert(fb->GetPixelColor(50, 50) == Renderer::Color::Black); // Outside quad

    // Rotated Quad
    renderer.DrawRotatedQuad({50.0f, 50.0f}, {30.0f, 30.0f}, 0.785398f, Renderer::Color::Magenta);
    assert(fb->GetPixelColor(50, 50) == Renderer::Color::Magenta);

    // Quad partially out of screen (clipping check)
    renderer.DrawQuad({-10.0f, 10.0f}, {40.0f, 40.0f}, Renderer::Color::Red);
    assert(fb->GetPixelColor(0, 10) == Renderer::Color::Red);
    assert(fb->GetPixelColor(5, 10) == Renderer::Color::Red);

    std::cout << "  ✓ SoftwareRenderer2D primitives passed!" << std::endl;
}

void TestSoftwareRendererTextureAndAlpha() {
    std::cout << "[Test] SoftwareRenderer2D Textures, Bilinear/Nearest & Alpha Blending..." << std::endl;

    auto fb = std::make_shared<Renderer::Framebuffer>(64, 64, Renderer::Color::Black);
    Renderer::SoftwareRenderer2D renderer(fb);

    // Create a 2x2 texture:
    // Top-left = Red, Top-right = Green
    // Bottom-left = Blue, Bottom-right = Semi-transparent White (a = 0.5)
    auto tex = Renderer::Texture2D::Create(2, 2);
    tex->SetPixel(0, 0, Renderer::Color(1.0f, 0.0f, 0.0f, 1.0f));
    tex->SetPixel(1, 0, Renderer::Color(0.0f, 1.0f, 0.0f, 1.0f));
    tex->SetPixel(0, 1, Renderer::Color(0.0f, 0.0f, 1.0f, 1.0f));
    tex->SetPixel(1, 1, Renderer::Color(1.0f, 1.0f, 1.0f, 0.5f));

    // Test UV sampling on texture directly
    Renderer::Color s00 = tex->SampleNearest(0.2f, 0.2f);
    assert(s00.r == 1.0f && s00.g == 0.0f && s00.b == 0.0f);

    Renderer::Color s10 = tex->SampleNearest(0.8f, 0.2f);
    assert(s10.r == 0.0f && s10.g == 1.0f && s10.b == 0.0f);

    Renderer::Color biCenter = tex->SampleBilinear(0.5f, 0.5f);
    // Interpolation of 4 corners: R, G, B, W(0.5)
    assert(biCenter.r > 0.0f && biCenter.g > 0.0f && biCenter.b > 0.0f);

    // Draw textured quad onto framebuffer with Nearest
    renderer.SetFilterMode(Renderer::TextureFilterMode::Nearest);
    renderer.DrawTexturedQuad({32.0f, 32.0f}, {32.0f, 32.0f}, *tex);

    // Top-left quad area should be red
    Renderer::Color q00 = fb->GetPixelColor(20, 20);
    assert(q00.r > 0.8f && q00.g < 0.2f && q00.b < 0.2f);

    // Top-right quad area should be green
    Renderer::Color q10 = fb->GetPixelColor(44, 20);
    assert(q10.g > 0.8f && q10.r < 0.2f && q10.b < 0.2f);

    // Draw semi-transparent overlay over the entire screen to test Alpha Blending
    Renderer::Color semiBlack(0.0f, 0.0f, 0.0f, 0.5f);
    renderer.DrawQuad({32.0f, 32.0f}, {64.0f, 64.0f}, semiBlack);

    // Previously bright red pixel should now have dimmed intensity ~ 0.5
    Renderer::Color blendedRed = fb->GetPixelColor(20, 20);
    assert(blendedRed.r > 0.35f && blendedRed.r < 0.65f);

    // Batch integration test
    Renderer::Renderer2D::Init();
    Renderer::Renderer2D::BeginScene(Renderer::Camera2D(64.0f, 64.0f));
    Renderer::Renderer2D::DrawQuad({0.0f, 0.0f}, {16.0f, 16.0f}, tex);
    Renderer::Renderer2D::EndScene();

    fb->Clear(Renderer::Color::Black);
    Renderer::Camera2D cam(64.0f, 64.0f);
    cam.position = {0.0f, 0.0f};
    renderer.RenderBatch(
        Renderer::Renderer2D::GetVertexBuffer(),
        Renderer::Renderer2D::GetIndexBuffer(),
        Renderer::Renderer2D::GetBatches(),
        &cam
    );

    // Verify center is rendered
    Renderer::Color batchCenter = fb->GetPixelColor(32, 32);
    assert(batchCenter != Renderer::Color::Black);

    Renderer::Renderer2D::Shutdown();

    std::cout << "  ✓ SoftwareRenderer2D textures & alpha blending passed!" << std::endl;
}

void TestWindowAndDisplay() {
    std::cout << "[Test] Window2D & Framebuffer Presentation..." << std::endl;

    auto window = Renderer::Window2D::Create("Sharp Engine Test", 64, 64, true); // Headless for test
    assert(window != nullptr);
    assert(window->IsOpen());
    assert(window->GetWidth() == 64);
    assert(window->GetHeight() == 64);
    assert(window->IsHeadless());

    Renderer::Framebuffer fb(64, 64, Renderer::Color::Cyan);
    window->Present(fb);

    const auto& presented = window->GetPresentedBuffer();
    assert(presented.size() == 64 * 64);
    assert(presented[0] == Renderer::Color::Cyan.ToRGBA8());
    assert(presented[64 * 32 + 32] == Renderer::Color::Cyan.ToRGBA8());

    bool running = window->PollEvents();
    assert(running);

    window->Close();
    assert(!window->IsOpen());

    std::cout << "  ✓ Window2D & presentation passed!" << std::endl;
}

int main() {
    std::cout << "Running Sharp Engine 2D Test Suite..." << std::endl;
    TestMath();
    TestCollision();
    TestCollisionLifecycleEvents();
    TestBroadphaseFiltering();
    TestTextureRGBA();
    TestCapsuleCollision();
    TestRenderBatchOutput();
    TestPhysics();
    TestRenderer();
    TestFramebuffer();
    TestSoftwareRendererPrimitives();
    TestSoftwareRendererTextureAndAlpha();
    TestWindowAndDisplay();
    std::cout << "All Sharp Engine 2D tests completed successfully!" << std::endl;
    return 0;
}
