#pragma once

#include "Engine/2D/Renderer/Color.hpp"

namespace Sharp::Renderer {

// Simple material description used by the software renderer.
// `specular` is a global multiplier for the legacy Blinn-Phong highlight;
// it defaults to 0 so the historical tint-only DrawMesh calls stay identical.
struct Material3D {
    Color albedo{1.0f, 1.0f, 1.0f, 1.0f};
    float metallic = 0.0f;
    float roughness = 0.85f;
    float specular = 0.0f;
    float emissive = 0.0f;
};

struct FogSettings {
    bool enabled = false;
    Color color{0.66f, 0.80f, 0.95f, 1.0f};
    float density = 0.0075f;
    float start = 24.0f;
    float end = 420.0f;
};

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::Material3D;
    using Renderer::FogSettings;
}