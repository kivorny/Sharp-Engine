#pragma once

#include "Engine/3D/Math/Vector3.hpp"

#include <limits>

namespace Sharp::Collision {

struct SphereCollider3D {
    Math::Vector3 center{0.0f, 0.0f, 0.0f};
    float radius = 0.5f;
};

struct AABBCollider3D {
    Math::Vector3 center{0.0f, 0.0f, 0.0f};
    Math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
};

struct Ray3D {
    Math::Vector3 origin{0.0f, 0.0f, 0.0f};
    Math::Vector3 direction{0.0f, 0.0f, -1.0f};
    float maxDistance = std::numeric_limits<float>::max();
};

struct CollisionManifold3D {
    bool hasCollision = false;
    Math::Vector3 normal{0.0f, 0.0f, 0.0f};
    float penetrationDepth = 0.0f;
};

struct RaycastHit3D {
    bool hit = false;
    Math::Vector3 point{0.0f, 0.0f, 0.0f};
    Math::Vector3 normal{0.0f, 0.0f, 0.0f};
    float distance = 0.0f;
};

class Collision3D {
public:
    [[nodiscard]] static CollisionManifold3D TestSphereVsSphere(
        const SphereCollider3D& a, const SphereCollider3D& b) noexcept;
    [[nodiscard]] static CollisionManifold3D TestAABBVsAABB(
        const AABBCollider3D& a, const AABBCollider3D& b) noexcept;
    [[nodiscard]] static CollisionManifold3D TestSphereVsAABB(
        const SphereCollider3D& sphere, const AABBCollider3D& box) noexcept;
    [[nodiscard]] static CollisionManifold3D TestAABBVsSphere(
        const AABBCollider3D& box, const SphereCollider3D& sphere) noexcept;

    [[nodiscard]] static bool RaycastSphere(
        const Ray3D& ray, const SphereCollider3D& sphere, RaycastHit3D& outHit) noexcept;
    [[nodiscard]] static bool RaycastAABB(
        const Ray3D& ray, const AABBCollider3D& box, RaycastHit3D& outHit) noexcept;
};

} // namespace Sharp::Collision

namespace Sharp {
using Collision::AABBCollider3D;
using Collision::Collision3D;
using Collision::CollisionManifold3D;
using Collision::Ray3D;
using Collision::RaycastHit3D;
using Collision::SphereCollider3D;
}
