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

void PhysicsWorld3D::AddStaticBox(const Collision::AABBCollider3D& box) {
    if (IsFinite(box.center) && IsFinite(box.halfExtents)) staticBoxes.push_back(box);
}

void PhysicsWorld3D::Clear() noexcept {
    bodies.clear();
    staticBoxes.clear();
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

bool PhysicsWorld3D::IsOverWater(float x, float z) const noexcept {
    if (!waterEnabled) return false;
    return (water.halfWidth <= 0.0f || std::abs(x - water.centerX) <= water.halfWidth) &&
           (water.halfLength <= 0.0f || std::abs(z - water.centerZ) <= water.halfLength);
}

// As MESMAS ondas de Gerstner do kWaterVert (GPURenderer3D.cpp): o objeto
// boia exatamente na onda que aparece na tela. Mudou la, mude aqui.
float PhysicsWorld3D::GetWaterSurfaceHeight(float x, float z) const noexcept {
    if (!waterEnabled || !std::isfinite(x) || !std::isfinite(z)) return water.height;
    struct Wave { float dx, dz, length, amp, speed; };
    static constexpr Wave kWaves[] = {
        { 1.00f,  0.25f, 14.0f, 0.42f,  1.00f}, { 0.70f,  0.80f, 9.0f, 0.26f,  1.07f},
        {-0.35f,  1.00f,  6.3f, 0.16f,  0.93f}, { 0.95f, -0.55f, 4.1f, 0.10f,  1.15f},
        {-0.80f,  0.35f,  2.7f, 0.06f,  1.21f}, { 0.20f, -1.00f, 1.8f, 0.035f, 1.33f}};
    const float H = std::min(water.waveHeight, 2.0f);
    const float steep = std::clamp(water.choppiness, 0.0f, 1.0f) * 0.9f + 0.1f;
    const float cell = std::max(water.halfWidth, water.halfLength) * 2.0f / 128.0f;
    const float targetX = x + water.flow.x * waterElapsedTime * 0.018f;
    const float targetZ = z + water.flow.z * waterElapsedTime * 0.018f;
    float px = targetX, pz = targetZ, height = 0.0f;
    // Gerstner desloca tambem na horizontal: 3 iteracoes acham o ponto de origem.
    for (int iteration = 0; iteration < 3; ++iteration) {
        float offX = 0.0f, offZ = 0.0f;
        height = 0.0f;
        for (const Wave& w : kWaves) {
            const float wavelength = w.length / water.waveScale;
            float lod = 1.0f;
            if (cell > 0.0f) {
                const float t = std::clamp((wavelength - cell * 3.0f) / (cell * 3.0f), 0.0f, 1.0f);
                lod = t * t * (3.0f - 2.0f * t);
            }
            if (lod <= 0.0f) continue;
            const float k = 6.2831853f / wavelength;
            const float c = std::sqrt(9.8f / k) * water.waveSpeed * 0.85f * w.speed;
            const float len = std::sqrt(w.dx * w.dx + w.dz * w.dz);
            const float dx = w.dx / len, dz = w.dz / len;
            const float f = k * (dx * px + dz * pz - c * waterElapsedTime);
            const float amp = H * w.amp;
            const float q = steep / (k * std::max(amp, 1e-4f) * 6.0f);
            const float horizontal = q * lod * amp * lod * std::cos(f);
            offX += dx * horizontal;
            offZ += dz * horizontal;
            height += amp * lod * std::sin(f);
        }
        if (water.halfWidth > 0.0f && water.halfLength > 0.0f) {
            const float rim = std::min(
                0.5f - std::abs(x - water.centerX) / (water.halfWidth * 2.0f),
                0.5f - std::abs(z - water.centerZ) / (water.halfLength * 2.0f));
            const float t = std::clamp(rim / 0.14f, 0.0f, 1.0f);
            const float calm = t * t * (3.0f - 2.0f * t);
            offX *= calm;
            offZ *= calm;
            height *= calm;
        }
        px = targetX - offX;
        pz = targetZ - offZ;
    }
    return water.height + height;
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

        if (IsOverWater(body->position.x, body->position.z)) {
            const float radius = SafeNonNegative(
                body->buoyancyHalfHeight > 0.0f ? body->buoyancyHalfHeight : body->radius);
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
                // Limite no empuxo: corpo muito leve nao e catapultado.
                acceleration -= gravity * (std::min(water.density / bodyDensity, 10.0f) * submergedFraction);
                const Math::Vector3 relativeFlow = water.flow - body->velocity;
                const float drag = std::clamp(
                    water.drag * submergedFraction, 0.0f, 20.0f);
                acceleration += relativeFlow * drag;
                // Perto da superficie, o corpo escorrega pela encosta da onda.
                if (submergedFraction < 1.0f && water.waveHeight > 0.0f) {
                    constexpr float e = 0.25f;
                    const float bx = body->position.x, bz = body->position.z;
                    const float slopeX = (GetWaterSurfaceHeight(bx + e, bz) -
                                          GetWaterSurfaceHeight(bx - e, bz)) / (2.0f * e);
                    const float slopeZ = (GetWaterSurfaceHeight(bx, bz + e) -
                                          GetWaterSurfaceHeight(bx, bz - e)) / (2.0f * e);
                    const float push = std::abs(gravity.y) * submergedFraction * 0.35f;
                    acceleration.x -= slopeX * push;
                    acceleration.z -= slopeZ * push;
                }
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
        if (body->inWater && body->velocity.y > 0.0f) {
            // Agua segura a subida (a queda mantem o embalo); forma implicita e estavel.
            body->velocity.y /= 1.0f + (5.0f + 2.0f * std::abs(body->velocity.y)) * deltaTime;
        }
        const float damping = std::exp(-SafeNonNegative(body->linearDamping) * deltaTime);
        body->velocity *= damping;
        body->previousPosition = body->position;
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

    // Dinamico x caixa estatica (plataforma): sem isso o corpo so tinha
    // esfera x esfera e atravessava plataforma larga/fina ate a agua.
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) continue;
        const float halfH = SafeNonNegative(
            body->buoyancyHalfHeight > 0.0f ? body->buoyancyHalfHeight : body->radius);
        for (const auto& box : staticBoxes) {
            const float top = box.center.y + std::abs(box.halfExtents.y);
            const float restY = top + halfH;
            const bool overXZ =
                std::abs(body->position.x - box.center.x) <= std::abs(box.halfExtents.x) + body->radius * 0.5f &&
                std::abs(body->position.z - box.center.z) <= std::abs(box.halfExtents.z) + body->radius * 0.5f;
            // Varredura do topo: cruzou o descanso neste passo = pousa,
            // mesmo que a plataforma seja fina (anti-tunel).
            if (overXZ && body->velocity.y <= 0.0f &&
                body->previousPosition.y >= restY - 0.02f &&
                body->position.y < restY) {
                body->position.y = restY;
                body->velocity.y = 0.0f;
                const float fr = std::clamp(SafeNonNegative(body->friction) * deltaTime * 8.0f, 0.0f, 1.0f);
                body->velocity.x *= 1.0f - fr;
                body->velocity.z *= 1.0f - fr;
                continue;
            }
            // Penetrou de lado/baixo: empurra para fora (normal da
            // funcao aponta da esfera para a caixa, entao inverte).
            auto manifold = Collision::Collision3D::TestSphereVsAABB(
                {body->position, halfH}, box);
            if (!manifold.hasCollision) continue;
            body->position -= manifold.normal * manifold.penetrationDepth;
            const float vn = body->velocity.Dot(manifold.normal);
            if (vn > 0.0f) body->velocity -= manifold.normal * vn;
        }
    }

    if (!groundPlaneEnabled) return;
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) continue;
        // Mesma meia-altura vertical usada na água (ComputeNodeVerticalHalfHeight):
        // body->radius é o raio da esfera de colisão (cresce com largura/
        // profundidade) e não deve decidir a altura de descanso no chão.
        const float radius = SafeNonNegative(
            body->buoyancyHalfHeight > 0.0f ? body->buoyancyHalfHeight : body->radius);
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
