#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/3D/Math/Vector3.hpp"
#include <string>
#include <vector>
#include <memory>

namespace Sharp::Editor {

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
    std::string name = "Node";
    std::string type = "Node2D"; // e.g. "Node2D", "Sprite2D", "Camera2D", "Node3D", "MeshInstance3D", "Camera3D", "Light3D"

    // Transform
    Math::Vector3 position{0.0f, 0.0f, 0.0f};
    Math::Vector3 rotation{0.0f, 0.0f, 0.0f}; // in degrees or euler angles
    Math::Vector3 scale{1.0f, 1.0f, 1.0f};

    // Properties
    bool visible = true;
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    bool hasCollision = false;
    bool isRigidBody = false;

    // Hierarchy
    std::weak_ptr<SceneNode> parent;
    std::vector<std::shared_ptr<SceneNode>> children;

    SceneNode() = default;
    SceneNode(uint32_t nodeId, const std::string& nodeName, const std::string& nodeType)
        : id(nodeId), name(nodeName), type(nodeType) {}

    bool Is2D() const {
        return type.find("2D") != std::string::npos;
    }

    bool Is3D() const {
        return type.find("3D") != std::string::npos;
    }
};

} // namespace Sharp::Editor
