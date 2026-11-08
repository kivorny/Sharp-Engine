#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include <array>
#include <vector>

namespace Sharp::Collision {

enum class ColliderType2D {
    Circle,
    Box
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

} // namespace Sharp::Collision
