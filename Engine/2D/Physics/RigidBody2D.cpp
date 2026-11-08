#include "Engine/2D/Physics/RigidBody2D.hpp"
#include <cstdint>
#include <algorithm>

namespace Sharp::Physics {

uint32_t RigidBody2D::s_NextId = 1;

RigidBody2D::RigidBody2D() : id(s_NextId++), mass(1.0f), invMass(1.0f), inertia(1.0f), invInertia(1.0f) {}

RigidBody2D::RigidBody2D(BodyType2D bodyType) : id(s_NextId++), type(bodyType) {
    SetMass(1.0f);
    if (type == BodyType2D::Static || type == BodyType2D::Kinematic) {
        invMass = 0.0f;
        invInertia = 0.0f;
    }
}

void RigidBody2D::SetMass(float m) {
    mass = std::max(0.0001f, m);
    if (type == BodyType2D::Dynamic) {
        invMass = 1.0f / mass;
    } else {
        invMass = 0.0f;
    }
}

void RigidBody2D::SetInertia(float i) {
    inertia = std::max(0.0001f, i);
    if (type == BodyType2D::Dynamic && !fixedRotation) {
        invInertia = 1.0f / inertia;
    } else {
        invInertia = 0.0f;
    }
}

void RigidBody2D::ApplyForce(const Math::Vector2& f) {
    if (type != BodyType2D::Dynamic) return;
    force += f;
}

void RigidBody2D::ApplyForceAtPoint(const Math::Vector2& f, const Math::Vector2& point) {
    if (type != BodyType2D::Dynamic) return;
    force += f;
    Math::Vector2 r = point - position;
    torque += r.Cross(f);
}

void RigidBody2D::ApplyImpulse(const Math::Vector2& impulse) {
    if (type != BodyType2D::Dynamic) return;
    linearVelocity += impulse * invMass;
}

void RigidBody2D::ApplyImpulseAtPoint(const Math::Vector2& impulse, const Math::Vector2& point) {
    if (type != BodyType2D::Dynamic) return;
    linearVelocity += impulse * invMass;
    if (!fixedRotation) {
        Math::Vector2 r = point - position;
        angularVelocity += r.Cross(impulse) * invInertia;
    }
}

void RigidBody2D::ApplyTorque(float t) {
    if (type != BodyType2D::Dynamic || fixedRotation) return;
    torque += t;
}

void RigidBody2D::ClearForces() {
    force = Math::Vector2::Zero;
    torque = 0.0f;
}

void RigidBody2D::UpdateColliderTransform() {
    if (!collider) return;
    if (collider->GetType() == Collision::ColliderType2D::Circle) {
        auto circle = std::static_pointer_cast<Collision::CircleCollider2D>(collider);
        circle->center = position;
    } else if (collider->GetType() == Collision::ColliderType2D::Box) {
        auto box = std::static_pointer_cast<Collision::BoxCollider2D>(collider);
        box->center = position;
        box->rotation = rotation;
    } else if (collider->GetType() == Collision::ColliderType2D::Capsule) {
        auto capsule = std::static_pointer_cast<Collision::CapsuleCollider2D>(collider);
        capsule->center = position;
        capsule->rotation = rotation;
    } else if (collider->GetType() == Collision::ColliderType2D::Polygon) {
        auto poly = std::static_pointer_cast<Collision::PolygonCollider2D>(collider);
        poly->center = position;
        poly->rotation = rotation;
    }
}

} // namespace Sharp::Physics
