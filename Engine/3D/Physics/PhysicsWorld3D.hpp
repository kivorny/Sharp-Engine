#pragma once

#include "Engine/3D/Physics/Collision3D.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace Sharp::Physics {

enum class BodyType3D {
    Static,
    Dynamic,
    Kinematic
};

class RigidBody3D {
public:
    Math::Vector3 position{0.0f, 0.0f, 0.0f};
    Math::Vector3 velocity{0.0f, 0.0f, 0.0f};
    float radius = 0.5f;
    float restitution = 0.0f;
    float friction = 0.5f;
    float linearDamping = 0.0f;
    bool enabled = true;

    explicit RigidBody3D(BodyType3D bodyType = BodyType3D::Dynamic) noexcept
        : type(bodyType) {}

    [[nodiscard]] BodyType3D GetType() const noexcept { return type; }
    void SetType(BodyType3D bodyType) noexcept { type = bodyType; }
    void SetMass(float value) noexcept;
    [[nodiscard]] float GetMass() const noexcept { return mass; }
    [[nodiscard]] float GetInverseMass() const noexcept;
    [[nodiscard]] Collision::SphereCollider3D GetCollider() const noexcept;

    void ApplyForce(const Math::Vector3& force) noexcept;
    void ApplyImpulse(const Math::Vector3& impulse) noexcept;
    void ClearForces() noexcept { accumulatedForce = Math::Vector3::Zero; }

private:
    friend class PhysicsWorld3D;

    BodyType3D type;
    float mass = 1.0f;
    Math::Vector3 accumulatedForce{0.0f, 0.0f, 0.0f};
};

class PhysicsWorld3D {
public:
    Math::Vector3 gravity{0.0f, -9.81f, 0.0f};

    PhysicsWorld3D() = default;
    explicit PhysicsWorld3D(const Math::Vector3& worldGravity) noexcept : gravity(worldGravity) {}

    [[nodiscard]] std::shared_ptr<RigidBody3D> CreateBody(
        BodyType3D type = BodyType3D::Dynamic);
    void AddBody(std::shared_ptr<RigidBody3D> body);
    void RemoveBody(const std::shared_ptr<RigidBody3D>& body);
    void Clear() noexcept;

    [[nodiscard]] const std::vector<std::shared_ptr<RigidBody3D>>& GetBodies() const noexcept {
        return bodies;
    }

    void SetFixedTimeStep(float seconds) noexcept;
    [[nodiscard]] float GetFixedTimeStep() const noexcept { return fixedTimeStep; }
    void SetMaxSubSteps(int count) noexcept;
    [[nodiscard]] int GetMaxSubSteps() const noexcept { return maxSubSteps; }
    void SetGroundPlane(float height) noexcept;
    void ClearGroundPlane() noexcept { groundPlaneEnabled = false; }

    void Step(float deltaTime);

    std::function<void(RigidBody3D&, RigidBody3D&, const Collision::CollisionManifold3D&)>
        onCollision;

private:
    std::vector<std::shared_ptr<RigidBody3D>> bodies;
    float fixedTimeStep = 1.0f / 60.0f;
    float accumulator = 0.0f;
    int maxSubSteps = 8;
    float groundHeight = 0.0f;
    bool groundPlaneEnabled = true;

    void SimulateStep(float deltaTime);
};

} // namespace Sharp::Physics

namespace Sharp {
using Physics::BodyType3D;
using Physics::PhysicsWorld3D;
using Physics::RigidBody3D;
}
