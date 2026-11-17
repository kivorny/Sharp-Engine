#include "Functions/Editor/Tools/2D/Scene2D.hpp"

namespace Sharp::Functions::EditorTools {

std::shared_ptr<SceneNode> CreateScene2DRoot(uint32_t& nextNodeId, const std::string& name) {
    return std::make_shared<SceneNode>(nextNodeId++, name, kScene2DType);
}

} // namespace Sharp::Functions::EditorTools
