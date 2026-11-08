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

// Utility: Closest point on a line segment [a, b] to a point p
static Math::Vector2 ClosestPointOnSegment(const Math::Vector2& a, const Math::Vector2& b, const Math::Vector2& p) {
    Math::Vector2 ab = b - a;
    float lenSq = ab.LengthSquared();
    if (lenSq < 1e-6f) return a;
    float t = (p - a).Dot(ab) / lenSq;
    t = std::clamp(t, 0.0f, 1.0f);
    return a + ab * t;
}

// Utility: Closest points between two segments [s1, e1] and [s2, e2]
static void ClosestPointsBetweenSegments(
    const Math::Vector2& s1, const Math::Vector2& e1,
    const Math::Vector2& s2, const Math::Vector2& e2,
    Math::Vector2& outPt1, Math::Vector2& outPt2) {
    Math::Vector2 d1 = e1 - s1;
    Math::Vector2 d2 = e2 - s2;
    Math::Vector2 r = s1 - s2;

    float a = d1.Dot(d1);
    float e = d2.Dot(d2);
    float f = d2.Dot(r);

    float s = 0.0f;
    float t = 0.0f;

    if (a <= 1e-6f && e <= 1e-6f) {
        outPt1 = s1;
        outPt2 = s2;
        return;
    }
    if (a <= 1e-6f) {
        s = 0.0f;
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        float c = d1.Dot(r);
        if (e <= 1e-6f) {
            t = 0.0f;
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            float b = d1.Dot(d2);
            float denom = a * e - b * b;
            if (denom != 0.0f) {
                s = std::clamp((b * f - c * e) / denom, 0.0f, 1.0f);
            } else {
                s = 0.0f;
            }
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    outPt1 = s1 + d1 * s;
    outPt2 = s2 + d2 * t;
}

CollisionManifold2D Collision2D::TestCapsuleVsCircle(const CapsuleCollider2D& capsule, const CircleCollider2D& circle) {
    CollisionManifold2D manifold;
    auto [p1, p2] = capsule.GetSegment();
    Math::Vector2 circlePos = circle.center + circle.offset;

    Math::Vector2 closest = ClosestPointOnSegment(p1, p2, circlePos);
    CircleCollider2D tempCircle(closest, capsule.radius);
    manifold = TestCircleVsCircle(tempCircle, circle);
    return manifold;
}

CollisionManifold2D Collision2D::TestCircleVsCapsule(const CircleCollider2D& circle, const CapsuleCollider2D& capsule) {
    CollisionManifold2D manifold = TestCapsuleVsCircle(capsule, circle);
    if (manifold.hasCollision) {
        manifold.normal = -manifold.normal;
    }
    return manifold;
}

CollisionManifold2D Collision2D::TestCapsuleVsBox(const CapsuleCollider2D& capsule, const BoxCollider2D& box) {
    auto [p1, p2] = capsule.GetSegment();
    Math::Vector2 boxPos = box.center + box.offset;

    // Local space of box
    Math::Vector2 localP1 = (p1 - boxPos).Rotated(-box.rotation);
    Math::Vector2 localP2 = (p2 - boxPos).Rotated(-box.rotation);
    Math::Vector2 half = box.HalfSize();

    // Check closest point on box to segment
    // Test points along segment: p1, p2, and clamping
    Math::Vector2 closestBox(
        std::clamp(localP1.x, -half.x, half.x),
        std::clamp(localP1.y, -half.y, half.y)
    );
    Math::Vector2 closestSeg = ClosestPointOnSegment(localP1, localP2, closestBox);
    closestBox = Math::Vector2(
        std::clamp(closestSeg.x, -half.x, half.x),
        std::clamp(closestSeg.y, -half.y, half.y)
    );
    closestSeg = ClosestPointOnSegment(localP1, localP2, closestBox);

    Math::Vector2 worldClosestSeg = boxPos + closestSeg.Rotated(box.rotation);

    CircleCollider2D tempCircle(worldClosestSeg, capsule.radius);
    return TestCircleVsBox(tempCircle, box);
}

CollisionManifold2D Collision2D::TestBoxVsCapsule(const BoxCollider2D& box, const CapsuleCollider2D& capsule) {
    CollisionManifold2D manifold = TestCapsuleVsBox(capsule, box);
    if (manifold.hasCollision) {
        manifold.normal = -manifold.normal;
    }
    return manifold;
}

CollisionManifold2D Collision2D::TestCapsuleVsCapsule(const CapsuleCollider2D& a, const CapsuleCollider2D& b) {
    auto [a1, a2] = a.GetSegment();
    auto [b1, b2] = b.GetSegment();

    Math::Vector2 ptA, ptB;
    ClosestPointsBetweenSegments(a1, a2, b1, b2, ptA, ptB);

    CircleCollider2D circleA(ptA, a.radius);
    CircleCollider2D circleB(ptB, b.radius);

    return TestCircleVsCircle(circleA, circleB);
}

static void ProjectPolyVertices(const std::vector<Math::Vector2>& vertices, const Math::Vector2& axis, float& min, float& max) {
    if (vertices.empty()) {
        min = max = 0.0f;
        return;
    }
    min = vertices[0].Dot(axis);
    max = min;
    for (size_t i = 1; i < vertices.size(); ++i) {
        float p = vertices[i].Dot(axis);
        if (p < min) min = p;
        if (p > max) max = p;
    }
}

CollisionManifold2D Collision2D::TestPolygonVsPolygon(const PolygonCollider2D& a, const PolygonCollider2D& b) {
    CollisionManifold2D manifold;
    manifold.hasCollision = false;

    auto vertsA = a.GetWorldVertices();
    auto vertsB = b.GetWorldVertices();
    if (vertsA.size() < 3 || vertsB.size() < 3) return manifold;

    auto axesA = a.GetAxes();
    auto axesB = b.GetAxes();

    std::vector<Math::Vector2> axes;
    axes.reserve(axesA.size() + axesB.size());
    axes.insert(axes.end(), axesA.begin(), axesA.end());
    axes.insert(axes.end(), axesB.begin(), axesB.end());

    float minOverlap = std::numeric_limits<float>::max();
    Math::Vector2 bestAxis{0.0f, 0.0f};

    Math::Vector2 posA = a.center + a.offset;
    Math::Vector2 posB = b.center + b.offset;

    for (const auto& axis : axes) {
        float minA, maxA, minB, maxB;
        ProjectPolyVertices(vertsA, axis, minA, maxA);
        ProjectPolyVertices(vertsB, axis, minB, maxB);

        if (maxA < minB || maxB < minA) {
            return manifold;
        }

        float overlap = std::min(maxA, maxB) - std::max(minA, minB);
        if (overlap < minOverlap) {
            minOverlap = overlap;
            bestAxis = axis;
        }
    }

    if ((posB - posA).Dot(bestAxis) < 0.0f) {
        bestAxis = -bestAxis;
    }

    manifold.hasCollision = true;
    manifold.normal = bestAxis;
    manifold.penetrationDepth = minOverlap;

    ContactPoint2D cp;
    cp.position = (posA + posB) * 0.5f;
    cp.penetration = minOverlap;
    manifold.contacts.push_back(cp);

    return manifold;
}

CollisionManifold2D Collision2D::TestPolygonVsCircle(const PolygonCollider2D& poly, const CircleCollider2D& circle) {
    CollisionManifold2D manifold;
    manifold.hasCollision = false;

    auto verts = poly.GetWorldVertices();
    if (verts.size() < 3) return manifold;

    Math::Vector2 circlePos = circle.center + circle.offset;
    auto axes = poly.GetAxes();

    // Also add axis from closest vertex to circle center
    float closestDistSq = std::numeric_limits<float>::max();
    Math::Vector2 closestVert = verts[0];
    for (const auto& v : verts) {
        float dSq = (circlePos - v).LengthSquared();
        if (dSq < closestDistSq) {
            closestDistSq = dSq;
            closestVert = v;
        }
    }

    Math::Vector2 vertAxis = circlePos - closestVert;
    if (vertAxis.LengthSquared() > 1e-6f) {
        axes.push_back(vertAxis.Normalized());
    }

    float minOverlap = std::numeric_limits<float>::max();
    Math::Vector2 bestAxis{0.0f, 0.0f};

    for (const auto& axis : axes) {
        float minA, maxA;
        ProjectPolyVertices(verts, axis, minA, maxA);

        float circleProj = circlePos.Dot(axis);
        float minB = circleProj - circle.radius;
        float maxB = circleProj + circle.radius;

        if (maxA < minB || maxB < minA) {
            return manifold;
        }

        float overlap = std::min(maxA, maxB) - std::max(minA, minB);
        if (overlap < minOverlap) {
            minOverlap = overlap;
            bestAxis = axis;
        }
    }

    Math::Vector2 polyCenter = poly.center + poly.offset;
    if ((circlePos - polyCenter).Dot(bestAxis) < 0.0f) {
        bestAxis = -bestAxis;
    }

    manifold.hasCollision = true;
    manifold.normal = bestAxis;
    manifold.penetrationDepth = minOverlap;

    ContactPoint2D cp;
    cp.position = circlePos - bestAxis * circle.radius;
    cp.penetration = minOverlap;
    manifold.contacts.push_back(cp);

    return manifold;
}

CollisionManifold2D Collision2D::TestCircleVsPolygon(const CircleCollider2D& circle, const PolygonCollider2D& poly) {
    CollisionManifold2D manifold = TestPolygonVsCircle(poly, circle);
    if (manifold.hasCollision) {
        manifold.normal = -manifold.normal;
    }
    return manifold;
}

CollisionManifold2D Collision2D::TestCollision(const Collider2D& a, const Collider2D& b) {
    ColliderType2D typeA = a.GetType();
    ColliderType2D typeB = b.GetType();

    if (typeA == ColliderType2D::Circle && typeB == ColliderType2D::Circle) {
        return TestCircleVsCircle(static_cast<const CircleCollider2D&>(a), static_cast<const CircleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Box && typeB == ColliderType2D::Box) {
        return TestBoxVsBox(static_cast<const BoxCollider2D&>(a), static_cast<const BoxCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Circle && typeB == ColliderType2D::Box) {
        return TestCircleVsBox(static_cast<const CircleCollider2D&>(a), static_cast<const BoxCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Box && typeB == ColliderType2D::Circle) {
        return TestBoxVsCircle(static_cast<const BoxCollider2D&>(a), static_cast<const CircleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Capsule && typeB == ColliderType2D::Circle) {
        return TestCapsuleVsCircle(static_cast<const CapsuleCollider2D&>(a), static_cast<const CircleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Circle && typeB == ColliderType2D::Capsule) {
        return TestCircleVsCapsule(static_cast<const CircleCollider2D&>(a), static_cast<const CapsuleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Capsule && typeB == ColliderType2D::Box) {
        return TestCapsuleVsBox(static_cast<const CapsuleCollider2D&>(a), static_cast<const BoxCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Box && typeB == ColliderType2D::Capsule) {
        return TestBoxVsCapsule(static_cast<const BoxCollider2D&>(a), static_cast<const CapsuleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Capsule && typeB == ColliderType2D::Capsule) {
        return TestCapsuleVsCapsule(static_cast<const CapsuleCollider2D&>(a), static_cast<const CapsuleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Polygon && typeB == ColliderType2D::Polygon) {
        return TestPolygonVsPolygon(static_cast<const PolygonCollider2D&>(a), static_cast<const PolygonCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Polygon && typeB == ColliderType2D::Circle) {
        return TestPolygonVsCircle(static_cast<const PolygonCollider2D&>(a), static_cast<const CircleCollider2D&>(b));
    }
    if (typeA == ColliderType2D::Circle && typeB == ColliderType2D::Polygon) {
        return TestCircleVsPolygon(static_cast<const CircleCollider2D&>(a), static_cast<const PolygonCollider2D&>(b));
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

bool Collision2D::RaycastCapsule(const Ray2D& ray, const CapsuleCollider2D& capsule, RaycastHit2D& outHit) {
    auto [p1, p2] = capsule.GetSegment();

    // Capsule = union of cylinder/rectangle between p1 and p2 (with thickness 2*radius)
    // and two hemispherical caps centered at p1 and p2 with radius.
    bool hasHit = false;
    float closestDist = ray.maxDistance;

    // Test cap circles p1 and p2
    CircleCollider2D cap1(p1, capsule.radius);
    CircleCollider2D cap2(p2, capsule.radius);

    RaycastHit2D hit;
    if (RaycastCircle(ray, cap1, hit) && hit.distance < closestDist) {
        closestDist = hit.distance;
        outHit = hit;
        hasHit = true;
    }
    if (RaycastCircle(ray, cap2, hit) && hit.distance < closestDist) {
        closestDist = hit.distance;
        outHit = hit;
        hasHit = true;
    }

    // Test the body box between p1 and p2
    Math::Vector2 seg = p2 - p1;
    float segLen = seg.Length();
    if (segLen > 1e-6f) {
        Math::Vector2 center = (p1 + p2) * 0.5f;
        float angle = std::atan2(seg.y, seg.x) - (3.14159265358979323846f * 0.5f);
        BoxCollider2D bodyBox(center, Math::Vector2(capsule.radius * 2.0f, segLen), angle);
        if (RaycastBox(ray, bodyBox, hit) && hit.distance < closestDist) {
            closestDist = hit.distance;
            outHit = hit;
            hasHit = true;
        }
    }

    return hasHit;
}

} // namespace Sharp::Collision
