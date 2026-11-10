#pragma once

#include <string>
#include <vector>
#include <memory>
#include <algorithm>

namespace Sharp::Functions {

enum class EditorViewMode {
    Mode2D,
    Mode3D
};

enum class EditorPlayState {
    Stopped,
    Playing,
    Paused
};

struct SceneNode : public std::enable_shared_from_this<SceneNode> {
    uint32_t id = 0;
    std::string name;
    std::string type; // e.g., "Node2D", "Sprite2D", "Camera2D", "Node3D", "MeshInstance3D", "Camera3D", "Light3D"

    // Transform properties (supports 2D & 3D)
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3]    = {1.0f, 1.0f, 1.0f};

    // Node state & properties
    bool visible = true;
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f}; // RGBA tint / modulation
    bool hasCollision = false;
    bool isRigidBody = false;
    std::string scriptPath;

    // Hierarchy
    std::weak_ptr<SceneNode> parent;
    std::vector<std::shared_ptr<SceneNode>> children;

    SceneNode() = default;
    SceneNode(uint32_t nodeId, const std::string& nodeName, const std::string& nodeType)
        : id(nodeId), name(nodeName), type(nodeType) {}

    void AddChild(const std::shared_ptr<SceneNode>& child) {
        if (!child) return;
        child->parent = shared_from_this();
        children.push_back(child);
    }

    bool RemoveChild(uint32_t childId) {
        for (auto it = children.begin(); it != children.end(); ++it) {
            if ((*it)->id == childId) {
                children.erase(it);
                return true;
            }
            if ((*it)->RemoveChild(childId)) {
                return true;
            }
        }
        return false;
    }

    std::shared_ptr<SceneNode> FindById(uint32_t targetId) {
        if (id == targetId) {
            return shared_from_this();
        }
        for (auto& child : children) {
            auto found = child->FindById(targetId);
            if (found) return found;
        }
        return nullptr;
    }
};

} // namespace Sharp::Functions
