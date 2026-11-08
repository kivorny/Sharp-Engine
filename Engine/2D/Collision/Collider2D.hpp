#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include <array>
#include <vector>

namespace Sharp::Collision {

enum class ColliderType2D {
    Circle,
    Box,
    Capsule,
    Polygon
};

struct AABB {
    Math::Vector2 min;
    Math::Vector2 max;

    [[nodiscard]] bool Overlaps(const AABB& other) const {
        if (max.x < other.min.x || min.x > other.max.x) return false;
        if (max.y < other.min.y || min.y > other.max.y) return false;
        return true;
    }

    [[nodiscard]] bool Contains(const Math::Vector2& point) const {
        return point.x >= min.x && point.x <= max.x &&
               point.y >= min.y && point.y <= max.y;
    }
};

struct Ray2D {
    Math::Vector2 origin{0.0f, 0.0f};
    Math::Vector2 direction{1.0f, 0.0f}; // should be normalized
    float maxDistance = 1000.0f;

    Ray2D() = default;
    Ray2D(const Math::Vector2& orig, const Math::Vector2& dir, float maxDist = 1000.0f)
        : origin(orig), direction(dir.Normalized()), maxDistance(maxDist) {}

    [[nodiscard]] Math::Vector2 GetPoint(float distance) const {
        return origin + direction * distance;
    }
};

class Collider2D {
public:
    virtual ~Collider2D() = default;
    [[nodiscard]] virtual ColliderType2D GetType() const = 0;
    [[nodiscard]] virtual AABB GetBoundingBox() const = 0;

    Math::Vector2 offset{0.0f, 0.0f};
    bool isTrigger = false;
};

class CircleCollider2D : public Collider2D {
public:
    Math::Vector2 center{0.0f, 0.0f};
    float radius = 0.5f;

    CircleCollider2D() = default;
    CircleCollider2D(const Math::Vector2& c, float r) : center(c), radius(r) {}

    [[nodiscard]] ColliderType2D GetType() const override { return ColliderType2D::Circle; }

    [[nodiscard]] AABB GetBoundingBox() const override {
        Math::Vector2 c = center + offset;
        return AABB{
            {c.x - radius, c.y - radius},
            {c.x + radius, c.y + radius}
        };
    }
};

class BoxCollider2D : public Collider2D {
public:
    Math::Vector2 center{0.0f, 0.0f};
    Math::Vector2 size{1.0f, 1.0f}; // full width and height
    float rotation = 0.0f;         // in radians

    BoxCollider2D() = default;
    BoxCollider2D(const Math::Vector2& c, const Math::Vector2& s, float rot = 0.0f)
        : center(c), size(s), rotation(rot) {}

    [[nodiscard]] ColliderType2D GetType() const override { return ColliderType2D::Box; }

    [[nodiscard]] Math::Vector2 HalfSize() const {
        return size * 0.5f;
    }

    [[nodiscard]] std::array<Math::Vector2, 4> GetVertices() const {
        Math::Vector2 pos = center + offset;
        Math::Vector2 half = HalfSize();
        std::array<Math::Vector2, 4> localCorners = {
            Math::Vector2(-half.x, -half.y),
            Math::Vector2( half.x, -half.y),
            Math::Vector2( half.x,  half.y),
            Math::Vector2(-half.x,  half.y)
        };

        std::array<Math::Vector2, 4> worldCorners;
        for (size_t i = 0; i < 4; ++i) {
            worldCorners[i] = pos + localCorners[i].Rotated(rotation);
        }
        return worldCorners;
    }

    [[nodiscard]] std::array<Math::Vector2, 2> GetAxes() const {
        // Normal axes for SAT
        Math::Vector2 u = Math::Vector2(1.0f, 0.0f).Rotated(rotation);
        Math::Vector2 v = Math::Vector2(0.0f, 1.0f).Rotated(rotation);
        return {u, v};
    }

    [[nodiscard]] AABB GetBoundingBox() const override {
        auto vertices = GetVertices();
        Math::Vector2 min = vertices[0];
        Math::Vector2 max = vertices[0];
        for (size_t i = 1; i < 4; ++i) {
            if (vertices[i].x < min.x) min.x = vertices[i].x;
            if (vertices[i].y < min.y) min.y = vertices[i].y;
            if (vertices[i].x > max.x) max.x = vertices[i].x;
            if (vertices[i].y > max.y) max.y = vertices[i].y;
        }
        return AABB{min, max};
    }
};

class CapsuleCollider2D : public Collider2D {
public:
    Math::Vector2 center{0.0f, 0.0f};
    float height = 2.0f; // total height along its local axis
    float radius = 0.5f;
    float rotation = 0.0f; // radians

    CapsuleCollider2D() = default;
    CapsuleCollider2D(const Math::Vector2& c, float h, float r, float rot = 0.0f)
        : center(c), height(std::max(h, 2.0f * r)), radius(r), rotation(rot) {}

    [[nodiscard]] ColliderType2D GetType() const override { return ColliderType2D::Capsule; }

    // Segment endpoints between the centers of the two hemisphere caps
    [[nodiscard]] std::pair<Math::Vector2, Math::Vector2> GetSegment() const {
        float halfSegment = std::max(0.0f, (height * 0.5f) - radius);
        Math::Vector2 dir = Math::Vector2(0.0f, 1.0f).Rotated(rotation);
        Math::Vector2 pos = center + offset;
        return { pos - dir * halfSegment, pos + dir * halfSegment };
    }

    [[nodiscard]] AABB GetBoundingBox() const override {
        auto [p1, p2] = GetSegment();
        Math::Vector2 min(
            std::min(p1.x, p2.x) - radius,
            std::min(p1.y, p2.y) - radius
        );
        Math::Vector2 max(
            std::max(p1.x, p2.x) + radius,
            std::max(p1.y, p2.y) + radius
        );
        return AABB{min, max};
    }
};

class PolygonCollider2D : public Collider2D {
public:
    Math::Vector2 center{0.0f, 0.0f};
    std::vector<Math::Vector2> vertices; // Local CCW convex polygon vertices
    float rotation = 0.0f; // radians

    PolygonCollider2D() = default;
    PolygonCollider2D(const Math::Vector2& c, std::vector<Math::Vector2> verts, float rot = 0.0f)
        : center(c), vertices(std::move(verts)), rotation(rot) {}

    [[nodiscard]] ColliderType2D GetType() const override { return ColliderType2D::Polygon; }

    [[nodiscard]] std::vector<Math::Vector2> GetWorldVertices() const {
        Math::Vector2 pos = center + offset;
        std::vector<Math::Vector2> result(vertices.size());
        for (size_t i = 0; i < vertices.size(); ++i) {
            result[i] = pos + vertices[i].Rotated(rotation);
        }
        return result;
    }

    [[nodiscard]] std::vector<Math::Vector2> GetAxes() const {
        std::vector<Math::Vector2> axes;
        auto worldVerts = GetWorldVertices();
        size_t count = worldVerts.size();
        for (size_t i = 0; i < count; ++i) {
            Math::Vector2 p1 = worldVerts[i];
            Math::Vector2 p2 = worldVerts[(i + 1) % count];
            Math::Vector2 edge = p2 - p1;
            Math::Vector2 normal(-edge.y, edge.x);
            axes.push_back(normal.Normalized());
        }
        return axes;
    }

    [[nodiscard]] AABB GetBoundingBox() const override {
        auto worldVerts = GetWorldVertices();
        if (worldVerts.empty()) {
            return AABB{center + offset, center + offset};
        }
        Math::Vector2 min = worldVerts[0];
        Math::Vector2 max = worldVerts[0];
        for (size_t i = 1; i < worldVerts.size(); ++i) {
            if (worldVerts[i].x < min.x) min.x = worldVerts[i].x;
            if (worldVerts[i].y < min.y) min.y = worldVerts[i].y;
            if (worldVerts[i].x > max.x) max.x = worldVerts[i].x;
            if (worldVerts[i].y > max.y) max.y = worldVerts[i].y;
        }
        return AABB{min, max};
    }
};

} // namespace Sharp::Collision
