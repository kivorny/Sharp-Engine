#include "Engine/2D/Engine2D.hpp"
#include <iostream>
#include <memory>
#include <cmath>

using namespace Sharp;

int main() {
    std::cout << "Starting Sharp Engine 2D Sandbox Demo..." << std::endl;

    const int32_t screenWidth = 800;
    const int32_t screenHeight = 600;

    Renderer::WindowConfig winConfig;
    winConfig.title = "Sharp Engine 2D - Interactive Sandbox";
    winConfig.width = screenWidth;
    winConfig.height = screenHeight;
    winConfig.headless = false;

    auto window = Renderer::Window2D::Create(winConfig);
    if (!window || !window->IsOpen()) {
        std::cerr << "Window creation in native mode failed or display unavailable, falling back to headless..." << std::endl;
        winConfig.headless = true;
        window = Renderer::Window2D::Create(winConfig);
    }

    if (!window || !window->IsOpen()) {
        std::cerr << "Failed to initialize Window2D." << std::endl;
        return 1;
    }

    // Set target FPS
    Time2D::SetTargetFPS(60);

    // Framebuffer & Software Renderer
    auto framebuffer = std::make_shared<Renderer::Framebuffer>(screenWidth, screenHeight, Renderer::Color(0.12f, 0.14f, 0.18f, 1.0f));
    Renderer::SoftwareRenderer2D renderer(framebuffer);

    // Camera setup
    Renderer::Camera2D camera(static_cast<float>(screenWidth), static_cast<float>(screenHeight));
    camera.position = {0.0f, 0.0f};
    camera.zoom = 1.0f;

    // Physics World setup with gravity (-9.8 m/s^2 along Y)
    Physics::PhysicsWorld2D physicsWorld({0.0f, -9.8f});

    // 1. Static Ground Platform (at y = -150, width = 600, height = 30)
    auto ground = physicsWorld.CreateBody(Physics::BodyType2D::Static);
    ground->position = {0.0f, -150.0f};
    ground->collider = std::make_shared<Collision::BoxCollider2D>(ground->position, Math::Vector2{600.0f, 30.0f});
    ground->UpdateColliderTransform();

    // 2. Static Obstacles / Platforms
    auto plat1 = physicsWorld.CreateBody(Physics::BodyType2D::Static);
    plat1->position = {-150.0f, -80.0f};
    plat1->collider = std::make_shared<Collision::BoxCollider2D>(plat1->position, Math::Vector2{120.0f, 20.0f});
    plat1->UpdateColliderTransform();

    auto plat2 = physicsWorld.CreateBody(Physics::BodyType2D::Static);
    plat2->position = {150.0f, -40.0f};
    plat2->collider = std::make_shared<Collision::BoxCollider2D>(plat2->position, Math::Vector2{120.0f, 20.0f});
    plat2->UpdateColliderTransform();

    // 3. Dynamic Player Body (at y = 0, size = 32x32)
    auto player = physicsWorld.CreateBody(Physics::BodyType2D::Dynamic);
    player->position = {0.0f, 50.0f};
    player->collider = std::make_shared<Collision::BoxCollider2D>(player->position, Math::Vector2{32.0f, 32.0f});
    player->material.friction = 0.3f;
    player->material.restitution = 0.0f;
    player->fixedRotation = true;
    player->UpdateColliderTransform();

    // Procedural player sprite sheet (2x2 grid: 4 frames of 16x16 with distinct colors)
    auto playerTex = Renderer::Texture2D::Create(32, 32);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            bool right = (x >= 16);
            bool bottom = (y >= 16);
            Renderer::Color c;
            if (!right && !bottom) c = Renderer::Color(0.2f, 0.8f, 0.2f, 1.0f); // Frame 0: Green
            else if (right && !bottom) c = Renderer::Color(0.3f, 0.9f, 0.3f, 1.0f); // Frame 1: Bright Green
            else if (!right && bottom) c = Renderer::Color(0.1f, 0.7f, 0.2f, 1.0f); // Frame 2: Dark Green
            else c = Renderer::Color(0.4f, 1.0f, 0.4f, 1.0f); // Frame 3: Neon Green
            playerTex->SetPixel(x, y, c);
        }
    }
    auto playerSheet = Animation::SpriteSheet2D::CreateFromFrameSize(playerTex, 16, 16);
    Animation::SpriteAnimation2D walkAnim(playerSheet, {0, 1, 2, 3}, 8.0f, Animation::AnimationPlayMode::Loop);

    std::cout << "Controls:\n"
              << "  [A] / [D] - Move left / right\n"
              << "  [Space]   - Jump\n"
              << "  [Escape]  - Exit\n" << std::endl;

    bool running = true;
    int32_t frameCount = 0;

    while (running && window->IsOpen()) {
        Time2D::Update();
        float dt = Time2D::GetDeltaTime();
        if (dt <= 0.0f || dt > 0.1f) {
            dt = 1.0f / 60.0f; // clamp to avoid physics explosion on pauses
        }

        Input::Input::NewFrame();
        if (!window->PollEvents()) {
            break;
        }

        // Close on Escape
        if (Input::Input::IsKeyDown(Input::KeyCode::Escape)) {
            running = false;
            break;
        }

        // Player Controls
        const float moveSpeed = 120.0f;
        bool isMoving = false;

        if (Input::Input::IsKeyDown(Input::KeyCode::A) || Input::Input::IsKeyDown(Input::KeyCode::Left)) {
            player->linearVelocity.x = -moveSpeed;
            walkAnim.SetFlipHorizontal(true);
            isMoving = true;
        } else if (Input::Input::IsKeyDown(Input::KeyCode::D) || Input::Input::IsKeyDown(Input::KeyCode::Right)) {
            player->linearVelocity.x = moveSpeed;
            walkAnim.SetFlipHorizontal(false);
            isMoving = true;
        } else {
            // Apply damping on ground
            player->linearVelocity.x *= 0.85f;
            if (std::abs(player->linearVelocity.x) < 0.1f) player->linearVelocity.x = 0.0f;
        }

        // Jump control (allow jump when velocity in Y is small or standing)
        if (Input::Input::IsKeyPressed(Input::KeyCode::Space)) {
            if (std::abs(player->linearVelocity.y) < 1.0f) {
                player->ApplyImpulse({0.0f, 150.0f});
            }
        }

        // Step physics
        physicsWorld.Step(dt);

        // Update Animation
        if (isMoving) {
            walkAnim.Update(dt);
        } else {
            walkAnim.Stop();
        }

        // Camera smoothly follows player (Lerp)
        const float cameraLerpSpeed = 5.0f;
        camera.position.x += (player->position.x - camera.position.x) * cameraLerpSpeed * dt;
        camera.position.y += (player->position.y - camera.position.y) * cameraLerpSpeed * dt;

        // Render Scene
        framebuffer->Clear(Renderer::Color(0.12f, 0.14f, 0.18f, 1.0f));

        // Draw Ground (converted to screen space via camera)
        Math::Vector2 groundScreen = camera.WorldToScreen(ground->position);
        renderer.DrawQuad(groundScreen, {600.0f, 30.0f}, Renderer::Color(0.35f, 0.4f, 0.45f, 1.0f));

        // Draw Obstacles
        Math::Vector2 plat1Screen = camera.WorldToScreen(plat1->position);
        renderer.DrawQuad(plat1Screen, {120.0f, 20.0f}, Renderer::Color(0.5f, 0.55f, 0.6f, 1.0f));

        Math::Vector2 plat2Screen = camera.WorldToScreen(plat2->position);
        renderer.DrawQuad(plat2Screen, {120.0f, 20.0f}, Renderer::Color(0.5f, 0.55f, 0.6f, 1.0f));

        // Draw Player with animated sprite
        Math::Vector2 playerScreen = camera.WorldToScreen(player->position);
        float u0, v0, u1, v1;
        walkAnim.GetCurrentFrameUV(u0, v0, u1, v1);
        renderer.DrawTexturedQuad(playerScreen, {32.0f, 32.0f}, *playerTex, {u0, v0}, {u1, v1});

        // Draw visual FPS indicator bar in upper-left corner
        float fps = Time2D::GetFPS();
        int32_t barWidth = static_cast<int32_t>(std::min(fps * 2.0f, 200.0f));
        renderer.DrawWireRect(10, 10, 204, 16, Renderer::Color::White);
        renderer.DrawQuad({12.0f + (barWidth / 2.0f), 18.0f}, {static_cast<float>(barWidth), 12.0f}, Renderer::Color::Green);

        // Present to Window
        window->Present(*framebuffer);

        frameCount++;
        if (window->IsHeadless() && frameCount > 120) {
            // Headless demo run finishes automatically after 120 frames
            std::cout << "Headless demo run completed 120 frames successfully." << std::endl;
            break;
        }
    }

    window->Close();
    std::cout << "Sandbox 2D closed gracefully." << std::endl;
    return 0;
}
