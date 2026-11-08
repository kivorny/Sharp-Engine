#pragma once

namespace Sharp::Physics {

struct PhysicsMaterial2D {
    float friction = 0.2f;
    float restitution = 0.0f; // Bounciness (0 = inelastic, 1 = perfectly elastic)
    float density = 1.0f;

    PhysicsMaterial2D() = default;
    PhysicsMaterial2D(float f, float r, float d = 1.0f)
        : friction(f), restitution(r), density(d) {}
};

} // namespace Sharp::Physics
