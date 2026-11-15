#pragma once

#include "Functions/Editor/EditorProject.hpp"
#include <memory>
#include <string>

namespace Sharp::Functions::EditorTools {

inline constexpr const char* kScene3DType = "Scene3D";
inline constexpr const char* kScene3DName = "Scene3D";

// Cria o nó raiz Scene3D (pai de todos os nodes da cena 3D)
std::shared_ptr<SceneNode> CreateScene3DRoot(uint32_t& nextNodeId);

// Encontra o nó Scene3D na árvore
std::shared_ptr<SceneNode> FindScene3DNode(const std::shared_ptr<SceneNode>& root);

} // namespace Sharp::Functions::EditorTools
