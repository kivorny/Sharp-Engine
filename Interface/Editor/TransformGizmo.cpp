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
