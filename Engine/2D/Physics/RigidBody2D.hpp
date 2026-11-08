#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Collision/Collider2D.hpp"
#include "Engine/2D/Physics/PhysicsMaterial2D.hpp"
#include <memory>

namespace Sharp::Physics {

enum class BodyType2D {
    Static,     // Immovable, infinite mass
    Kinematic,  // Moves via velocity only, infinite mass, ignores forces
    Dynamic     // Full physics simulation
};

class RigidBody2D {
public:
    BodyType2D type = BodyType2D::Dynamic;

    Math::Vector2 position{0.0f, 0.0f};
    float rotation = 0.0f; // radians

    Math::Vector2 linearVelocity{0.0f, 0.0f};
    float angularVelocity = 0.0f; // radians/sec

    Math::Vector2 force{0.0f, 0.0f};
    float torque = 0.0f;

    float linearDamping = 0.05f;
    float angularDamping = 0.05f;
    float gravityScale = 1.0f;

    bool fixedRotation = false;

    PhysicsMaterial2D material;
    std::shared_ptr<Collision::Collider2D> collider;

    RigidBody2D() : mass(1.0f), invMass(1.0f), inertia(1.0f), invInertia(1.0f) {}
    explicit RigidBody2D(BodyType2D bodyType) : type(bodyType) {
        SetMass(1.0f);
        if (type == BodyType2D::Static || type == BodyType2D::Kinematic) {
            invMass = 0.0f;
            invInertia = 0.0f;
        }
    }

    void SetMass(float m);
    [[nodiscard]] float GetMass() const { return mass; }
    [[nodiscard]] float GetInvMass() const {
        return (type == BodyType2D::Dynamic) ? invMass : 0.0f;
    }

    void SetInertia(float i);
    [[nodiscard]] float GetInertia() const { return inertia; }
    [[nodiscard]] float GetInvInertia() const {
        if (fixedRotation || type != BodyType2D::Dynamic) return 0.0f;
        return invInertia;
    }

    void ApplyForce(const Math::Vector2& f);
    void ApplyForceAtPoint(const Math::Vector2& f, const Math::Vector2& point);
    void ApplyImpulse(const Math::Vector2& impulse);
    void ApplyImpulseAtPoint(const Math::Vector2& impulse, const Math::Vector2& point);
    void ApplyTorque(float t);
    void ClearForces();

    void UpdateColliderTransform();

private:
    float mass = 1.0f;
    float invMass = 1.0f;
    float inertia = 1.0f;
    float invInertia = 1.0f;
};

} // namespace Sharp::Physics
