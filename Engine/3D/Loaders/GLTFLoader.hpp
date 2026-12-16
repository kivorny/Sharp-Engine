#pragma once

#include "Engine/3D/Loaders/OBJLoader.hpp"

namespace Sharp::Loaders {

// Loads glTF 2.0 JSON (.gltf) and binary glTF (.glb) triangle meshes.
OBJResult LoadGLTF(const std::string& filePath);

} // namespace Sharp::Loaders
