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
};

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
