#pragma once

#include "Functions/Editor/EditorProject.hpp"

namespace Sharp::Functions::EditorTools {

inline constexpr const char* kCloudVolume3DType = "CloudVolume3D";

class CloudVolume3D final : public SceneNode {
public:
    CloudVolume3D(uint32_t id, const std::string& name)
        : SceneNode(id, name, kCloudVolume3DType) {
        hasSkySettings = true;
        skyEnableClouds = true;
    }
};

} // namespace Sharp::Functions::EditorTools
