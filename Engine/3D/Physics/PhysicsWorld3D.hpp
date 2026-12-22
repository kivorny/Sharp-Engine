#pragma once

#include "Engine/3D/Physics/Collision3D.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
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
    // Meia altura usada na flutuacao (0 = usa o raio de colisao).
    float buoyancyHalfHeight = 0.0f;
    // Fundo/topo reais em relacao a origem do corpo. Modelo importado
    // costuma ter origem nos pes (fundo ~0, topo = altura), nao no
    // centro: tratar a origem como centro fazia o empuxo segurar o
    // personagem no ar, com os pes fora da agua. 0/0 = nao definido
    // (usa +-buoyancyHalfHeight, ou as amostras de colisao).
    float buoyancyBottomOffset = 0.0f;
    float buoyancyTopOffset = 0.0f;
    float restitution = 0.0f;
    float friction = 0.5f;
    float linearDamping = 0.0f;
    // Densidade do corpo em relação à água (1.0 = mesma densidade da
    // água). O empuxo equilibra a gravidade quando a fração submersa
    // chega a density / waterDensity: abaixo de 1 o corpo flutua com
    // parte fora d'água, acima de 1 ele afunda. 1.0 mantém o
    // comportamento antigo (neutro quando totalmente submerso).
    float density = 1.0f;
    bool enabled = true;
    // Contorno real do personagem: pontos da superficie do mesh
    // (deslocamento em relacao a posicao do corpo, so translacao).
    // Vazio = capsula de reserva. Pe/cabeca/braco encostam onde
    // estao no modelo, nao numa caixa/capsula por cima dele.
    std::vector<Math::Vector3> collisionSamples;
    float sampleSkin = 0.02f;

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
    Math::Vector3 previousPosition{0.0f, 0.0f, 0.0f};
    bool inWater = false;
};

struct WaterSurface3D {
    float height = 0.0f;
    float density = 1.0f;
    float drag = 2.5f;
    float waveHeight = 0.0f;
    float waveSpeed = 0.0f;
    float waveScale = 1.0f;
    Math::Vector3 flow{0.0f, 0.0f, 0.0f};
    float choppiness = 0.55f;
    // Area da agua no plano XZ; meia-medida 0 = sem limite.
    float centerX = 0.0f;
    float centerZ = 0.0f;
    float halfWidth = 0.0f;
    float halfLength = 0.0f;
};

struct WaterInteraction3D {
    bool entered = false;
    bool exited = false;
    float submergedFraction = 0.0f;
    // Velocidade de entrada que a superficie "sente": queda cheia +
    // parte do avanco horizontal (carro voando para a frente tambem
    // abre a agua, nao so o que cai reto).
    float impactSpeed = 0.0f;
    float horizontalSpeed = 0.0f;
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
    // Caixa estatica (fallback p/ primitiva sem mesh): descansa em cima.
    void AddStaticBox(const Collision::AABBCollider3D& box);
    // Colisao por poligono: triangulos ja no mundo (mesh x transform).
    // Corpo dinamico (capsula vertical) encosta na geometria real,
    // inclusive rampa, em vez de numa caixa por cima do objeto.
    void AddStaticTriangle(const std::array<Math::Vector3, 3>& triangle);
    void AddStaticMeshTriangles(
        const std::vector<std::array<Math::Vector3, 3>>& triangles);
    [[nodiscard]] size_t GetStaticTriangleCount() const noexcept {
        return staticTriangles.size();
    }

    [[nodiscard]] const std::vector<std::shared_ptr<RigidBody3D>>& GetBodies() const noexcept {
        return bodies;
    }

    void SetFixedTimeStep(float seconds) noexcept;
    [[nodiscard]] float GetFixedTimeStep() const noexcept { return fixedTimeStep; }
    void SetMaxSubSteps(int count) noexcept;
    [[nodiscard]] int GetMaxSubSteps() const noexcept { return maxSubSteps; }
    void SetGroundPlane(float height) noexcept;
    void ClearGroundPlane() noexcept { groundPlaneEnabled = false; }
    void SetWater(const WaterSurface3D& water) noexcept;
    void ClearWater() noexcept { waterEnabled = false; }
    // Sincroniza a fase das ondas com o relogio usado para desenhar.
    void SetWaterTime(float time) noexcept { waterElapsedTime = time; }
    [[nodiscard]] bool IsOverWater(float x, float z) const noexcept;
    [[nodiscard]] bool HasWater() const noexcept { return waterEnabled; }
    [[nodiscard]] const WaterSurface3D& GetWater() const noexcept { return water; }
    [[nodiscard]] float GetWaterSurfaceHeight(float x, float z) const noexcept;

    void Step(float deltaTime);

    std::function<void(RigidBody3D&, RigidBody3D&, const Collision::CollisionManifold3D&)>
        onCollision;
    std::function<void(RigidBody3D&, const WaterInteraction3D&)> onWaterInteraction;

private:
    std::vector<std::shared_ptr<RigidBody3D>> bodies;
    std::vector<Collision::AABBCollider3D> staticBoxes;
    struct StaticTriangle {
        std::array<Math::Vector3, 3> v;
        Math::Vector3 normal{0.0f, 1.0f, 0.0f};
        Math::Vector3 min{0.0f, 0.0f, 0.0f};
        Math::Vector3 max{0.0f, 0.0f, 0.0f};
    };
    std::vector<StaticTriangle> staticTriangles;
    // Grade uniforme (broadphase): celula -> triangulos. Triangulo
    // gigante vai p/ lista sempre testada, p/ nao explodir a grade.
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> triangleGrid;
    std::vector<std::uint32_t> largeTriangles;
    std::vector<std::uint32_t> triangleSeen;
    std::uint32_t triangleQuery = 0;
    float triangleCellSize = 2.0f;
    bool triangleGridDirty = false;
    void RebuildTriangleGrid();
    void ResolveMeshCollisions(RigidBody3D& body, float deltaTime);
    float fixedTimeStep = 1.0f / 60.0f;
    float accumulator = 0.0f;
    // Teto baixo de proposito: com frame lento, 8 substeps de
    // colisao por triangulo viravam espiral (frame lento -> mais
    // fisica -> frame mais lento, 90% -> 20%). 3 = slow-motion
    // breve em vez de travar.
    int maxSubSteps = 3;
    float groundHeight = 0.0f;
    bool groundPlaneEnabled = true;
    WaterSurface3D water;
    bool waterEnabled = false;
    float waterElapsedTime = 0.0f;

    void SimulateStep(float deltaTime);
};

} // namespace Sharp::Physics

namespace Sharp {
using Physics::BodyType3D;
using Physics::PhysicsWorld3D;
using Physics::RigidBody3D;
}
