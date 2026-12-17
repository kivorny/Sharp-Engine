#pragma once
#include "Engine/3D/Math/Vector3.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Sharp::Renderer {
// World-space, two-sided triangle BVH. Only direct lighting is occluded;
// ambient/emission and each local light remain independent of the sun.
class ShadowOcclusion3D {
    using Vec = Math::Vector3;
    struct Triangle { Vec a, b, c; };
    struct Node {
        Vec min, max;
        size_t begin = 0, end = 0;
        int left = -1, right = -1;
    };
    std::vector<Triangle> m_Triangles;
    std::vector<Node> m_Nodes;
    static float Axis(const Vec& v, int axis) {
        return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
    }
    int BuildNode(size_t begin, size_t end) {
        const float inf = std::numeric_limits<float>::infinity();
        Node node{{inf, inf, inf}, {-inf, -inf, -inf}, begin, end};
        for (size_t i = begin; i < end; ++i) {
            for (const Vec& p : {m_Triangles[i].a, m_Triangles[i].b, m_Triangles[i].c}) {
                node.min.x = std::min(node.min.x, p.x);
                node.min.y = std::min(node.min.y, p.y);
                node.min.z = std::min(node.min.z, p.z);
                node.max.x = std::max(node.max.x, p.x);
                node.max.y = std::max(node.max.y, p.y);
                node.max.z = std::max(node.max.z, p.z);
            }
        }
        const int index = static_cast<int>(m_Nodes.size());
        m_Nodes.push_back(node);
        if (end - begin > 8) {
            const Vec extent = node.max - node.min;
            const int axis = extent.x > extent.y
                ? (extent.x > extent.z ? 0 : 2) : (extent.y > extent.z ? 1 : 2);
            const size_t middle = begin + (end - begin) / 2;
            std::nth_element(m_Triangles.begin() + begin, m_Triangles.begin() + middle,
                             m_Triangles.begin() + end,
                [axis](const Triangle& a, const Triangle& b) {
                    return Axis(a.a + a.b + a.c, axis) < Axis(b.a + b.b + b.c, axis);
                });
            const int left = BuildNode(begin, middle);
            const int right = BuildNode(middle, end);
            m_Nodes[index].left = left;
            m_Nodes[index].right = right;
        }
        return index;
    }
    bool HitNode(int index, const Vec& origin, const Vec& direction, float limit) const {
        const auto& node = m_Nodes[index];
        float near = 0.0f, far = limit;
        for (int axis = 0; axis < 3; ++axis) {
            const float d = Axis(direction, axis), o = Axis(origin, axis);
            if (std::abs(d) < 1e-8f) {
                if (o < Axis(node.min, axis) || o > Axis(node.max, axis)) return false;
            } else {
                float a = (Axis(node.min, axis) - o) / d;
                float b = (Axis(node.max, axis) - o) / d;
                if (a > b) std::swap(a, b);
                near = std::max(near, a); far = std::min(far, b);
                if (near > far) return false;
            }
        }
        if (node.left >= 0) return HitNode(node.left, origin, direction, limit) ||
                                   HitNode(node.right, origin, direction, limit);
        for (size_t i = node.begin; i < node.end; ++i) {
            const auto& triangle = m_Triangles[i];
            const Vec e1 = triangle.b - triangle.a, e2 = triangle.c - triangle.a;
            const Vec p = direction.Cross(e2);
            const float determinant = e1.Dot(p);
            if (std::abs(determinant) < 1e-8f) continue;
            const float inverse = 1.0f / determinant;
            const Vec offset = origin - triangle.a;
            const float u = offset.Dot(p) * inverse;
            if (u < 0.0f || u > 1.0f) continue;
            const Vec q = offset.Cross(e1);
            const float v = direction.Dot(q) * inverse;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float distance = e2.Dot(q) * inverse;
            if (distance > 1e-4f && distance < limit) return true;
        }
        return false;
    }
public:
    void Clear() { m_Triangles.clear(); m_Nodes.clear(); }
    void AddTriangle(const Vec& a, const Vec& b, const Vec& c) {
        for (const auto& p : {a, b, c}) {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return;
        }
        m_Triangles.push_back({a, b, c});
    }
    void Build() { m_Nodes.clear(); if (!m_Triangles.empty()) BuildNode(0, m_Triangles.size()); }
    float Visibility(const Vec& position, const Vec& normal, const Vec& direction,
                     float distance = std::numeric_limits<float>::infinity()) const {
        if (m_Nodes.empty() || direction.LengthSquared() < 1e-8f) return 1.0f;
        const Vec ray = direction.Normalized();
        // Bias deslizante: perto do rasante (N.L baixo) a superficie
        // precisa de mais folga, senao ela se auto-sombreia ("shadow
        // acne" — o ruido pontilhado/entrecortado na sombra). O bias
        // fixo de 0.0005 era pequeno demais para isso e ainda deslocava
        // a origem ao longo do raio, o que descola a sombra do objeto
        // em vez de so evitar o auto-acerto.
        const float nDotL = std::clamp(normal.Dot(ray), 0.0f, 1.0f);
        // O bias tambem precisa escalar com a magnitude da posicao: um
        // epsilon absoluto (0.0015..0.01) so e seguro perto da origem.
        // Luz pontual (Light3D) e o sol iluminam objetos em qualquer
        // canto do mundo/com qualquer escala, entao em coordenadas
        // grandes (ex.: um nó bem longe da origem ou escalado para
        // dezenas de metros) esse epsilon fixo fica menor que o erro de
        // precisão do float ali e a sombra volta a se auto-acertar
        // ("quase certo" perto da origem, errado longe dela).
        const float positionScale = std::max({std::abs(position.x),
                                              std::abs(position.y),
                                              std::abs(position.z), 1.0f});
        const float bias = std::clamp(0.01f * (1.0f - nDotL), 0.0015f, 0.01f) *
            positionScale;
        const Vec origin = position + normal * bias;
        return HitNode(0, origin, ray, distance - bias) ? 0.0f : 1.0f;
    }
};
} // namespace Sharp::Renderer
