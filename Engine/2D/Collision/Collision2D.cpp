#include "Engine/2D/Collision/Collision2D.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Sharp::Collision {

static void ProjectVertices(const std::array<Math::Vector2, 4>& vertices, const Math::Vector2& axis, float& min, float& max) {
    min = vertices[0].Dot(axis);
    max = min;
    for (size_t i = 1; i < 4; ++i) {
        float p = vertices[i].Dot(axis);
        if (p < min) min = p;
        if (p > max) max = p;
    }
}

CollisionManifold2D Collision2D::TestCircleVsCircle(const CircleCollider2D& a, const CircleCollider2D& b) {
    CollisionManifold2D manifold;
    Math::Vector2 posA = a.center + a.offset;
    Math::Vector2 posB = b.center + b.offset;

    Math::Vector2 delta = posB - posA;
    float distSq = delta.LengthSquared();
    float totalRadius = a.radius + b.radius;

    if (distSq > totalRadius * totalRadius) {
        manifold.hasCollision = false;
        return manifold;
    }

    float dist = std::sqrt(distSq);
    manifold.hasCollision = true;

    if (dist > 1e-6f) {
        manifold.normal = delta / dist;
        manifold.penetrationDepth = totalRadius - dist;
    } else {
        manifold.normal = Math::Vector2(1.0f, 0.0f);
        manifold.penetrationDepth = totalRadius;
    }

    ContactPoint2D cp;
    cp.position = posA + manifold.normal * a.radius;
    cp.penetration = manifold.penetrationDepth;
    manifold.contacts.push_back(cp);

    return manifold;
}

CollisionManifold2D Collision2D::TestBoxVsBox(const BoxCollider2D& a, const BoxCollider2D& b) {
    CollisionManifold2D manifold;
    manifold.hasCollision = false;

    auto vertsA = a.GetVertices();
    auto vertsB = b.GetVertices();

    auto axesA = a.GetAxes();
    auto axesB = b.GetAxes();

    std::array<Math::Vector2, 4> axes = { axesA[0], axesA[1], axesB[0], axesB[1] };

    float minOverlap = std::numeric_limits<float>::max();
    Math::Vector2 bestAxis{0.0f, 0.0f};

    Math::Vector2 posA = a.center + a.offset;
    Math::Vector2 posB = b.center + b.offset;

    for (const auto& axis : axes) {
        float minA, maxA;
        float minB, maxB;
        ProjectVertices(vertsA, axis, minA, maxA);
        ProjectVertices(vertsB, axis, minB, maxB);

        if (maxA < minB || maxB < minA) {
            // Separating axis found!
            return manifold;
        }

        float overlap = std::min(maxA, maxB) - std::max(minA, minB);
        if (overlap < minOverlap) {
            minOverlap = overlap;
            bestAxis = axis;
        }
    }

    // Ensure normal points from A to B
    if ((posB - posA).Dot(bestAxis) < 0.0f) {
        bestAxis = -bestAxis;
    }

    manifold.hasCollision = true;
    manifold.normal = bestAxis;
    manifold.penetrationDepth = minOverlap;

    // Contact point approximation: midway between centers along normal
    ContactPoint2D cp;
    cp.position = (posA + posB) * 0.5f;
    cp.penetration = minOverlap;
    manifold.contacts.push_back(cp);

    return manifold;
}

CollisionManifold2D Collision2D::TestCircleVsBox(const CircleCollider2D& circle, const BoxCollider2D& box) {
    CollisionManifold2D manifold;
    Math::Vector2 circlePos = circle.center + circle.offset;
    Math::Vector2 boxPos = box.center + box.offset;

    // Transform circle center into box's local space
    Math::Vector2 localCircle = circlePos - boxPos;
    localCircle = localCircle.Rotated(-box.rotation);

    Math::Vector2 halfBox = box.HalfSize();

    // Find closest point in box local space
    Math::Vector2 closestLocal(
        std::clamp(localCircle.x, -halfBox.x, halfBox.x),
        std::clamp(localCircle.y, -halfBox.y, halfBox.y)
    );

    Math::Vector2 delta = localCircle - closestLocal;
    float distSq = delta.LengthSquared();

    if (distSq > circle.radius * circle.radius) {
        manifold.hasCollision = false;
        return manifold;
    }

    float dist = std::sqrt(distSq);
    manifold.hasCollision = true;

    Math::Vector2 localNormal;
    if (dist > 1e-6f) {
        localNormal = delta / dist;
        manifold.penetrationDepth = circle.radius - dist;
    } else {
        // Circle center is inside box: find closest edge
        float dx = halfBox.x - std::abs(localCircle.x);
        float dy = halfBox.y - std::abs(localCircle.y);
        if (dx < dy) {
            localNormal = Math::Vector2(localCircle.x < 0.0f ? -1.0f : 1.0f, 0.0f);
            manifold.penetrationDepth = circle.radius + dx;
        } else {
            localNormal = Math::Vector2(0.0f, localCircle.y < 0.0f ? -1.0f : 1.0f);
            manifold.penetrationDepth = circle.radius + dy;
        }
    }

    // Convert local normal to world space (pointing from circle to box)
    Math::Vector2 worldNormal = (-localNormal).Rotated(box.rotation);
    manifold.normal = worldNormal;

    ContactPoint2D cp;
    cp.position = boxPos + closestLocal.Rotated(box.rotation);
    cp.penetration = manifold.penetrationDepth;
    manifold.contacts.push_back(cp);

    return manifold;
}

CollisionManifold2D Collision2D::TestBoxVsCircle(const BoxCollider2D& box, const CircleCollider2D& circle) {
    CollisionManifold2D manifold = TestCircleVsBox(circle, box);
    if (manifold.hasCollision) {
        manifold.normal = -manifold.normal; // invert so it points box -> circle
    }
    return manifold;
}

CollisionManifold2D Collision2D::TestCollision(const Collider2D& a, const Collider2D& b) {
    if (a.GetType() == ColliderType2D::Circle && b.GetType() == ColliderType2D::Circle) {
        return TestCircleVsCircle(static_cast<const CircleCollider2D&>(a), static_cast<const CircleCollider2D&>(b));
    }
    if (a.GetType() == ColliderType2D::Box && b.GetType() == ColliderType2D::Box) {
        return TestBoxVsBox(static_cast<const BoxCollider2D&>(a), static_cast<const BoxCollider2D&>(b));
    }
    if (a.GetType() == ColliderType2D::Circle && b.GetType() == ColliderType2D::Box) {
        return TestCircleVsBox(static_cast<const CircleCollider2D&>(a), static_cast<const BoxCollider2D&>(b));
    }
    if (a.GetType() == ColliderType2D::Box && b.GetType() == ColliderType2D::Circle) {
        return TestBoxVsCircle(static_cast<const BoxCollider2D&>(a), static_cast<const CircleCollider2D&>(b));
    }
    return CollisionManifold2D{};
}

bool Collision2D::RaycastCircle(const Ray2D& ray, const CircleCollider2D& circle, RaycastHit2D& outHit) {
    Math::Vector2 circlePos = circle.center + circle.offset;
    Math::Vector2 m = ray.origin - circlePos;
    float b = m.Dot(ray.direction);
    float c = m.Dot(m) - circle.radius * circle.radius;

    // Ray origin outside circle and pointing away
    if (c > 0.0f && b > 0.0f) return false;

    float discr = b * b - c;
    if (discr < 0.0f) return false;

    float t = -b - std::sqrt(discr);
    if (t < 0.0f) t = 0.0f; // Inside circle
    if (t > ray.maxDistance) return false;

    outHit.hit = true;
    outHit.distance = t;
    outHit.fraction = t / ray.maxDistance;
    outHit.point = ray.GetPoint(t);
    outHit.normal = (outHit.point - circlePos).Normalized();
    return true;
}

bool Collision2D::RaycastAABB(const Ray2D& ray, const AABB& aabb, RaycastHit2D& outHit) {
    float tmin = 0.0f;
    float tmax = ray.maxDistance;
    Math::Vector2 hitNormal{0.0f, 0.0f};

    // X axis
    if (std::abs(ray.direction.x) < 1e-8f) {
        if (ray.origin.x < aabb.min.x || ray.origin.x > aabb.max.x) return false;
    } else {
        float invD = 1.0f / ray.direction.x;
        float t1 = (aabb.min.x - ray.origin.x) * invD;
        float t2 = (aabb.max.x - ray.origin.x) * invD;
        Math::Vector2 n1(-1.0f, 0.0f);
        Math::Vector2 n2(1.0f, 0.0f);
        if (t1 > t2) {
            std::swap(t1, t2);
            std::swap(n1, n2);
        }
        if (t1 > tmin) {
            tmin = t1;
            hitNormal = n1;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }

    // Y axis
    if (std::abs(ray.direction.y) < 1e-8f) {
        if (ray.origin.y < aabb.min.y || ray.origin.y > aabb.max.y) return false;
    } else {
        float invD = 1.0f / ray.direction.y;
        float t1 = (aabb.min.y - ray.origin.y) * invD;
        float t2 = (aabb.max.y - ray.origin.y) * invD;
        Math::Vector2 n1(0.0f, -1.0f);
        Math::Vector2 n2(0.0f, 1.0f);
        if (t1 > t2) {
            std::swap(t1, t2);
            std::swap(n1, n2);
        }
        if (t1 > tmin) {
            tmin = t1;
            hitNormal = n1;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }

    outHit.hit = true;
    outHit.distance = tmin;
    outHit.fraction = tmin / ray.maxDistance;
    outHit.point = ray.GetPoint(tmin);
    outHit.normal = hitNormal;
    return true;
}

bool Collision2D::RaycastBox(const Ray2D& ray, const BoxCollider2D& box, RaycastHit2D& outHit) {
    // Transform ray to box local coordinates
    Math::Vector2 boxPos = box.center + box.offset;
    Math::Vector2 localOrigin = (ray.origin - boxPos).Rotated(-box.rotation);
    Math::Vector2 localDir = ray.direction.Rotated(-box.rotation);

    Ray2D localRay(localOrigin, localDir, ray.maxDistance);
    Math::Vector2 half = box.HalfSize();
    AABB localAABB{-half, half};

    if (RaycastAABB(localRay, localAABB, outHit)) {
        outHit.point = ray.GetPoint(outHit.distance);
        outHit.normal = outHit.normal.Rotated(box.rotation);
        return true;
    }
    return false;
}

} // namespace Sharp::Collision
