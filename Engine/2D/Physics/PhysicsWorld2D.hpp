#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Physics/RigidBody2D.hpp"
#include "Engine/2D/Collision/Collision2D.hpp"
#include "Engine/2D/Collision/SpatialHashGrid2D.hpp"
#include <vector>
#include <memory>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace Sharp::Physics {

struct CollisionPair2D {
    std::shared_ptr<RigidBody2D> bodyA;
    std::shared_ptr<RigidBody2D> bodyB;
    Collision::CollisionManifold2D manifold;
};

struct BodyIdPair {
    uint32_t bodyAId;
    uint32_t bodyBId;

    bool operator==(const BodyIdPair& other) const {
        return bodyAId == other.bodyAId && bodyBId == other.bodyBId;
    }
};

struct BodyIdPairHash {
    std::size_t operator()(const BodyIdPair& pair) const {
        // Cantor pair or boost hash_combine
        return std::hash<uint32_t>()(pair.bodyAId) ^ (std::hash<uint32_t>()(pair.bodyBId) << 16);
    }
};

class PhysicsWorld2D {
public:
    Math::Vector2 gravity{0.0f, -9.81f};
    int velocityIterations = 6;
    int positionIterations = 2;

    void SetBroadphaseCellSize(float size) { broadphase.SetCellSize(size); }
    [[nodiscard]] float GetBroadphaseCellSize() const { return broadphase.GetCellSize(); }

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
    std::function<void(RigidBody2D&, RigidBody2D&, const Collision::CollisionManifold2D&)> onCollisionStay;
    std::function<void(RigidBody2D&, RigidBody2D&)> onCollisionExit;

    std::function<void(RigidBody2D&, RigidBody2D&, const Collision::CollisionManifold2D&)> onTriggerEnter;
    std::function<void(RigidBody2D&, RigidBody2D&, const Collision::CollisionManifold2D&)> onTriggerStay;
    std::function<void(RigidBody2D&, RigidBody2D&)> onTriggerExit;

private:
    std::vector<std::shared_ptr<RigidBody2D>> bodies;
    Collision::SpatialHashGrid2D broadphase;

    // Track active collision pairs for event lifecycles (Enter, Stay, Exit)
    struct PairState {
        std::weak_ptr<RigidBody2D> bodyA;
        std::weak_ptr<RigidBody2D> bodyB;
        bool isTrigger = false;
    };
    std::unordered_map<BodyIdPair, PairState, BodyIdPairHash> activePairs;

    void IntegrateForces(float dt);
    void DetectCollisions(std::vector<CollisionPair2D>& pairs);
    void SolveVelocities(std::vector<CollisionPair2D>& pairs);
    void SolvePositions(std::vector<CollisionPair2D>& pairs);
    void IntegrateVelocities(float dt);
};

} // namespace Sharp::Physics
