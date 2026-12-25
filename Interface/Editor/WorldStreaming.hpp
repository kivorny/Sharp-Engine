#pragma once

#include "Engine/3D/Loaders/OBJLoader.hpp"
#include "Engine/3D/Math/Vector3.hpp"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace Sharp::Interface {

struct WorldStreamingRegion {
    std::int32_t x = 0;
    std::int32_t z = 0;

    [[nodiscard]] bool operator==(const WorldStreamingRegion&) const noexcept = default;
};

struct WorldStreamingRegionHash {
    [[nodiscard]] std::size_t operator()(const WorldStreamingRegion& region) const noexcept;
};

struct WorldStreamingRegionPlan {
    std::unordered_set<WorldStreamingRegion, WorldStreamingRegionHash> active;
    std::unordered_set<WorldStreamingRegion, WorldStreamingRegionHash> prefetch;
};

struct WorldStreamingSettings {
    float regionSize = 128.0f;
    float nearbyRadius = 192.0f;
    float loadRadius = 320.0f;
    float activeForwardThreshold = 0.70f;
    float prefetchDistance = 512.0f;
    float prefetchForwardThreshold = 0.35f;
    // Streaming por visibilidade (Play/jogo exportado): objeto perto
    // da camera fica ativo em qualquer direcao (virar rapido nao
    // mostra mundo vazio); dentro do frustum acorda ate wakeDistance
    // e so dorme depois de sleepDistance (histerese, sem piscar).
    float alwaysActiveRadius = 16.0f;
    float wakeDistance = 260.0f;
    float sleepDistance = 300.0f;
    // Margem angular alem do frustum: acorda um pouco antes de
    // entrar na tela e dorme so um pouco depois de sair dela.
    float wakeMarginRadians = 0.07f;   // ~4 graus
    float sleepMarginRadians = 0.17f;  // ~10 graus
    // Teto de mudancas de estado por frame e de testes de oclusao
    // por frame: virar a camera nao pode travar o celular.
    std::size_t maxTransitionsPerFrame = 24;
    std::size_t maxOcclusionTestsPerFrame = 96;
};

// Camera do Play para a decisao de visibilidade. fovY em radianos,
// aspect = largura/altura da viewport (o frustum horizontal sai dele).
struct StreamingCameraView {
    Math::Vector3 position{0.0f, 0.0f, 0.0f};
    Math::Vector3 forward{0.0f, 0.0f, -1.0f};
    float fovYRadians = 1.04719755f; // 60 graus, igual ao render
    float aspect = 16.0f / 9.0f;
};

// Caixa do objeto no mundo (centro + meia-medida). radius e a
// meia-diagonal, usada no teste de frustum por esfera.
struct StreamingObjectBounds {
    Math::Vector3 center{0.0f, 0.0f, 0.0f};
    Math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    float radius = 0.87f;
};

// Occluder: caixa grande e opaca (parede/predio) que pode esconder
// o que esta totalmente atras dela.
struct StreamingOccluder {
    Math::Vector3 center{0.0f, 0.0f, 0.0f};
    Math::Vector3 halfExtents{1.0f, 1.0f, 1.0f};
    std::uint32_t ownerId = 0; // node dono (nao se auto-occlui)
};

// Decide se o objeto fica ativo. Conservador: na duvida, ativo.
// - perto da camera (alwaysActiveRadius): sempre ativo;
// - fora do frustum (com margem de histerese) e longe: dorme;
// - dentro do frustum mas alem da distancia de sono: dorme;
// - dentro do frustum, longe do anel proximo e totalmente atras
//   de um occluder grande: dorme (occlusionBudget limita os
//   testes; sem orcamento, fica ativo).
// wasActive aplica a histerese (quem esta ativo demora mais p/ dormir).
[[nodiscard]] bool DecideStreamingObjectActive(
    const StreamingObjectBounds& bounds, std::uint32_t objectId,
    const StreamingCameraView& camera,
    const WorldStreamingSettings& settings, bool wasActive,
    const StreamingOccluder* occluders, std::size_t occluderCount,
    std::size_t* occlusionBudget);

// Uma mudanca de estado pendente (acordar/dormir) com a distancia
// ate a camera, para o orcamento por frame escolher as mais
// importantes: acordar o mais perto primeiro, dormir o mais longe.
struct StreamingTransition {
    std::size_t index = 0;
    bool wake = false;
    float distance = 0.0f;
};

// Escolhe ate maxTransitions mudancas deste frame (indices em
// transitions). O resto fica para os proximos frames.
[[nodiscard]] std::vector<std::size_t> SelectStreamingTransitions(
    const std::vector<StreamingTransition>& transitions,
    std::size_t maxTransitions);

[[nodiscard]] WorldStreamingRegion WorldStreamingRegionForPosition(
    const Math::Vector3& position, float regionSize);
[[nodiscard]] WorldStreamingRegionPlan PlanWorldStreamingRegions(
    const Math::Vector3& cameraPosition, const Math::Vector3& cameraForward,
    const WorldStreamingSettings& settings);

struct WorldStreamingMeshResult {
    std::string assetKey;
    Loaders::OBJResult result;
};

class WorldStreaming {
public:
    WorldStreaming();
    ~WorldStreaming();

    WorldStreaming(const WorldStreaming&) = delete;
    WorldStreaming& operator=(const WorldStreaming&) = delete;

    void RequestMesh(std::string assetKey, std::string filePath, float priority = 0.0f);
    [[nodiscard]] std::vector<WorldStreamingMeshResult> TakeCompleted();
    void Reset();

private:
    struct Job {
        std::string assetKey;
        std::string filePath;
        float priority = 0.0f;
        std::uint64_t generation = 0;
    };

    void Run();

    std::mutex m_Mutex;
    std::condition_variable m_Condition;
    std::deque<Job> m_Jobs;
    std::vector<WorldStreamingMeshResult> m_Completed;
    std::unordered_set<std::string> m_Requested;
    std::thread m_Worker;
    std::uint64_t m_Generation = 0;
    bool m_Stopping = false;
};

} // namespace Sharp::Interface
