#include "Interface/Editor/TransformGizmo.hpp"

#include "Engine/3D/Math/Vector4.hpp"

#include <algorithm>
#include <cmath>

namespace Sharp::Interface {

GizmoScreenPoint ProjectWorldToViewport(const Math::Vector3& world,
                                        const Math::Matrix4x4& viewProjection,
                                        float viewportWidth, float viewportHeight) {
    const Math::Vector4 clip = viewProjection * Math::Vector4(world.x, world.y, world.z, 1.0f);
    if (clip.w <= 1e-6f) return GizmoScreenPoint{0.0f, 0.0f, true};
    const float ndcX = clip.x / clip.w;
    const float ndcY = clip.y / clip.w;
    return GizmoScreenPoint{(ndcX * 0.5f + 0.5f) * viewportWidth,
                            (1.0f - (ndcY * 0.5f + 0.5f)) * viewportHeight, false};
}

GizmoRay RayFromViewportPoint(float mouseX, float mouseY,
                              const Math::Matrix4x4& viewProjection,
                              float viewportWidth, float viewportHeight) {
    // NDC (Y para cima, Z em [-1, 1] como na projeção OpenGL da engine).
    const float ndcX = (mouseX / std::max(viewportWidth, 1.0f)) * 2.0f - 1.0f;
    const float ndcY = 1.0f - (mouseY / std::max(viewportHeight, 1.0f)) * 2.0f;
    const Math::Matrix4x4 inv = viewProjection.Inversed();
    const Math::Vector3 nearPoint = inv.MultiplyPoint(Math::Vector3(ndcX, ndcY, -1.0f));
    const Math::Vector3 farPoint = inv.MultiplyPoint(Math::Vector3(ndcX, ndcY, 1.0f));
    GizmoRay ray;
    ray.origin = nearPoint;
    ray.direction = (farPoint - nearPoint).Normalized();
    return ray;
}

bool IntersectRayPlane(const GizmoRay& ray, const Math::Vector3& planePoint,
                       const Math::Vector3& planeNormal, float& outT) {
    const float denom = Math::Vector3::Dot(ray.direction, planeNormal);
    if (std::abs(denom) < 1e-4f) return false; // raio (quase) paralelo ao plano
    const float t = Math::Vector3::Dot(planePoint - ray.origin, planeNormal) / denom;
    if (t < 0.0f) return false; // plano atrás do raio
    outT = t;
    return true;
}

bool DragPlaneNormal(const Math::Vector3& axis, const Math::Vector3& viewDirection,
                     Math::Vector3& outNormal) {
    // O plano contém o eixo e a direção perpendicular à câmera
    // (w = view x eixo). A normal é eixo x w — ou seja, o plano é o
    // mais de frente para a câmera que um plano contendo o eixo pode
    // ser. Quando o eixo é (quase) paralelo à câmera, w some e o
    // plano degenera: o chamador usa o fallback.
    const Math::Vector3 w = viewDirection.Cross(axis);
    if (w.LengthSquared() < 0.0025f) return false; // sin(ângulo) < 0.05
    outNormal = axis.Cross(w).Normalized();
    return true;
}

float AxisParameter(const Math::Vector3& point, const Math::Vector3& center,
                    const Math::Vector3& axis) {
    return Math::Vector3::Dot(point - center, axis);
}

// Base (u, v) do anel de um eixo — a mesma que DrawTransformGizmo usa
// para desenhar o anel, para o ângulo medido ser o ângulo desenhado.
static void RingBasis(const Math::Vector3& axis, Math::Vector3& outU, Math::Vector3& outV) {
    const Math::Vector3 ref = std::abs(axis.y) < 0.9f ? Math::Vector3(0.0f, 1.0f, 0.0f)
                                                      : Math::Vector3(1.0f, 0.0f, 0.0f);
    outU = axis.Cross(ref).Normalized();
    outV = axis.Cross(outU).Normalized();
}

float RingAngle(const Math::Vector3& point, const Math::Vector3& center,
                const Math::Vector3& axis) {
    Math::Vector3 u, v;
    RingBasis(axis, u, v);
    const Math::Vector3 d = point - center;
    return std::atan2(Math::Vector3::Dot(d, v), Math::Vector3::Dot(d, u));
}

float DistancePointToSegment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lengthSq = dx * dx + dy * dy;
    float t = 0.0f;
    if (lengthSq > 1e-9f) {
        t = ((px - ax) * dx + (py - ay) * dy) / lengthSq;
        t = std::clamp(t, 0.0f, 1.0f);
    }
    const float closestX = ax + t * dx;
    const float closestY = ay + t * dy;
    const float diffX = px - closestX;
    const float diffY = py - closestY;
    return std::sqrt(diffX * diffX + diffY * diffY);
}

Math::Vector3 EulerDegreesFromQuaternion(const Math::Quaternion& qIn) {
    // A matriz de rotação é R = Ry(yaw) * Rx(pitch) * Rz(roll), a mesma
    // convenção de Quaternion::FromEuler (pitch=X, yaw=Y, roll=Z):
    //   R(1,2) = -sin(pitch)
    //   R(0,2) = sin(yaw)*cos(pitch), R(2,2) = cos(yaw)*cos(pitch)
    //   R(1,0) = cos(pitch)*sin(roll), R(1,1) = cos(pitch)*cos(roll)
    constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
    const Math::Quaternion q = qIn.Normalized();
    const Math::Matrix4x4 m = q.ToMatrix4x4();
    const float sinPitch = std::clamp(-m(1, 2), -1.0f, 1.0f);
    const float pitch = std::asin(sinPitch);
    float yaw = 0.0f;
    float roll = 0.0f;
    if (std::abs(std::cos(pitch)) > 1e-4f) {
        yaw = std::atan2(m(0, 2), m(2, 2));
        roll = std::atan2(m(1, 0), m(1, 1));
    } else {
        // Gimbal lock (pitch perto de ±90°): o yaw absorve o roll.
        roll = 0.0f;
        yaw = std::atan2(-m(2, 0), m(0, 0));
    }
    return Math::Vector3(pitch * kRadToDeg, yaw * kRadToDeg, roll * kRadToDeg);
}

} // namespace Sharp::Interface
