#pragma once

#include "Engine/3D/Math/Matrix4x4.hpp"
#include "Engine/3D/Math/Quaternion.hpp"
#include "Engine/3D/Math/Vector3.hpp"

namespace Sharp::Interface {

// Matemática pura do gizmo de transformar do viewport 3D (mover /
// rotacionar / escalar). Não depende de ImGui, para poder ser testada
// sem abrir o editor.

// Projeção de um ponto 3D para coordenadas de tela do viewport (origem
// no canto superior esquerdo, Y para baixo). `behind` é true quando o
// ponto está atrás da câmera (w <= 0) e a projeção não vale.
struct GizmoScreenPoint {
    float x = 0.0f;
    float y = 0.0f;
    bool behind = false;
};
[[nodiscard]] GizmoScreenPoint ProjectWorldToViewport(
    const Math::Vector3& world, const Math::Matrix4x4& viewProjection,
    float viewportWidth, float viewportHeight);

// Distância de um ponto a um segmento de reta em 2D (para o teste de
// acerto das alças do gizmo na tela).
[[nodiscard]] float DistancePointToSegment(float px, float py, float ax, float ay,
                                           float bx, float by);

// Extrai ângulos de Euler em graus (pitch = X, yaw = Y, roll = Z) de um
// quaternion, na mesma convenção ZYX de Quaternion::FromEuler.
[[nodiscard]] Math::Vector3 EulerDegreesFromQuaternion(const Math::Quaternion& q);

} // namespace Sharp::Interface
