#pragma once

// Uma luz pontual ou de cone (node Light3D: poste, lâmpada, etc.),
// usada pelos dois renderers 3D (GPU e software) com a mesma
// matemática: mesma atenuação por distância e mesmo cone, para a luz
// parecer igual no celular (GPU) e no desktop (software).

#include "Engine/3D/Math/Vector3.hpp"

namespace Sharp::Renderer {

// Máximo de luzes pontuais por frame (uniform arrays no shader da
// GPU). Luzes além disso são ignoradas pelo editor.
inline constexpr int kMaxPointLights = 8;

// cosConeAngle <= -1.5f significa luz de ponto (ilumina em todas as
// direções, sem cone). Qualquer valor maior é o cosseno do
// meio-ângulo do cone do spot.
inline constexpr float kPointLightNoCone = -2.0f;

struct PointLight3D {
    // Centro da luz no mundo.
    Math::Vector3 position{0.0f, 0.0f, 0.0f};
    // Cor da luz, RGB 0..1 (a intensidade é separada).
    Math::Vector3 color{1.0f, 0.9f, 0.7f};
    // Multiplicador da cor.
    float intensity = 2.0f;
    // Alcance em metros: a luz some (atenuação 0) nesse limite.
    float range = 8.0f;
    // Para onde a luz viaja (spot). Normalizado; ignorado no ponto.
    Math::Vector3 direction{0.0f, -1.0f, 0.0f};
    // Cosseno do meio-ângulo do cone do spot (kPointLightNoCone = ponto).
    float cosConeAngle = kPointLightNoCone;
};

// Atenuação por distância (0..1): 1 na lâmpada, 0 no alcance. Mesma
// fórmula nos dois renderers e nos testes.
inline float PointLightAttenuation(float distance, float range) noexcept {
    if (range <= 0.0f || distance <= 0.0f) return distance <= 0.0f ? 1.0f : 0.0f;
    if (distance >= range) return 0.0f;
    const float t = distance / range;
    const float smooth = t * t * (3.0f - 2.0f * t);
    const float falloff = 1.0f - smooth;
    return falloff * falloff;
}

// Fator do cone do spot (0..1): 1 dentro do cone, 0 fora, com borda
// suave de 35% do ângulo até o eixo. Luz de ponto sempre devolve 1.
inline float PointLightConeFactor(const Math::Vector3& toLightNormalized,
                                  const Math::Vector3& direction,
                                  float cosConeAngle) noexcept {
    if (cosConeAngle <= -1.5f) return 1.0f;
    const float cosA = -(toLightNormalized.x * direction.x +
                         toLightNormalized.y * direction.y +
                         toLightNormalized.z * direction.z);
    const float cosInner = cosConeAngle + (1.0f - cosConeAngle) * 0.35f;
    if (cosA <= cosConeAngle) return 0.0f;
    if (cosA >= cosInner) return 1.0f;
    const float t = (cosA - cosConeAngle) / (cosInner - cosConeAngle);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace Sharp::Renderer

namespace Sharp {
using Renderer::PointLight3D;
}
