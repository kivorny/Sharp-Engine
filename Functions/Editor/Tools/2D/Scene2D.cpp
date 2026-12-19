#include "Functions/Editor/Tools/2D/Scene2D.hpp"

namespace Sharp::Functions::EditorTools {

namespace {

bool IsEditorNodeType2D(const std::string& type) {
    return type == "Node2D" ||
           type == "Sprite2D" ||
           type == "Camera2D" ||
           type == "RigidBody2D" ||
           type == "CollisionShape" ||
           type == "CollisionShape2D" ||
           type == "Control" ||
           type == "Label" ||
           type == "Button" ||
           type == "Animacao";
}

} // namespace

std::vector<EditorNodeTemplate> GetEditorNodeTemplates2D() {
    return {
        {"Node2D", "Node2D"},
        {"Sprite2D", "Sprite2D"},
        {"Camera2D", "Camera2D"},
        {"RigidBody2D", "RigidBody2D"},
        {"CollisionShape", "CollisionShape"},
        {"Control", "Control"},
        {"Label", "Label"},
        {"Button", "Button"},
        {"Animação", "Animacao"},
    };
}

std::shared_ptr<SceneNode> CreateEditorNode2D(
    uint32_t& nextNodeId,
    const std::string& name,
    const std::string& type
) {
    if (!IsEditorNodeType2D(type)) return nullptr;

    auto node = std::make_shared<SceneNode>(nextNodeId++, name, type);
    if (type == "RigidBody2D") {
        node->isRigidBody = true;
    } else if (type == "CollisionShape" || type == "CollisionShape2D") {
        node->hasCollision = true;
    }
    return node;
}

std::shared_ptr<SceneNode> CreateScene2DRoot(uint32_t& nextNodeId, const std::string& name) {
    return std::make_shared<SceneNode>(nextNodeId++, name, kScene2DType);
}

} // namespace Sharp::Functions::EditorTools
