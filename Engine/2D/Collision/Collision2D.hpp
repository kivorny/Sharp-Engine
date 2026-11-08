#pragma once

#include "Engine/2D/Collision/Collider2D.hpp"
#include <optional>
#include <vector>

namespace Sharp::Collision {

struct ContactPoint2D {
    Math::Vector2 position{0.0f, 0.0f};
    float penetration = 0.0f;
};

struct CollisionManifold2D {
    bool hasCollision = false;
    Math::Vector2 normal{0.0f, 0.0f}; // Points from Collider A towards Collider B
    float penetrationDepth = 0.0f;
    std::vector<ContactPoint2D> contacts;
};

struct RaycastHit2D {
    bool hit = false;
    Math::Vector2 point{0.0f, 0.0f};
    Math::Vector2 normal{0.0f, 0.0f};
    float fraction = 0.0f;
    float distance = 0.0f;
};

class Collision2D {
public:
    // Narrowphase tests
    static CollisionManifold2D TestCircleVsCircle(const CircleCollider2D& a, const CircleCollider2D& b);
    static CollisionManifold2D TestBoxVsBox(const BoxCollider2D& a, const BoxCollider2D& b);
    static CollisionManifold2D TestCircleVsBox(const CircleCollider2D& circle, const BoxCollider2D& box);
    static CollisionManifold2D TestBoxVsCircle(const BoxCollider2D& box, const CircleCollider2D& circle);
    static CollisionManifold2D TestCollision(const Collider2D& a, const Collider2D& b);

    // Raycast queries
    static bool RaycastCircle(const Ray2D& ray, const CircleCollider2D& circle, RaycastHit2D& outHit);
    static bool RaycastAABB(const Ray2D& ray, const AABB& aabb, RaycastHit2D& outHit);
    static bool RaycastBox(const Ray2D& ray, const BoxCollider2D& box, RaycastHit2D& outHit);
};

} // namespace Sharp::Collision
