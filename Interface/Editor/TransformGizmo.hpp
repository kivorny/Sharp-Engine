#pragma once

#include "Engine/3D/Math/Matrix4x4.hpp"
#include "Engine/3D/Math/Quaternion.hpp"
#include "Engine/3D/Math/Vector3.hpp"

namespace Sharp::Interface {

// Matemática pura do gizmo de transformar do viewport 3D (mover /
// rotacionar / escalar). Não depende de ImGui, para poder ser testada
// sem abrir o editor.
//
// O arraste usa o RAIO do ponteiro (desprojetado da tela) e PLANOS no
// mundo, e não a projeção do eixo na tela — a projeção na tela erra
// por 1/sin(ângulo entre o eixo e a câmera): com a câmera padrão, o
// eixo Z (para frente) aparece encurtado 6x, então arrastar a seta
// azul movia o cubo só ~16% do que o dedo pedia e a alça não
// acompanhava o dedo. No plano, a alça fica embaixo do dedo sempre.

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

// Raio no mundo que passa pelo ponto (x, y) da tela do viewport
// (coordenadas locais do viewport, origem no canto superior esquerdo,
// Y para baixo). A direção é normalizada.
struct GizmoRay {
    Math::Vector3 origin{0.0f, 0.0f, 0.0f};
    Math::Vector3 direction{0.0f, 0.0f, -1.0f};
};
[[nodiscard]] GizmoRay RayFromViewportPoint(
    float mouseX, float mouseY, const Math::Matrix4x4& viewProjection,
    float viewportWidth, float viewportHeight);

// Interseção do raio com um plano (ponto + normal). Devolve false
// quando o raio é (quase) paralelo ao plano ou o plano está atrás do
// raio; `outT` é a distância ao longo do raio até o plano.
[[nodiscard]] bool IntersectRayPlane(const GizmoRay& ray,
                                     const Math::Vector3& planePoint,
                                     const Math::Vector3& planeNormal,
                                     float& outT);

// Normal do plano de arraste de um eixo: o plano contém o eixo e é o
// mais "de frente" para a câmera possível (contém também a direção
// perpendicular à câmera). Devolve false quando o eixo é (quase)
// paralelo à direção da câmera — nesse caso o plano degenera e o
// arraste tem que usar o fallback (arrastar vertical na tela).
[[nodiscard]] bool DragPlaneNormal(const Math::Vector3& axis,
                                   const Math::Vector3& viewDirection,
                                   Math::Vector3& outNormal);

// Posição de um ponto ao longo de um eixo, em metros a partir do
// centro (produto escalar com o eixo).
[[nodiscard]] float AxisParameter(const Math::Vector3& point,
                                  const Math::Vector3& center,
                                  const Math::Vector3& axis);

// Ângulo de um ponto no anel de rotação de um eixo (plano
// perpendicular ao eixo, passando pelo centro), em radianos, na mesma
// base (u, v) que o desenho do anel usa.
[[nodiscard]] float RingAngle(const Math::Vector3& point,
                              const Math::Vector3& center,
                              const Math::Vector3& axis);

// Distância de um ponto a um segmento de reta em 2D (para o teste de
// acerto das alças do gizmo na tela).
[[nodiscard]] float DistancePointToSegment(float px, float py, float ax, float ay,
                                           float bx, float by);

// Extrai ângulos de Euler em graus (pitch = X, yaw = Y, roll = Z) de um
// quaternion, na mesma convenção ZYX de Quaternion::FromEuler.
[[nodiscard]] Math::Vector3 EulerDegreesFromQuaternion(const Math::Quaternion& q);

} // namespace Sharp::Interface
