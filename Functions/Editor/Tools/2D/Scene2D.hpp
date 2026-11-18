#pragma once

#include "Functions/Editor/EditorProject.hpp"
#include <memory>
#include <string>
#include <vector>

namespace Sharp::Functions::EditorTools {

inline constexpr const char* kScene2DType = "Node2D";

struct EditorNodeTemplate {
    const char* name;
    const char* type;
};

std::vector<EditorNodeTemplate> GetEditorNodeTemplates2D();
std::shared_ptr<SceneNode> CreateEditorNode2D(
    uint32_t& nextNodeId,
    const std::string& name,
    const std::string& type
);
std::shared_ptr<SceneNode> CreateScene2DRoot(uint32_t& nextNodeId, const std::string& name);

} // namespace Sharp::Functions::EditorTools
