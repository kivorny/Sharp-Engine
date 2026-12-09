#include "Engine/3D/Physics/PhysicsWorld3D.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Sharp::Physics {

namespace {

bool IsFinite(const Math::Vector3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

float SafeNonNegative(float value) {
    return std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

} // namespace

void RigidBody3D::SetMass(float value) noexcept {
    if (std::isfinite(value) && value > 1e-6f) {
        mass = value;
    }
}

float RigidBody3D::GetInverseMass() const noexcept {
    return type == BodyType3D::Dynamic && std::isfinite(mass) && mass > 1e-6f
        ? 1.0f / mass : 0.0f;
}

Collision::SphereCollider3D RigidBody3D::GetCollider() const noexcept {
    return {position, SafeNonNegative(radius)};
}

void RigidBody3D::ApplyForce(const Math::Vector3& force) noexcept {
    if (type == BodyType3D::Dynamic && IsFinite(force)) {
        accumulatedForce += force;
    }
}

void RigidBody3D::ApplyImpulse(const Math::Vector3& impulse) noexcept {
    if (type == BodyType3D::Dynamic && IsFinite(impulse)) {
        velocity += impulse * GetInverseMass();
    }
}

std::shared_ptr<RigidBody3D> PhysicsWorld3D::CreateBody(BodyType3D type) {
    auto body = std::make_shared<RigidBody3D>(type);
    AddBody(body);
    return body;
}

void PhysicsWorld3D::AddBody(std::shared_ptr<RigidBody3D> body) {
    if (body && std::find(bodies.begin(), bodies.end(), body) == bodies.end()) {
        bodies.push_back(std::move(body));
    }
}

void PhysicsWorld3D::RemoveBody(const std::shared_ptr<RigidBody3D>& body) {
    bodies.erase(std::remove(bodies.begin(), bodies.end(), body), bodies.end());
}

void PhysicsWorld3D::Clear() noexcept {
    bodies.clear();
    accumulator = 0.0f;
}

void PhysicsWorld3D::SetFixedTimeStep(float seconds) noexcept {
    if (std::isfinite(seconds) && seconds > 1e-5f) {
        fixedTimeStep = seconds;
        accumulator = std::min(accumulator, fixedTimeStep);
    }
}

void PhysicsWorld3D::SetMaxSubSteps(int count) noexcept {
    maxSubSteps = std::clamp(count, 1, 64);
}

void PhysicsWorld3D::SetGroundPlane(float height) noexcept {
    if (std::isfinite(height)) {
        groundHeight = height;
        groundPlaneEnabled = true;
    }
}

void PhysicsWorld3D::SetWater(const WaterSurface3D& surface) noexcept {
    if (!IsFinite(surface.flow) || !std::isfinite(surface.height) ||
        !std::isfinite(surface.density) || !std::isfinite(surface.drag) ||
        !std::isfinite(surface.waveHeight) || !std::isfinite(surface.waveSpeed) ||
        !std::isfinite(surface.waveScale)) {
        return;
    }
    water = surface;
    water.density = std::clamp(water.density, 0.0f, 2.0f);
    water.drag = std::clamp(water.drag, 0.0f, 20.0f);
    water.waveHeight = std::max(0.0f, water.waveHeight);
    water.waveSpeed = std::clamp(water.waveSpeed, 0.0f, 8.0f);
    water.waveScale = std::clamp(water.waveScale, 0.05f, 8.0f);
    waterEnabled = true;
}

float PhysicsWorld3D::GetWaterSurfaceHeight(float x, float z) const noexcept {
    if (!waterEnabled || !std::isfinite(x) || !std::isfinite(z)) return water.height;
    const float scale = water.waveScale;
    const float phaseA = (x * 0.72f + z * 0.23f) * scale + waterElapsedTime * water.waveSpeed;
    const float phaseB = (z * 0.71f - x * 0.34f) * scale - waterElapsedTime * water.waveSpeed * 0.73f;
    return water.height +
        std::sin(phaseA) * water.waveHeight * 0.65f +
        std::cos(phaseB) * water.waveHeight * 0.35f;
}

void PhysicsWorld3D::Step(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }

    const float maxFrameTime = fixedTimeStep * static_cast<float>(maxSubSteps);
    accumulator += std::min(deltaTime, maxFrameTime);
    int steps = 0;
    while (accumulator >= fixedTimeStep && steps < maxSubSteps) {
        SimulateStep(fixedTimeStep);
        accumulator -= fixedTimeStep;
        ++steps;
    }
    if (steps == maxSubSteps && accumulator >= fixedTimeStep) {
        accumulator = std::fmod(accumulator, fixedTimeStep);
    }

    if (steps > 0) {
        for (const auto& body : bodies) {
            if (body) body->ClearForces();
        }
    }
}

void PhysicsWorld3D::SimulateStep(float deltaTime) {
    waterElapsedTime += deltaTime;
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) {
            continue;
        }
        const float inverseMass = body->GetInverseMass();
        Math::Vector3 acceleration = gravity + body->accumulatedForce * inverseMass;

        if (waterEnabled) {
            const float radius = SafeNonNegative(body->radius);
            const float surface = GetWaterSurfaceHeight(body->position.x, body->position.z);
            const float lower = body->position.y - radius;
            const float upper = body->position.y + radius;
            float submergedFraction = 0.0f;
            if (upper <= surface) {
                // Totalmente submerso (antes caía aqui em 0: sem empuxo
                // nem arrasto, o corpo atravessava a água até o chão).
                submergedFraction = 1.0f;
            } else if (lower < surface) {
                const float submergedDepth = std::clamp(surface - lower, 0.0f, radius * 2.0f);
                submergedFraction = submergedDepth / std::max(radius * 2.0f, 1e-6f);
            }

            if (submergedFraction > 0.0f) {
                // Empuxo: a água empurra para cima com força proporcional
                // à fração submersa e à densidade da água em relação à do
                // corpo. Com density == water.density o corpo fica neutro
                // quando totalmente submerso; mais leve flutua, mais
                // pesado afunda.
                const float bodyDensity = std::max(body->density, 0.05f);
                acceleration -= gravity * ((water.density / bodyDensity) * submergedFraction);
                const Math::Vector3 relativeFlow = water.flow - body->velocity;
                const float drag = std::clamp(
                    water.drag * submergedFraction, 0.0f, 20.0f);
                acceleration += relativeFlow * drag;
            }

            const bool wasInWater = body->inWater;
            const bool isInWater = submergedFraction > 0.05f;
            if (isInWater != wasInWater) {
                body->inWater = isInWater;
                if (onWaterInteraction) {
                    WaterInteraction3D interaction;
                    interaction.entered = isInWater;
                    interaction.exited = wasInWater;
                    interaction.submergedFraction = submergedFraction;
                    interaction.impactSpeed =
                        std::clamp(std::abs(body->velocity.y), 0.0f, 30.0f);
                    onWaterInteraction(*body, interaction);
                }
            }
        } else if (body->inWater) {
            body->inWater = false;
            if (onWaterInteraction) {
                onWaterInteraction(*body, WaterInteraction3D{
                    false, true, 0.0f, std::clamp(std::abs(body->velocity.y), 0.0f, 30.0f)});
            }
        }

        body->velocity += acceleration * deltaTime;
        const float damping = std::exp(-SafeNonNegative(body->linearDamping) * deltaTime);
        body->velocity *= damping;
        body->position += body->velocity * deltaTime;

        if (!IsFinite(body->position) || !IsFinite(body->velocity)) {
            body->position = Math::Vector3::Zero;
            body->velocity = Math::Vector3::Zero;
        }
    }

    for (size_t i = 0; i < bodies.size(); ++i) {
        const auto& bodyA = bodies[i];
        if (!bodyA || !bodyA->enabled) continue;
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            const auto& bodyB = bodies[j];
            if (!bodyB || !bodyB->enabled ||
                (bodyA->type == BodyType3D::Static && bodyB->type == BodyType3D::Static)) {
                continue;
            }

            const Collision::CollisionManifold3D manifold =
                Collision::Collision3D::TestSphereVsSphere(bodyA->GetCollider(), bodyB->GetCollider());
            if (!manifold.hasCollision) continue;

            const float inverseMassA = bodyA->GetInverseMass();
            const float inverseMassB = bodyB->GetInverseMass();
            const float inverseMassSum = inverseMassA + inverseMassB;
            if (inverseMassSum <= 0.0f) continue;

            const Math::Vector3 relativeVelocity = bodyB->velocity - bodyA->velocity;
            const float normalVelocity = relativeVelocity.Dot(manifold.normal);
            if (normalVelocity < 0.0f) {
                const float restitution = std::min(
                    SafeNonNegative(bodyA->restitution), SafeNonNegative(bodyB->restitution));
                const float impulseMagnitude =
                    -(1.0f + restitution) * normalVelocity / inverseMassSum;
                const Math::Vector3 impulse = manifold.normal * impulseMagnitude;
                bodyA->velocity -= impulse * inverseMassA;
                bodyB->velocity += impulse * inverseMassB;

                const Math::Vector3 afterNormalVelocity = bodyB->velocity - bodyA->velocity;
                const Math::Vector3 tangentVelocity =
                    afterNormalVelocity - manifold.normal * afterNormalVelocity.Dot(manifold.normal);
                const float tangentLength = tangentVelocity.Length();
                if (tangentLength > 1e-6f) {
                    const Math::Vector3 tangent = tangentVelocity / tangentLength;
                    float frictionImpulse = -afterNormalVelocity.Dot(tangent) / inverseMassSum;
                    const float friction = std::sqrt(
                        SafeNonNegative(bodyA->friction) * SafeNonNegative(bodyB->friction));
                    frictionImpulse = std::clamp(
                        frictionImpulse, -impulseMagnitude * friction, impulseMagnitude * friction);
                    const Math::Vector3 frictionVector = tangent * frictionImpulse;
                    bodyA->velocity -= frictionVector * inverseMassA;
                    bodyB->velocity += frictionVector * inverseMassB;
                }
            }

            const float correctionMagnitude =
                std::max(manifold.penetrationDepth - 0.001f, 0.0f) * 0.8f / inverseMassSum;
            const Math::Vector3 correction = manifold.normal * correctionMagnitude;
            bodyA->position -= correction * inverseMassA;
            bodyB->position += correction * inverseMassB;

            if (onCollision) {
                onCollision(*bodyA, *bodyB, manifold);
            }
        }
    }

    if (!groundPlaneEnabled) return;
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) continue;
        const float radius = SafeNonNegative(body->radius);
        const float penetration = groundHeight + radius - body->position.y;
        if (penetration <= 0.0f) continue;

        body->position.y += penetration;
        if (body->velocity.y < 0.0f) {
            body->velocity.y = -body->velocity.y * std::clamp(
                SafeNonNegative(body->restitution), 0.0f, 1.0f);
        }
        const float friction = std::clamp(SafeNonNegative(body->friction) * deltaTime, 0.0f, 1.0f);
        body->velocity.x *= 1.0f - friction;
        body->velocity.z *= 1.0f - friction;
    }
}

} // namespace Sharp::Physics
