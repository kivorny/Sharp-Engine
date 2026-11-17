#include "Functions/Editor/Tools/3D/Scene3D.hpp"
#include "Functions/Editor/Tools/3D/SceneTools.hpp"

namespace Sharp::Functions::EditorTools {

std::shared_ptr<SceneNode> CreateScene3DRoot(uint32_t& nextNodeId) {
    auto scene = std::make_shared<SceneNode>(nextNodeId++, kScene3DName, kScene3DType);
    EnsureSky3DChild(scene, nextNodeId);
    return scene;
}

std::shared_ptr<SceneNode> FindScene3DNode(const std::shared_ptr<SceneNode>& root) {
    return FindNodeByType(root, kScene3DType);
}

} // namespace Sharp::Functions::EditorTools
