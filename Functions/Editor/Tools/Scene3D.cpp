#include "Functions/Editor/Tools/Scene3D.hpp"
#include "Functions/Editor/Tools/SceneTools.hpp"

namespace Sharp::Functions::EditorTools {

std::shared_ptr<SceneNode> CreateScene3DRoot(uint32_t& nextNodeId) {
    // Cria o nó raiz Scene3D — pai de todos os outros nodes da cena 3D
    auto scene = std::make_shared<SceneNode>(nextNodeId++, kScene3DName, kScene3DType);

    // Adiciona Sky3D como filho padrão (toda cena 3D começa com um céu)
    auto sky = std::make_shared<SceneNode>(nextNodeId++, kSky3DName, kSky3DType);
    ApplySkySettingsToNode(*sky, DefaultSkySettings());
    scene->AddChild(sky);

    return scene;
}

std::shared_ptr<SceneNode> FindScene3DNode(const std::shared_ptr<SceneNode>& root) {
    return FindNodeByType(root, kScene3DType);
}

} // namespace Sharp::Functions::EditorTools
