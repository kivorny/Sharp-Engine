#include "Interface/Editor/WorldStreaming.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>

namespace Sharp::Interface {
namespace {

std::int32_t RegionCoordinate(float position, float regionSize) {
    if (!std::isfinite(position) || !std::isfinite(regionSize) || regionSize <= 0.0f) {
        return 0;
    }
    const double coordinate = std::floor(static_cast<double>(position) / regionSize);
    return static_cast<std::int32_t>(std::clamp(
        coordinate,
        static_cast<double>(std::numeric_limits<std::int32_t>::min()),
        static_cast<double>(std::numeric_limits<std::int32_t>::max())));
}

} // namespace

std::size_t WorldStreamingRegionHash::operator()(
    const WorldStreamingRegion& region) const noexcept {
    const std::uint64_t x = static_cast<std::uint32_t>(region.x);
    const std::uint64_t z = static_cast<std::uint32_t>(region.z);
    const std::uint64_t packed = (x << 32) | z;
    return std::hash<std::uint64_t>{}(packed);
}

WorldStreamingRegion WorldStreamingRegionForPosition(
    const Math::Vector3& position, float regionSize) {
    return {RegionCoordinate(position.x, regionSize),
            RegionCoordinate(position.z, regionSize)};
}

WorldStreamingRegionPlan PlanWorldStreamingRegions(
    const Math::Vector3& cameraPosition, const Math::Vector3& cameraForward,
    const WorldStreamingSettings& settings) {
    WorldStreamingRegionPlan plan;
    if (!std::isfinite(settings.regionSize) || settings.regionSize <= 0.0f ||
        !std::isfinite(settings.nearbyRadius) || settings.nearbyRadius < 0.0f ||
        !std::isfinite(settings.loadRadius) || settings.loadRadius < 0.0f ||
        !std::isfinite(settings.activeForwardThreshold) ||
        settings.activeForwardThreshold < -1.0f ||
        settings.activeForwardThreshold > 1.0f ||
        !std::isfinite(settings.prefetchDistance) ||
        settings.prefetchDistance < settings.loadRadius ||
        !std::isfinite(settings.prefetchForwardThreshold) ||
        settings.prefetchForwardThreshold < -1.0f ||
        settings.prefetchForwardThreshold > 1.0f ||
        !std::isfinite(cameraPosition.x) || !std::isfinite(cameraPosition.z)) {
        return plan;
    }

    const WorldStreamingRegion cameraRegion =
        WorldStreamingRegionForPosition(cameraPosition, settings.regionSize);
    const double radiusInRegions =
        static_cast<double>(settings.prefetchDistance) / settings.regionSize;
    if (!std::isfinite(radiusInRegions) || radiusInRegions > 64.0) return plan;
    const std::int64_t searchRadius =
        static_cast<std::int64_t>(std::ceil(radiusInRegions)) + 1;
    const double forwardLength = std::hypot(cameraForward.x, cameraForward.z);
    const double forwardX = forwardLength > 1e-6 ? cameraForward.x / forwardLength : 0.0;
    const double forwardZ = forwardLength > 1e-6 ? cameraForward.z / forwardLength : 0.0;

    for (std::int64_t z = static_cast<std::int64_t>(cameraRegion.z) - searchRadius;
         z <= static_cast<std::int64_t>(cameraRegion.z) + searchRadius; ++z) {
        for (std::int64_t x = static_cast<std::int64_t>(cameraRegion.x) - searchRadius;
             x <= static_cast<std::int64_t>(cameraRegion.x) + searchRadius; ++x) {
            if (x < std::numeric_limits<std::int32_t>::min() ||
                x > std::numeric_limits<std::int32_t>::max() ||
                z < std::numeric_limits<std::int32_t>::min() ||
                z > std::numeric_limits<std::int32_t>::max()) {
                continue;
            }

            const double minX = static_cast<double>(x) * settings.regionSize;
            const double minZ = static_cast<double>(z) * settings.regionSize;
            const double maxX = minX + settings.regionSize;
            const double maxZ = minZ + settings.regionSize;
            const double nearestX = std::clamp(
                static_cast<double>(cameraPosition.x), minX, maxX);
            const double nearestZ = std::clamp(
                static_cast<double>(cameraPosition.z), minZ, maxZ);
            const double distanceToRegion = std::hypot(
                nearestX - cameraPosition.x, nearestZ - cameraPosition.z);
            const WorldStreamingRegion region{
                static_cast<std::int32_t>(x), static_cast<std::int32_t>(z)};

            const double centerX = minX + settings.regionSize * 0.5;
            const double centerZ = minZ + settings.regionSize * 0.5;
            const double deltaX = centerX - cameraPosition.x;
            const double deltaZ = centerZ - cameraPosition.z;
            const double distanceToCenter = std::hypot(deltaX, deltaZ);
            const double forwardAlignment = distanceToCenter > 1e-6
                ? (deltaX * forwardX + deltaZ * forwardZ) / distanceToCenter
                : 0.0;
            if (distanceToRegion <= settings.nearbyRadius ||
                (distanceToRegion <= settings.loadRadius &&
                 forwardAlignment >= settings.activeForwardThreshold)) {
                plan.active.insert(region);
                continue;
            }
            if (distanceToCenter <= settings.prefetchDistance &&
                forwardAlignment >= settings.prefetchForwardThreshold) {
                plan.prefetch.insert(region);
            }
        }
    }
    return plan;
}

namespace {

// Segmento camera->ponto cruza a caixa (slab test)? Retorna a
// distancia de entrada ao longo do segmento, ou -1 se nao cruza.
float SegmentBoxEntry(const Math::Vector3& origin,
                      const Math::Vector3& target,
                      const StreamingOccluder& box) {
    const Math::Vector3 dir = target - origin;
    float tMin = 0.0f;
    float tMax = 1.0f;
    const float o[3] = {origin.x, origin.y, origin.z};
    const float d[3] = {dir.x, dir.y, dir.z};
    const float c[3] = {box.center.x, box.center.y, box.center.z};
    const float h[3] = {box.halfExtents.x, box.halfExtents.y,
                        box.halfExtents.z};
    for (int axis = 0; axis < 3; ++axis) {
        const float lo = c[axis] - h[axis];
        const float hi = c[axis] + h[axis];
        if (std::abs(d[axis]) < 1e-8f) {
            if (o[axis] < lo || o[axis] > hi) return -1.0f;
            continue;
        }
        float t1 = (lo - o[axis]) / d[axis];
        float t2 = (hi - o[axis]) / d[axis];
        if (t1 > t2) std::swap(t1, t2);
        tMin = std::max(tMin, t1);
        tMax = std::min(tMax, t2);
        if (tMin > tMax) return -1.0f;
    }
    return tMin;
}

bool FiniteVec(const Math::Vector3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace

bool DecideStreamingObjectActive(
    const StreamingObjectBounds& bounds, std::uint32_t objectId,
    const StreamingCameraView& camera,
    const WorldStreamingSettings& settings, bool wasActive,
    const StreamingOccluder* occluders, std::size_t occluderCount,
    std::size_t* occlusionBudget) {
    // Dado invalido: nunca esconder por acidente.
    if (!FiniteVec(bounds.center) || !FiniteVec(camera.position) ||
        !FiniteVec(camera.forward) || !std::isfinite(bounds.radius) ||
        bounds.radius < 0.0f) {
        return true;
    }
    const float alwaysRadius = std::max(settings.alwaysActiveRadius, 0.0f);
    const float wakeDistance = std::max(settings.wakeDistance, alwaysRadius);
    const float sleepDistance =
        std::max(settings.sleepDistance, wakeDistance);
    const Math::Vector3 toCenter = bounds.center - camera.position;
    const float distance = toCenter.Length();
    // Anel proximo: ativo em qualquer direcao (colisao/jogador e
    // virada rapida de camera nunca encontram mundo vazio).
    if (distance - bounds.radius <= alwaysRadius) return true;
    // Longe demais, mesmo olhando para ele (histerese na distancia).
    const float distanceLimit = wasActive ? sleepDistance : wakeDistance;
    if (distance - bounds.radius > distanceLimit) return false;

    const Math::Vector3 forward = camera.forward.Normalized();
    if (forward.LengthSquared() < 0.5f) return true; // sem direcao: ativo
    // Angulo entre a direcao da camera e o objeto, descontando o
    // tamanho angular dele (esfera): objeto grande na borda conta
    // como dentro.
    const float cosAngle = distance > 1e-6f
        ? std::clamp(toCenter.Dot(forward) / distance, -1.0f, 1.0f)
        : 1.0f;
    const float angle = std::acos(cosAngle);
    const float angularRadius = distance > bounds.radius
        ? std::asin(std::clamp(bounds.radius / distance, 0.0f, 1.0f))
        : 3.14159265f;
    const float fovY = std::clamp(camera.fovYRadians, 0.1f, 2.8f);
    const float aspect = std::clamp(
        std::isfinite(camera.aspect) && camera.aspect > 0.0f
            ? camera.aspect : 16.0f / 9.0f,
        0.25f, 4.0f);
    const float halfVertical = fovY * 0.5f;
    const float halfHorizontal =
        std::atan(std::tan(halfVertical) * aspect);
    // Diagonal do frustum: conservador (nunca corta o canto da tela).
    const float halfDiagonal = std::sqrt(
        halfVertical * halfVertical + halfHorizontal * halfHorizontal);
    const float margin = wasActive ? settings.sleepMarginRadians
                                   : settings.wakeMarginRadians;
    if (angle - angularRadius > halfDiagonal + std::max(margin, 0.0f)) {
        return false; // fora do campo de visao e longe: dorme
    }

    // Dentro do frustum: so dorme se estiver TOTALMENTE atras de
    // um occluder grande. Conservador de proposito: testa o centro
    // e 4 pontos na borda da esfera voltada para a camera; todos
    // precisam cruzar a MESMA caixa antes de chegar no objeto.
    if (!occluders || occluderCount == 0) return true;
    if (distance - bounds.radius <= alwaysRadius * 2.0f) return true;
    Math::Vector3 side = Math::Vector3::Cross(forward, Math::Vector3::Up);
    if (side.LengthSquared() < 1e-6f) side = Math::Vector3(1.0f, 0.0f, 0.0f);
    side = side.Normalized();
    const Math::Vector3 up = Math::Vector3::Cross(side, forward).Normalized();
    const float edge = bounds.radius * 0.8f;
    const Math::Vector3 samples[5] = {
        bounds.center,
        bounds.center + side * edge,
        bounds.center - side * edge,
        bounds.center + up * edge,
        bounds.center - up * edge,
    };
    for (std::size_t i = 0; i < occluderCount; ++i) {
        const StreamingOccluder& box = occluders[i];
        if (box.ownerId == objectId && objectId != 0) continue;
        // So caixa grande e opaca occlui: parede/predio, nao poste
        // nem chao fino. Menor meia-medida >= 0,75 m e volume real.
        const float minHalf = std::min(
            {box.halfExtents.x, box.halfExtents.y, box.halfExtents.z});
        if (!FiniteVec(box.center) || !FiniteVec(box.halfExtents) ||
            minHalf < 0.75f) {
            continue;
        }
        // Occluder precisa estar entre a camera e o objeto, sem
        // conter a camera.
        const float boxDistance = (box.center - camera.position).Length();
        if (boxDistance >= distance) continue;
        if (std::abs(camera.position.x - box.center.x) <= box.halfExtents.x &&
            std::abs(camera.position.y - box.center.y) <= box.halfExtents.y &&
            std::abs(camera.position.z - box.center.z) <= box.halfExtents.z) {
            continue;
        }
        bool allBlocked = true;
        for (const Math::Vector3& sample : samples) {
            if (occlusionBudget) {
                if (*occlusionBudget == 0) return true; // sem orcamento: ativo
                --(*occlusionBudget);
            }
            const float entry =
                SegmentBoxEntry(camera.position, sample, box);
            // Cruza a caixa antes de chegar na superficie do objeto?
            const float sampleDistance =
                (sample - camera.position).Length();
            const float objectEntry = sampleDistance > 1e-6f
                ? std::max(0.0f, 1.0f - bounds.radius / sampleDistance)
                : 0.0f;
            if (entry < 0.0f || entry >= objectEntry) {
                allBlocked = false;
                break;
            }
        }
        if (allBlocked) return false; // escondido de verdade: dorme
    }
    return true;
}

std::vector<std::size_t> SelectStreamingTransitions(
    const std::vector<StreamingTransition>& transitions,
    std::size_t maxTransitions) {
    std::vector<std::size_t> order(transitions.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&transitions](std::size_t a, std::size_t b) {
        const StreamingTransition& ta = transitions[a];
        const StreamingTransition& tb = transitions[b];
        if (ta.wake != tb.wake) return ta.wake; // acordar vem primeiro
        // Acordar: mais perto primeiro. Dormir: mais longe primeiro.
        return ta.wake ? ta.distance < tb.distance
                       : ta.distance > tb.distance;
    });
    if (order.size() > maxTransitions) order.resize(maxTransitions);
    return order;
}


WorldStreaming::WorldStreaming() {
    m_Worker = std::thread(&WorldStreaming::Run, this);
}

WorldStreaming::~WorldStreaming() {
    {
        std::lock_guard lock(m_Mutex);
        m_Stopping = true;
        m_Jobs.clear();
    }
    m_Condition.notify_one();
    if (m_Worker.joinable()) m_Worker.join();
}

void WorldStreaming::RequestMesh(std::string assetKey, std::string filePath, float priority) {
    {
        std::lock_guard lock(m_Mutex);
        if (m_Stopping) return;
        if (!std::isfinite(priority)) priority = std::numeric_limits<float>::max();
        if (m_Requested.contains(assetKey)) {
            const auto queued = std::find_if(
                m_Jobs.begin(), m_Jobs.end(),
                [&assetKey](const Job& job) { return job.assetKey == assetKey; });
            if (queued == m_Jobs.end()) return;
            queued->priority = std::min(queued->priority, priority);
        } else {
            m_Requested.insert(assetKey);
            m_Jobs.push_back(
                {std::move(assetKey), std::move(filePath), priority, m_Generation});
        }
        std::stable_sort(m_Jobs.begin(), m_Jobs.end(),
                         [](const Job& left, const Job& right) {
                             return left.priority < right.priority;
                         });
        constexpr std::size_t kMaximumQueuedMeshes = 64;
        if (m_Jobs.size() > kMaximumQueuedMeshes) {
            m_Requested.erase(m_Jobs.back().assetKey);
            m_Jobs.pop_back();
        }
    }
    m_Condition.notify_one();
}

std::vector<WorldStreamingMeshResult> WorldStreaming::TakeCompleted() {
    std::lock_guard lock(m_Mutex);
    std::vector<WorldStreamingMeshResult> completed;
    completed.swap(m_Completed);
    for (const auto& result : completed) {
        m_Requested.erase(result.assetKey);
    }
    return completed;
}

void WorldStreaming::Reset() {
    std::lock_guard lock(m_Mutex);
    ++m_Generation;
    m_Jobs.clear();
    m_Completed.clear();
    m_Requested.clear();
}

void WorldStreaming::Run() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(m_Mutex);
            m_Condition.wait(lock, [this] { return m_Stopping || !m_Jobs.empty(); });
            if (m_Stopping) return;
            job = std::move(m_Jobs.front());
            m_Jobs.pop_front();
        }

        Loaders::OBJResult result;
        try {
            result = Loaders::Load3DModel(job.filePath);
        } catch (const std::exception& exception) {
            result.errorMessage = exception.what();
        }

        {
            std::lock_guard lock(m_Mutex);
            if (!m_Stopping && job.generation == m_Generation) {
                m_Completed.push_back({std::move(job.assetKey), std::move(result)});
            }
        }
    }
}

} // namespace Sharp::Interface
