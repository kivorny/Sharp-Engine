#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Collision/Collider2D.hpp"
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <cstdint>
#include <cmath>

namespace Sharp::Collision {

struct CellCoord {
    int32_t x = 0;
    int32_t y = 0;

    bool operator==(const CellCoord& other) const {
        return x == other.x && y == other.y;
    }
};

struct CellCoordHash {
    std::size_t operator()(const CellCoord& c) const {
        // Boost hash_combine style
        std::size_t h1 = std::hash<int32_t>()(c.x);
        std::size_t h2 = std::hash<int32_t>()(c.y);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

struct BroadphasePair {
    uint32_t idA;
    uint32_t idB;

    bool operator==(const BroadphasePair& other) const {
        return idA == other.idA && idB == other.idB;
    }
};

struct BroadphasePairHash {
    std::size_t operator()(const BroadphasePair& pair) const {
        return std::hash<uint32_t>()(pair.idA) ^ (std::hash<uint32_t>()(pair.idB) << 16);
    }
};

class SpatialHashGrid2D {
public:
    explicit SpatialHashGrid2D(float cellSize = 2.0f) : m_CellSize(std::max(0.1f, cellSize)) {}

    void SetCellSize(float cellSize) {
        m_CellSize = std::max(0.1f, cellSize);
        Clear();
    }

    [[nodiscard]] float GetCellSize() const { return m_CellSize; }

    void Clear() {
        m_Grid.clear();
        m_Entries.clear();
    }

    struct Entry {
        uint32_t id = 0;
        AABB aabb;
        bool isStatic = false;
    };

    void Insert(uint32_t id, const AABB& aabb, bool isStatic = false) {
        m_Entries[id] = Entry{id, aabb, isStatic};

        int32_t minX = static_cast<int32_t>(std::floor(aabb.min.x / m_CellSize));
        int32_t maxX = static_cast<int32_t>(std::floor(aabb.max.x / m_CellSize));
        int32_t minY = static_cast<int32_t>(std::floor(aabb.min.y / m_CellSize));
        int32_t maxY = static_cast<int32_t>(std::floor(aabb.max.y / m_CellSize));

        for (int32_t x = minX; x <= maxX; ++x) {
            for (int32_t y = minY; y <= maxY; ++y) {
                m_Grid[CellCoord{x, y}].push_back(id);
            }
        }
    }

    // Returns unique candidate pairs where:
    // 1. At least one body is non-static (skips Static vs Static).
    // 2. AABBs overlap.
    [[nodiscard]] std::vector<BroadphasePair> ComputeOverlappingPairs() const {
        std::unordered_set<BroadphasePair, BroadphasePairHash> uniquePairs;

        for (const auto& [cell, bodyIds] : m_Grid) {
            size_t count = bodyIds.size();
            for (size_t i = 0; i < count; ++i) {
                uint32_t idA = bodyIds[i];
                const auto& entryA = m_Entries.at(idA);

                for (size_t j = i + 1; j < count; ++j) {
                    uint32_t idB = bodyIds[j];
                    const auto& entryB = m_Entries.at(idB);

                    // Skip static vs static
                    if (entryA.isStatic && entryB.isStatic) {
                        continue;
                    }

                    // Canonical ordering (min, max)
                    uint32_t minId = std::min(idA, idB);
                    uint32_t maxId = std::max(idA, idB);

                    // AABB overlap check
                    if (entryA.aabb.Overlaps(entryB.aabb)) {
                        uniquePairs.insert(BroadphasePair{minId, maxId});
                    }
                }
            }
        }

        return std::vector<BroadphasePair>(uniquePairs.begin(), uniquePairs.end());
    }

    // Query AABB for all intersecting body IDs
    [[nodiscard]] std::vector<uint32_t> Query(const AABB& aabb) const {
        std::unordered_set<uint32_t> candidates;
        int32_t minX = static_cast<int32_t>(std::floor(aabb.min.x / m_CellSize));
        int32_t maxX = static_cast<int32_t>(std::floor(aabb.max.x / m_CellSize));
        int32_t minY = static_cast<int32_t>(std::floor(aabb.min.y / m_CellSize));
        int32_t maxY = static_cast<int32_t>(std::floor(aabb.max.y / m_CellSize));

        for (int32_t x = minX; x <= maxX; ++x) {
            for (int32_t y = minY; y <= maxY; ++y) {
                auto it = m_Grid.find(CellCoord{x, y});
                if (it != m_Grid.end()) {
                    for (uint32_t id : it->second) {
                        if (m_Entries.at(id).aabb.Overlaps(aabb)) {
                            candidates.insert(id);
                        }
                    }
                }
            }
        }
        return std::vector<uint32_t>(candidates.begin(), candidates.end());
    }

private:
    float m_CellSize;
    std::unordered_map<CellCoord, std::vector<uint32_t>, CellCoordHash> m_Grid;
    std::unordered_map<uint32_t, Entry> m_Entries;
};

} // namespace Sharp::Collision
