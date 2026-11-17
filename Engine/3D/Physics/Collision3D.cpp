#include "Engine/3D/Physics/Collision3D.hpp"

#include <algorithm>
#include <cmath>

namespace Sharp::Collision {

namespace {

Math::Vector3 Abs(const Math::Vector3& value) {
    return {std::abs(value.x), std::abs(value.y), std::abs(value.z)};
}

float SafeRadius(float radius) {
    return std::isfinite(radius) ? std::max(0.0f, radius) : 0.0f;
}

Math::Vector3 SafeExtents(const Math::Vector3& extents) {
    return {std::isfinite(extents.x) ? std::abs(extents.x) : 0.0f,
            std::isfinite(extents.y) ? std::abs(extents.y) : 0.0f,
            std::isfinite(extents.z) ? std::abs(extents.z) : 0.0f};
}

} // namespace

CollisionManifold3D Collision3D::TestSphereVsSphere(
    const SphereCollider3D& a, const SphereCollider3D& b) noexcept {
    const Math::Vector3 delta = b.center - a.center;
    const float distanceSquared = delta.LengthSquared();
    const float radii = SafeRadius(a.radius) + SafeRadius(b.radius);
    if (!std::isfinite(distanceSquared) || distanceSquared > radii * radii) {
        return {};
    }

    const float distance = std::sqrt(std::max(0.0f, distanceSquared));
    return {true, distance > 1e-6f ? delta / distance : Math::Vector3::Up,
            std::max(0.0f, radii - distance)};
}

CollisionManifold3D Collision3D::TestAABBVsAABB(
    const AABBCollider3D& a, const AABBCollider3D& b) noexcept {
    const Math::Vector3 extentsA = SafeExtents(a.halfExtents);
    const Math::Vector3 extentsB = SafeExtents(b.halfExtents);
    const Math::Vector3 delta = b.center - a.center;
    const Math::Vector3 overlap = extentsA + extentsB - Abs(delta);
    if (overlap.x < 0.0f || overlap.y < 0.0f || overlap.z < 0.0f) {
        return {};
    }

    if (overlap.x <= overlap.y && overlap.x <= overlap.z) {
        return {true, {delta.x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f}, overlap.x};
    }
    if (overlap.y <= overlap.z) {
        return {true, {0.0f, delta.y < 0.0f ? -1.0f : 1.0f, 0.0f}, overlap.y};
    }
    return {true, {0.0f, 0.0f, delta.z < 0.0f ? -1.0f : 1.0f}, overlap.z};
}

CollisionManifold3D Collision3D::TestSphereVsAABB(
    const SphereCollider3D& sphere, const AABBCollider3D& box) noexcept {
    const Math::Vector3 extents = SafeExtents(box.halfExtents);
    const Math::Vector3 min = box.center - extents;
    const Math::Vector3 max = box.center + extents;
    const Math::Vector3 closest{
        std::clamp(sphere.center.x, min.x, max.x),
        std::clamp(sphere.center.y, min.y, max.y),
        std::clamp(sphere.center.z, min.z, max.z)
    };
    const Math::Vector3 delta = closest - sphere.center;
    const float radius = SafeRadius(sphere.radius);
    const float distanceSquared = delta.LengthSquared();
    if (!std::isfinite(distanceSquared) || distanceSquared > radius * radius) {
        return {};
    }

    if (distanceSquared > 1e-12f) {
        const float distance = std::sqrt(distanceSquared);
        return {true, delta / distance, std::max(0.0f, radius - distance)};
    }

    const Math::Vector3 toFace = extents - Abs(sphere.center - box.center);
    if (toFace.x <= toFace.y && toFace.x <= toFace.z) {
        const float sign = sphere.center.x < box.center.x ? -1.0f : 1.0f;
        return {true, {sign, 0.0f, 0.0f}, radius + std::max(0.0f, toFace.x)};
    }
    if (toFace.y <= toFace.z) {
        const float sign = sphere.center.y < box.center.y ? -1.0f : 1.0f;
        return {true, {0.0f, sign, 0.0f}, radius + std::max(0.0f, toFace.y)};
    }
    const float sign = sphere.center.z < box.center.z ? -1.0f : 1.0f;
    return {true, {0.0f, 0.0f, sign}, radius + std::max(0.0f, toFace.z)};
}

CollisionManifold3D Collision3D::TestAABBVsSphere(
    const AABBCollider3D& box, const SphereCollider3D& sphere) noexcept {
    CollisionManifold3D manifold = TestSphereVsAABB(sphere, box);
    manifold.normal = -manifold.normal;
    return manifold;
}

bool Collision3D::RaycastSphere(
    const Ray3D& ray, const SphereCollider3D& sphere, RaycastHit3D& outHit) noexcept {
    outHit = {};
    const float directionLength = ray.direction.Length();
    const float radius = SafeRadius(sphere.radius);
    if (!std::isfinite(directionLength) || directionLength <= 1e-6f ||
        !std::isfinite(ray.maxDistance) || ray.maxDistance < 0.0f) {
        return false;
    }

    const Math::Vector3 direction = ray.direction / directionLength;
    const Math::Vector3 offset = ray.origin - sphere.center;
    const float c = offset.LengthSquared() - radius * radius;
    float distance = 0.0f;
    if (c > 0.0f) {
        const float b = offset.Dot(direction);
        const float discriminant = b * b - c;
        if (discriminant < 0.0f) {
            return false;
        }
        distance = -b - std::sqrt(discriminant);
        if (distance < 0.0f) {
            distance = -b + std::sqrt(discriminant);
        }
    }
    if (distance < 0.0f || distance > ray.maxDistance) {
        return false;
    }

    outHit.hit = true;
    outHit.distance = distance;
    outHit.point = ray.origin + direction * distance;
    outHit.normal = (outHit.point - sphere.center).Normalized();
    if (outHit.normal.LengthSquared() <= 1e-8f) {
        outHit.normal = -direction;
    }
    return true;
}

bool Collision3D::RaycastAABB(
    const Ray3D& ray, const AABBCollider3D& box, RaycastHit3D& outHit) noexcept {
    outHit = {};
    const float directionLength = ray.direction.Length();
    if (!std::isfinite(directionLength) || directionLength <= 1e-6f ||
        !std::isfinite(ray.maxDistance) || ray.maxDistance < 0.0f) {
        return false;
    }

    const Math::Vector3 direction = ray.direction / directionLength;
    const Math::Vector3 extents = SafeExtents(box.halfExtents);
    const Math::Vector3 minimum = box.center - extents;
    const Math::Vector3 maximum = box.center + extents;
    float nearDistance = 0.0f;
    float farDistance = ray.maxDistance;
    Math::Vector3 nearNormal = -direction;

    for (int axis = 0; axis < 3; ++axis) {
        const float origin = axis == 0 ? ray.origin.x : (axis == 1 ? ray.origin.y : ray.origin.z);
        const float dir = axis == 0 ? direction.x : (axis == 1 ? direction.y : direction.z);
        const float minValue = axis == 0 ? minimum.x : (axis == 1 ? minimum.y : minimum.z);
        const float maxValue = axis == 0 ? maximum.x : (axis == 1 ? maximum.y : maximum.z);
        if (std::abs(dir) <= 1e-8f) {
            if (origin < minValue || origin > maxValue) {
                return false;
            }
            continue;
        }

        float first = (minValue - origin) / dir;
        float second = (maxValue - origin) / dir;
        float normalSign = -1.0f;
        if (first > second) {
            std::swap(first, second);
            normalSign = 1.0f;
        }
        if (first > nearDistance) {
            nearDistance = first;
            nearNormal = axis == 0 ? Math::Vector3{normalSign, 0.0f, 0.0f}
                       : axis == 1 ? Math::Vector3{0.0f, normalSign, 0.0f}
                                   : Math::Vector3{0.0f, 0.0f, normalSign};
        }
        farDistance = std::min(farDistance, second);
        if (nearDistance > farDistance) {
            return false;
        }
    }

    outHit.hit = true;
    outHit.distance = nearDistance;
    outHit.point = ray.origin + direction * nearDistance;
    outHit.normal = nearNormal;
    return true;
}

} // namespace Sharp::Collision
