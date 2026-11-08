#include "Engine/2D/Engine2D.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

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

int main() {
    std::cout << "Running Sharp Engine 2D Test Suite..." << std::endl;
    TestMath();
    TestCollision();
    TestPhysics();
    TestRenderer();
    std::cout << "All Sharp Engine 2D tests completed successfully!" << std::endl;
    return 0;
}
