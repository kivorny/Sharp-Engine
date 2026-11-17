#pragma once

#include "Functions/Editor/EditorProject.hpp"
#include <memory>
#include <string>

namespace Sharp::Functions::EditorTools {

inline constexpr const char* kScene2DType = "Node2D";

std::shared_ptr<SceneNode> CreateScene2DRoot(uint32_t& nextNodeId, const std::string& name);

} // namespace Sharp::Functions::EditorTools
