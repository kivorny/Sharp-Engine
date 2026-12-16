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
