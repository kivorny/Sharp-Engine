#pragma once

#include "Engine/3D/Loaders/OBJLoader.hpp"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace Sharp::Interface {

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

    void RequestMesh(std::string assetKey, std::string filePath);
    [[nodiscard]] std::vector<WorldStreamingMeshResult> TakeCompleted();
    void Reset();

private:
    struct Job {
        std::string assetKey;
        std::string filePath;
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
