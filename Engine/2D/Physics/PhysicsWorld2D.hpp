#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Physics/RigidBody2D.hpp"
#include "Engine/2D/Collision/Collision2D.hpp"
#include <vector>
#include <memory>
#include <functional>

namespace Sharp::Physics {

struct CollisionPair2D {
    std::shared_ptr<RigidBody2D> bodyA;
    std::shared_ptr<RigidBody2D> bodyB;
    Collision::CollisionManifold2D manifold;
};

class PhysicsWorld2D {
public:
    Math::Vector2 gravity{0.0f, -9.81f};
    int velocityIterations = 6;
    int positionIterations = 2;

    PhysicsWorld2D() = default;
    explicit PhysicsWorld2D(const Math::Vector2& g) : gravity(g) {}

    std::shared_ptr<RigidBody2D> CreateBody(BodyType2D type = BodyType2D::Dynamic);
    void AddBody(std::shared_ptr<RigidBody2D> body);
    void RemoveBody(std::shared_ptr<RigidBody2D> body);
    void Clear();

    [[nodiscard]] const std::vector<std::shared_ptr<RigidBody2D>>& GetBodies() const { return bodies; }

    void Step(float dt);

    // Queries
    bool Raycast(const Collision::Ray2D& ray, Collision::RaycastHit2D& outHit, std::shared_ptr<RigidBody2D>& outBody) const;
    std::vector<std::shared_ptr<RigidBody2D>> QueryAABB(const Collision::AABB& aabb) const;

    // Callbacks
    std::function<void(RigidBody2D&, RigidBody2D&, const Collision::CollisionManifold2D&)> onCollisionEnter;

private:
    std::vector<std::shared_ptr<RigidBody2D>> bodies;

    void IntegrateForces(float dt);
    void DetectCollisions(std::vector<CollisionPair2D>& pairs);
    void SolveVelocities(std::vector<CollisionPair2D>& pairs);
    void SolvePositions(std::vector<CollisionPair2D>& pairs);
    void IntegrateVelocities(float dt);
};

} // namespace Sharp::Physics
