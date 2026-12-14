#include "Interface/Editor/WorldStreaming.hpp"

#include <exception>
#include <utility>

namespace Sharp::Interface {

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

void WorldStreaming::RequestMesh(std::string assetKey, std::string filePath) {
    {
        std::lock_guard lock(m_Mutex);
        if (m_Stopping || !m_Requested.insert(assetKey).second) return;
        m_Jobs.push_back({std::move(assetKey), std::move(filePath), m_Generation});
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
