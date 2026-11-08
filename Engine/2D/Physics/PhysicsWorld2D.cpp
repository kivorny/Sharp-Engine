#include "Engine/2D/Physics/PhysicsWorld2D.hpp"
#include <algorithm>
#include <cmath>

namespace Sharp::Physics {

std::shared_ptr<RigidBody2D> PhysicsWorld2D::CreateBody(BodyType2D type) {
    auto body = std::make_shared<RigidBody2D>(type);
    bodies.push_back(body);
    return body;
}

void PhysicsWorld2D::AddBody(std::shared_ptr<RigidBody2D> body) {
    if (std::find(bodies.begin(), bodies.end(), body) == bodies.end()) {
        bodies.push_back(body);
    }
}

void PhysicsWorld2D::RemoveBody(std::shared_ptr<RigidBody2D> body) {
    if (!body) return;
    uint32_t targetId = body->GetId();

    // Trigger onCollisionExit / onTriggerExit for any pairs involving this body
    for (auto it = activePairs.begin(); it != activePairs.end(); ) {
        if (it->first.bodyAId == targetId || it->first.bodyBId == targetId) {
            auto bA = it->second.bodyA.lock();
            auto bB = it->second.bodyB.lock();
            if (bA && bB) {
                if (it->second.isTrigger) {
                    if (onTriggerExit) onTriggerExit(*bA, *bB);
                } else {
                    if (onCollisionExit) onCollisionExit(*bA, *bB);
                }
            }
            it = activePairs.erase(it);
        } else {
            ++it;
        }
    }

    auto it = std::find(bodies.begin(), bodies.end(), body);
    if (it != bodies.end()) {
        bodies.erase(it);
    }
}

void PhysicsWorld2D::Clear() {
    for (const auto& [pairKey, state] : activePairs) {
        auto bA = state.bodyA.lock();
        auto bB = state.bodyB.lock();
        if (bA && bB) {
            if (state.isTrigger) {
                if (onTriggerExit) onTriggerExit(*bA, *bB);
            } else {
                if (onCollisionExit) onCollisionExit(*bA, *bB);
            }
        }
    }
    activePairs.clear();
    bodies.clear();
}

void PhysicsWorld2D::IntegrateForces(float dt) {
    for (auto& body : bodies) {
        if (body->type != BodyType2D::Dynamic) continue;

        // Apply gravity
        body->linearVelocity += gravity * body->gravityScale * dt;

        // Apply external forces and torques
        body->linearVelocity += body->force * body->GetInvMass() * dt;
        body->angularVelocity += body->torque * body->GetInvInertia() * dt;

        // Apply damping
        body->linearVelocity *= std::clamp(1.0f - body->linearDamping * dt, 0.0f, 1.0f);
        body->angularVelocity *= std::clamp(1.0f - body->angularDamping * dt, 0.0f, 1.0f);

        body->ClearForces();
    }
}

void PhysicsWorld2D::DetectCollisions(std::vector<CollisionPair2D>& pairs) {
    std::unordered_map<BodyIdPair, PairState, BodyIdPairHash> currentPairs;

    broadphase.Clear();
    std::unordered_map<uint32_t, std::shared_ptr<RigidBody2D>> bodyMap;

    for (auto& body : bodies) {
        if (!body->collider) continue;
        body->UpdateColliderTransform();
        bodyMap[body->GetId()] = body;
        broadphase.Insert(body->GetId(), body->collider->GetBoundingBox(), body->type == BodyType2D::Static);
    }

    auto candidatePairs = broadphase.ComputeOverlappingPairs();

    for (const auto& candidate : candidatePairs) {
        auto itA = bodyMap.find(candidate.idA);
        auto itB = bodyMap.find(candidate.idB);
        if (itA == bodyMap.end() || itB == bodyMap.end()) continue;

        auto& bodyA = itA->second;
        auto& bodyB = itB->second;

        // Narrowphase SAT test
        auto manifold = Collision::Collision2D::TestCollision(*bodyA->collider, *bodyB->collider);
        if (manifold.hasCollision) {
            bool isTrigger = bodyA->collider->isTrigger || bodyB->collider->isTrigger;
            uint32_t idA = bodyA->GetId();
            uint32_t idB = bodyB->GetId();
            if (idA > idB) std::swap(idA, idB);
            BodyIdPair pairKey{idA, idB};

            currentPairs[pairKey] = PairState{bodyA, bodyB, isTrigger};

            bool wasActive = activePairs.find(pairKey) != activePairs.end();

            if (isTrigger) {
                if (!wasActive) {
                    if (onTriggerEnter) onTriggerEnter(*bodyA, *bodyB, manifold);
                } else {
                    if (onTriggerStay) onTriggerStay(*bodyA, *bodyB, manifold);
                }
            } else {
                pairs.push_back({bodyA, bodyB, manifold});
                if (!wasActive) {
                    if (onCollisionEnter) onCollisionEnter(*bodyA, *bodyB, manifold);
                } else {
                    if (onCollisionStay) onCollisionStay(*bodyA, *bodyB, manifold);
                }
            }
        }
    }

    // Process Exit events for pairs that are no longer colliding
    for (const auto& [pairKey, state] : activePairs) {
        if (currentPairs.find(pairKey) == currentPairs.end()) {
            auto bA = state.bodyA.lock();
            auto bB = state.bodyB.lock();
            if (bA && bB) {
                if (state.isTrigger) {
                    if (onTriggerExit) onTriggerExit(*bA, *bB);
                } else {
                    if (onCollisionExit) onCollisionExit(*bA, *bB);
                }
            }
        }
    }

    activePairs = std::move(currentPairs);
}

void PhysicsWorld2D::SolveVelocities(std::vector<CollisionPair2D>& pairs) {
    for (int iter = 0; iter < velocityIterations; ++iter) {
        for (auto& pair : pairs) {
            auto& a = pair.bodyA;
            auto& b = pair.bodyB;
            const auto& normal = pair.manifold.normal;

            float invMassA = a->GetInvMass();
            float invMassB = b->GetInvMass();
            float invInertiaA = a->GetInvInertia();
            float invInertiaB = b->GetInvInertia();

            float restitution = std::max(a->material.restitution, b->material.restitution);
            float friction = std::sqrt(a->material.friction * b->material.friction);

            for (const auto& contact : pair.manifold.contacts) {
                Math::Vector2 rA = contact.position - a->position;
                Math::Vector2 rB = contact.position - b->position;

                // Relative velocity at contact point
                Math::Vector2 vA = a->linearVelocity + Math::Vector2(-a->angularVelocity * rA.y, a->angularVelocity * rA.x);
                Math::Vector2 vB = b->linearVelocity + Math::Vector2(-b->angularVelocity * rB.y, b->angularVelocity * rB.x);
                Math::Vector2 relVel = vB - vA;

                float velAlongNormal = relVel.Dot(normal);

                // Do not resolve if velocities are separating
                if (velAlongNormal > 0.0f) continue;

                float rACrossN = rA.Cross(normal);
                float rBCrossN = rB.Cross(normal);
                float invMassSum = invMassA + invMassB + (rACrossN * rACrossN) * invInertiaA + (rBCrossN * rBCrossN) * invInertiaB;

                if (invMassSum < 1e-6f) continue;

                // Normal impulse
                float j = -(1.0f + restitution) * velAlongNormal / invMassSum;
                j /= static_cast<float>(pair.manifold.contacts.size());

                Math::Vector2 impulse = normal * j;
                a->ApplyImpulseAtPoint(-impulse, contact.position);
                b->ApplyImpulseAtPoint(impulse, contact.position);

                // Tangent impulse (friction)
                vA = a->linearVelocity + Math::Vector2(-a->angularVelocity * rA.y, a->angularVelocity * rA.x);
                vB = b->linearVelocity + Math::Vector2(-b->angularVelocity * rB.y, b->angularVelocity * rB.x);
                relVel = vB - vA;

                Math::Vector2 tangent = relVel - normal * relVel.Dot(normal);
                if (tangent.LengthSquared() > 1e-6f) {
                    tangent = tangent.Normalized();
                    float rACrossT = rA.Cross(tangent);
                    float rBCrossT = rB.Cross(tangent);
                    float invMassSumT = invMassA + invMassB + (rACrossT * rACrossT) * invInertiaA + (rBCrossT * rBCrossT) * invInertiaB;

                    if (invMassSumT > 1e-6f) {
                        float jt = -relVel.Dot(tangent) / invMassSumT;
                        jt /= static_cast<float>(pair.manifold.contacts.size());

                        // Coulomb's law
                        float maxJt = friction * j;
                        jt = std::clamp(jt, -maxJt, maxJt);

                        Math::Vector2 frictionImpulse = tangent * jt;
                        a->ApplyImpulseAtPoint(-frictionImpulse, contact.position);
                        b->ApplyImpulseAtPoint(frictionImpulse, contact.position);
                    }
                }
            }
        }
    }
}

void PhysicsWorld2D::SolvePositions(std::vector<CollisionPair2D>& pairs) {
    const float slop = 0.01f;
    const float percent = 0.4f;

    for (int iter = 0; iter < positionIterations; ++iter) {
        for (auto& pair : pairs) {
            auto& a = pair.bodyA;
            auto& b = pair.bodyB;
            float invMassA = a->GetInvMass();
            float invMassB = b->GetInvMass();
            float totalInvMass = invMassA + invMassB;

            if (totalInvMass < 1e-6f) continue;

            float correctionMagnitude = std::max(pair.manifold.penetrationDepth - slop, 0.0f) / totalInvMass * percent;
            Math::Vector2 correction = pair.manifold.normal * correctionMagnitude;

            if (a->type == BodyType2D::Dynamic) {
                a->position -= correction * invMassA;
            }
            if (b->type == BodyType2D::Dynamic) {
                b->position += correction * invMassB;
            }
        }
    }
}

void PhysicsWorld2D::IntegrateVelocities(float dt) {
    for (auto& body : bodies) {
        if (body->type == BodyType2D::Static) continue;

        body->position += body->linearVelocity * dt;
        body->rotation += body->angularVelocity * dt;
        body->UpdateColliderTransform();
    }
}

void PhysicsWorld2D::Step(float dt) {
    if (dt <= 0.0f) return;

    IntegrateForces(dt);

    std::vector<CollisionPair2D> pairs;
    DetectCollisions(pairs);

    SolveVelocities(pairs);
    SolvePositions(pairs);

    IntegrateVelocities(dt);
}

bool PhysicsWorld2D::Raycast(const Collision::Ray2D& ray, Collision::RaycastHit2D& outHit, std::shared_ptr<RigidBody2D>& outBody) const {
    bool hasHit = false;
    float closestDist = ray.maxDistance;

    for (const auto& body : bodies) {
        if (!body->collider) continue;

        Collision::RaycastHit2D hit;
        bool didHit = false;

        if (body->collider->GetType() == Collision::ColliderType2D::Circle) {
            auto circle = std::static_pointer_cast<Collision::CircleCollider2D>(body->collider);
            didHit = Collision::Collision2D::RaycastCircle(ray, *circle, hit);
        } else if (body->collider->GetType() == Collision::ColliderType2D::Box) {
            auto box = std::static_pointer_cast<Collision::BoxCollider2D>(body->collider);
            didHit = Collision::Collision2D::RaycastBox(ray, *box, hit);
        } else if (body->collider->GetType() == Collision::ColliderType2D::Capsule) {
            auto capsule = std::static_pointer_cast<Collision::CapsuleCollider2D>(body->collider);
            didHit = Collision::Collision2D::RaycastCapsule(ray, *capsule, hit);
        }

        if (didHit && hit.distance < closestDist) {
            closestDist = hit.distance;
            outHit = hit;
            outBody = body;
            hasHit = true;
        }
    }

    return hasHit;
}

std::vector<std::shared_ptr<RigidBody2D>> PhysicsWorld2D::QueryAABB(const Collision::AABB& aabb) const {
    std::vector<std::shared_ptr<RigidBody2D>> result;
    for (const auto& body : bodies) {
        if (body->collider && body->collider->GetBoundingBox().Overlaps(aabb)) {
            result.push_back(body);
        }
    }
    return result;
}

} // namespace Sharp::Physics
