#pragma once
#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/2D/Math/Vector2.hpp"
#include <memory>
namespace Sharp::Renderer {
struct Material3D {
    Color albedo{1,1,1,1}; float metallic=0.0f; float roughness=0.85f; float specular=0.0f; float emissive=0.0f;
    std::shared_ptr<Texture2D> albedoMap, normalMap, metallicMap, roughnessMap, aoMap, emissiveMap;
    float normalScale=1.0f; float ao=1.0f; float ior=1.45f; float subsurfaceScattering=0.0f;
    Math::Vector2 uvTiling{1.0f,1.0f}; Math::Vector2 uvOffset{0.0f,0.0f};
};
struct FogSettings { bool enabled=false; Color color{0.66f,0.80f,0.95f,1.0f}; float density=0.0075f; float start=24.0f; float end=420.0f; };
}
namespace Sharp { using Renderer::Material3D; using Renderer::FogSettings; }
