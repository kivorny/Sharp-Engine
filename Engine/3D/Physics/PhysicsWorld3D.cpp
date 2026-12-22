#include "Engine/3D/Physics/PhysicsWorld3D.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace Sharp::Physics {

namespace {

bool IsFinite(const Math::Vector3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

float SafeNonNegative(float value) {
    return std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

// Fundo/topo verticais reais do corpo (deslocamento da origem).
// Amostras do contorno mandam; depois os offsets do editor; por
// ultimo a meia-altura simetrica antiga.
void BodyVerticalExtent(const RigidBody3D& body, float& bottom, float& top) {
    if (!body.collisionSamples.empty()) {
        bottom = top = body.collisionSamples[0].y;
        for (const auto& o : body.collisionSamples) {
            bottom = std::min(bottom, o.y);
            top = std::max(top, o.y);
        }
        if (top > bottom) return;
    }
    if (std::isfinite(body.buoyancyBottomOffset) &&
        std::isfinite(body.buoyancyTopOffset) &&
        body.buoyancyTopOffset > body.buoyancyBottomOffset) {
        bottom = body.buoyancyBottomOffset;
        top = body.buoyancyTopOffset;
        return;
    }
    const float half = SafeNonNegative(
        body.buoyancyHalfHeight > 0.0f ? body.buoyancyHalfHeight : body.radius);
    bottom = -half;
    top = half;
}

// ---- Colisao capsula x triangulo (geometria real, nao caixa) ----
Math::Vector3 ClosestPointOnSegment(const Math::Vector3& p,
                                    const Math::Vector3& a,
                                    const Math::Vector3& b) {
    const Math::Vector3 ab = b - a;
    const float len2 = ab.LengthSquared();
    if (len2 <= 1e-12f) return a;
    const float t = std::clamp((p - a).Dot(ab) / len2, 0.0f, 1.0f);
    return a + ab * t;
}

Math::Vector3 ClosestPointOnTriangle(const Math::Vector3& p,
                                     const Math::Vector3& a,
                                     const Math::Vector3& b,
                                     const Math::Vector3& c) {
    const Math::Vector3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = ab.Dot(ap), d2 = ac.Dot(ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const Math::Vector3 bp = p - b;
    const float d3 = ab.Dot(bp), d4 = ac.Dot(bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        return a + ab * (d1 / (d1 - d3));
    }
    const Math::Vector3 cp = p - c;
    const float d5 = ab.Dot(cp), d6 = ac.Dot(cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        return a + ac * (d2 / (d2 - d6));
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return b + (c - b) * w;
    }
    const float denom = 1.0f / (va + vb + vc);
    return a + ab * (vb * denom) + ac * (vc * denom);
}

void ClosestSegmentSegment(const Math::Vector3& p1, const Math::Vector3& q1,
                           const Math::Vector3& p2, const Math::Vector3& q2,
                           Math::Vector3& c1, Math::Vector3& c2) {
    const Math::Vector3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const float a = d1.Dot(d1), e = d2.Dot(d2), f = d2.Dot(r);
    float s = 0.0f, t = 0.0f;
    if (a <= 1e-12f && e <= 1e-12f) { c1 = p1; c2 = p2; return; }
    if (a <= 1e-12f) {
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const float c = d1.Dot(r);
        if (e <= 1e-12f) {
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const float b = d1.Dot(d2), denom = a * e - b * b;
            s = denom > 1e-12f ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) { t = 0.0f; s = std::clamp(-c / a, 0.0f, 1.0f); }
            else if (t > 1.0f) { t = 1.0f; s = std::clamp((b - c) / a, 0.0f, 1.0f); }
        }
    }
    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
}

// Menor distancia entre o eixo da capsula e o triangulo + pontos proximos.
float ClosestCapsuleAxisTriangle(const Math::Vector3& segA,
                                 const Math::Vector3& segB,
                                 const std::array<Math::Vector3, 3>& tri,
                                 Math::Vector3& onAxis,
                                 Math::Vector3& onTri) {
    float best = 1e30f;
    const auto consider = [&](const Math::Vector3& a, const Math::Vector3& t) {
        const float d = (a - t).LengthSquared();
        if (d < best) { best = d; onAxis = a; onTri = t; }
    };
    consider(segA, ClosestPointOnTriangle(segA, tri[0], tri[1], tri[2]));
    consider(segB, ClosestPointOnTriangle(segB, tri[0], tri[1], tri[2]));
    for (int i = 0; i < 3; ++i) {
        Math::Vector3 c1, c2;
        ClosestSegmentSegment(segA, segB, tri[i], tri[(i + 1) % 3], c1, c2);
        consider(c1, c2);
    }
    // Eixo furando o plano dentro do triangulo: distancia zero.
    const Math::Vector3 n = (tri[1] - tri[0]).Cross(tri[2] - tri[0]);
    const float denom = n.Dot(segB - segA);
    if (std::abs(denom) > 1e-12f) {
        const float t = n.Dot(tri[0] - segA) / denom;
        if (t >= 0.0f && t <= 1.0f) {
            const Math::Vector3 hit = segA + (segB - segA) * t;
            if ((ClosestPointOnTriangle(hit, tri[0], tri[1], tri[2]) - hit)
                    .LengthSquared() <= 1e-10f) {
                onAxis = hit; onTri = hit; return 0.0f;
            }
        }
    }
    return std::sqrt(best);
}

std::int64_t CellKey(int x, int y, int z) {
    // Hash espacial (celulas vizinhas nao colidem de forma util).
    std::uint64_t h = static_cast<std::uint64_t>(x * 73856093) ^
                      static_cast<std::uint64_t>(y * 19349663) ^
                      static_cast<std::uint64_t>(z * 83492791);
    return static_cast<std::int64_t>(h);
}

} // namespace

void RigidBody3D::SetMass(float value) noexcept {
    if (std::isfinite(value) && value > 1e-6f) {
        mass = value;
    }
}

float RigidBody3D::GetInverseMass() const noexcept {
    return type == BodyType3D::Dynamic && std::isfinite(mass) && mass > 1e-6f
        ? 1.0f / mass : 0.0f;
}

Collision::SphereCollider3D RigidBody3D::GetCollider() const noexcept {
    return {position, SafeNonNegative(radius)};
}

void RigidBody3D::ApplyForce(const Math::Vector3& force) noexcept {
    if (type == BodyType3D::Dynamic && IsFinite(force)) {
        accumulatedForce += force;
    }
}

void RigidBody3D::ApplyImpulse(const Math::Vector3& impulse) noexcept {
    if (type == BodyType3D::Dynamic && IsFinite(impulse)) {
        velocity += impulse * GetInverseMass();
    }
}

std::shared_ptr<RigidBody3D> PhysicsWorld3D::CreateBody(BodyType3D type) {
    auto body = std::make_shared<RigidBody3D>(type);
    AddBody(body);
    return body;
}

void PhysicsWorld3D::AddBody(std::shared_ptr<RigidBody3D> body) {
    if (body && std::find(bodies.begin(), bodies.end(), body) == bodies.end()) {
        bodies.push_back(std::move(body));
    }
}

void PhysicsWorld3D::RemoveBody(const std::shared_ptr<RigidBody3D>& body) {
    bodies.erase(std::remove(bodies.begin(), bodies.end(), body), bodies.end());
}

void PhysicsWorld3D::AddStaticBox(const Collision::AABBCollider3D& box) {
    if (IsFinite(box.center) && IsFinite(box.halfExtents)) staticBoxes.push_back(box);
}

void PhysicsWorld3D::AddStaticTriangle(
    const std::array<Math::Vector3, 3>& triangle) {
    if (!IsFinite(triangle[0]) || !IsFinite(triangle[1]) ||
        !IsFinite(triangle[2])) return;
    const Math::Vector3 edge1 = triangle[1] - triangle[0];
    const Math::Vector3 edge2 = triangle[2] - triangle[0];
    const Math::Vector3 cross = edge1.Cross(edge2);
    if (cross.LengthSquared() <= 1e-12f) return; // degenerado
    StaticTriangle tri;
    tri.v = triangle;
    tri.normal = cross.Normalized();
    tri.min = {std::min({triangle[0].x, triangle[1].x, triangle[2].x}),
               std::min({triangle[0].y, triangle[1].y, triangle[2].y}),
               std::min({triangle[0].z, triangle[1].z, triangle[2].z})};
    tri.max = {std::max({triangle[0].x, triangle[1].x, triangle[2].x}),
               std::max({triangle[0].y, triangle[1].y, triangle[2].y}),
               std::max({triangle[0].z, triangle[1].z, triangle[2].z})};
    staticTriangles.push_back(tri);
    triangleGridDirty = true;
}

void PhysicsWorld3D::AddStaticMeshTriangles(
    const std::vector<std::array<Math::Vector3, 3>>& triangles) {
    staticTriangles.reserve(staticTriangles.size() + triangles.size());
    for (const auto& triangle : triangles) AddStaticTriangle(triangle);
}

void PhysicsWorld3D::RebuildTriangleGrid() {
    triangleGrid.clear();
    largeTriangles.clear();
    triangleSeen.assign(staticTriangles.size(), 0);
    triangleQuery = 0;
    if (staticTriangles.empty()) { triangleGridDirty = false; return; }
    float extentSum = 0.0f;
    for (const auto& tri : staticTriangles) {
        extentSum += std::max({tri.max.x - tri.min.x, tri.max.y - tri.min.y,
                               tri.max.z - tri.min.z});
    }
    triangleCellSize = std::clamp(
        extentSum / static_cast<float>(staticTriangles.size()), 0.5f, 4.0f);
    const auto cellOf = [&](float v) {
        return static_cast<int>(std::floor(v / triangleCellSize));
    };
    for (std::uint32_t i = 0; i < staticTriangles.size(); ++i) {
        const auto& tri = staticTriangles[i];
        const int x0 = cellOf(tri.min.x), x1 = cellOf(tri.max.x);
        const int y0 = cellOf(tri.min.y), y1 = cellOf(tri.max.y);
        const int z0 = cellOf(tri.min.z), z1 = cellOf(tri.max.z);
        const std::int64_t cells = static_cast<std::int64_t>(x1 - x0 + 1) *
                                   (y1 - y0 + 1) * (z1 - z0 + 1);
        if (cells > 512) { largeTriangles.push_back(i); continue; }
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y)
                for (int z = z0; z <= z1; ++z)
                    triangleGrid[CellKey(x, y, z)].push_back(i);
    }
    triangleGridDirty = false;
}

void PhysicsWorld3D::ResolveMeshCollisions(RigidBody3D& body,
                                           float deltaTime) {
    if (staticTriangles.empty()) return;
    if (triangleGridDirty) RebuildTriangleGrid();
    // Contorno real: pontos da superficie do mesh dinamico contra
    // triangulos estaticos. Pe encosta no chao, cabeca no teto,
    // braco na parede - seguindo a silhueta, sem caixa/capsula.
    if (!body.collisionSamples.empty()) {
        const float skin = std::clamp(std::max(body.sampleSkin, 0.035f), 0.005f, 0.1f);
        Math::Vector3 sMin = body.collisionSamples[0];
        Math::Vector3 sMax = body.collisionSamples[0];
        for (const auto& o : body.collisionSamples) {
            sMin = {std::min(sMin.x,o.x),std::min(sMin.y,o.y),std::min(sMin.z,o.z)};
            sMax = {std::max(sMax.x,o.x),std::max(sMax.y,o.y),std::max(sMax.z,o.z)};
        }
        const Math::Vector3 from = body.previousPosition;
        const Math::Vector3 to = body.position;
        const float travel = (to - from).Length();
        // Corpo praticamente parado (descansando): nao varre a grade
        // nem testa centenas de amostras x triangulos a toa. A
        // gravidade do proximo passo move > isso e volta a testar.
        if (travel < 0.0005f && body.velocity.LengthSquared() < 0.0004f)
            return;
        const int slices = std::clamp(
            static_cast<int>(std::ceil(travel / 0.04f)), 1, 8);
        const auto cellOf = [&](float v) {
            return static_cast<int>(std::floor(v / triangleCellSize));
        };
        Math::Vector3 correction{0.0f, 0.0f, 0.0f};
        for (int slice = 1; slice <= slices; ++slice) {
            body.position = from + (to - from) *
                (static_cast<float>(slice) / static_cast<float>(slices)) + correction;
            for (int iteration = 0; iteration < 2; ++iteration) {
                const Math::Vector3 qMin = body.position + sMin -
                    Math::Vector3{skin+0.02f, skin+0.02f, skin+0.02f};
                const Math::Vector3 qMax = body.position + sMax +
                    Math::Vector3{skin+0.02f, skin+0.02f, skin+0.02f};
                ++triangleQuery;
                if (triangleQuery == 0) {
                    std::fill(triangleSeen.begin(), triangleSeen.end(), 0);
                    triangleQuery = 1;
                }
                float bestPen = 0.0f;
                Math::Vector3 bestNormal{0.0f, 1.0f, 0.0f};
                const auto testTri = [&](std::uint32_t idx) {
                    if (idx >= staticTriangles.size() ||
                        triangleSeen[idx] == triangleQuery) return;
                    triangleSeen[idx] = triangleQuery;
                    const auto& tri = staticTriangles[idx];
                    if (tri.max.x < qMin.x || tri.min.x > qMax.x ||
                        tri.max.y < qMin.y || tri.min.y > qMax.y ||
                        tri.max.z < qMin.z || tri.min.z > qMax.z) return;
                    for (const auto& offset : body.collisionSamples) {
                        const Math::Vector3 sample = body.position + offset;
                        if (sample.x < tri.min.x-skin || sample.x > tri.max.x+skin ||
                            sample.y < tri.min.y-skin || sample.y > tri.max.y+skin ||
                            sample.z < tri.min.z-skin || sample.z > tri.max.z+skin) continue;
                        const Math::Vector3 prev = from + offset;
                        Math::Vector3 n = tri.normal;
                        if (n.Dot(prev - tri.v[0]) < 0.0f) n = -n;
                        const float signedDist = n.Dot(sample - tri.v[0]);
                        const Math::Vector3 closest = ClosestPointOnTriangle(
                            sample, tri.v[0], tri.v[1], tri.v[2]);
                        const float dist = (sample - closest).Length();
                        float pen = 0.0f;
                        Math::Vector3 normal = n;
                        if (signedDist < skin && dist <= skin + std::max(-signedDist, 0.0f) + 0.001f &&
                            (closest - sample).LengthSquared() <=
                                (skin + std::max(-signedDist,0.0f)) *
                                (skin + std::max(-signedDist,0.0f))) {
                            // Dentro da faixa ou cruzou o plano: volta
                            // p/ o lado de onde veio (anti-tunel).
                            pen = skin - signedDist;
                            // Borda do triangulo: usa direcao real.
                            if (signedDist >= 0.0f && dist > 1e-6f &&
                                std::abs(dist - signedDist) > 0.001f) {
                                pen = skin - dist;
                                normal = (sample - closest) / dist;
                            }
                        }
                        if (pen > bestPen && pen < 2.0f) {
                            bestPen = pen;
                            bestNormal = normal;
                        }
                    }
                };
                for (int x = cellOf(qMin.x); x <= cellOf(qMax.x); ++x)
                    for (int y = cellOf(qMin.y); y <= cellOf(qMax.y); ++y)
                        for (int z = cellOf(qMin.z); z <= cellOf(qMax.z); ++z) {
                            const auto it = triangleGrid.find(CellKey(x, y, z));
                            if (it == triangleGrid.end()) continue;
                            for (const std::uint32_t idx : it->second) testTri(idx);
                        }
                for (const std::uint32_t idx : largeTriangles) testTri(idx);
                if (bestPen <= 0.0f) break;
                body.position += bestNormal * bestPen;
                correction += bestNormal * bestPen;
                const float vn = body.velocity.Dot(bestNormal);
                if (vn < 0.0f) body.velocity -= bestNormal * vn;
                if (bestNormal.y > 0.5f) {
                    const float fr = std::clamp(
                        SafeNonNegative(body.friction) * deltaTime * 8.0f,
                        0.0f, 1.0f);
                    body.velocity.x *= 1.0f - fr;
                    body.velocity.z *= 1.0f - fr;
                }
            }
        }
        return;
    }
    const float halfH = SafeNonNegative(
        body.buoyancyHalfHeight > 0.0f ? body.buoyancyHalfHeight
                                       : body.radius);
    const float capsuleR = std::clamp(
        std::min(SafeNonNegative(body.radius), halfH), 0.01f, 4.0f);
    const float segHalf = std::max(halfH - capsuleR, 0.0f);
    // Anti-tunel: anda do passo anterior ao atual em fatias menores
    // que o raio, resolvendo cada fatia (queda rapida nao fura).
    const Math::Vector3 from = body.previousPosition;
    const Math::Vector3 to = body.position;
    const float travel = (to - from).Length();
    const int slices = std::clamp(
        static_cast<int>(std::ceil(travel / std::max(capsuleR * 0.5f, 0.02f))),
        1, 8);
    Math::Vector3 correction{0.0f, 0.0f, 0.0f};
    for (int slice = 1; slice <= slices; ++slice) {
        body.position = from + (to - from) *
            (static_cast<float>(slice) / static_cast<float>(slices)) + correction;
        for (int iteration = 0; iteration < 3; ++iteration) {
            const Math::Vector3 segA = body.position +
                Math::Vector3{0.0f, -segHalf, 0.0f};
            const Math::Vector3 segB = body.position +
                Math::Vector3{0.0f, segHalf, 0.0f};
            const float reach = capsuleR + 0.02f;
            const Math::Vector3 qMin{body.position.x - reach,
                                     segA.y - reach, body.position.z - reach};
            const Math::Vector3 qMax{body.position.x + reach,
                                     segB.y + reach, body.position.z + reach};
            const auto cellOf = [&](float v) {
                return static_cast<int>(std::floor(v / triangleCellSize));
            };
            ++triangleQuery;
            if (triangleQuery == 0) { // estourou: limpa carimbos
                std::fill(triangleSeen.begin(), triangleSeen.end(), 0);
                triangleQuery = 1;
            }
            float bestPen = 0.0f;
            Math::Vector3 bestNormal{0.0f, 1.0f, 0.0f};
            const auto testTri = [&](std::uint32_t idx) {
                if (idx >= staticTriangles.size() ||
                    triangleSeen[idx] == triangleQuery) return;
                triangleSeen[idx] = triangleQuery;
                const auto& tri = staticTriangles[idx];
                if (tri.max.x < qMin.x || tri.min.x > qMax.x ||
                    tri.max.y < qMin.y || tri.min.y > qMax.y ||
                    tri.max.z < qMin.z || tri.min.z > qMax.z) return;
                Math::Vector3 onAxis, onTri;
                const float dist = ClosestCapsuleAxisTriangle(
                    segA, segB, tri.v, onAxis, onTri);
                const float pen = capsuleR - dist;
                if (pen <= bestPen) return;
                Math::Vector3 normal = onAxis - onTri;
                if (normal.LengthSquared() <= 1e-12f) {
                    // Eixo no plano: empurra p/ o lado de onde veio.
                    normal = tri.normal;
                    if (normal.Dot(from - onTri) < 0.0f) normal = -normal;
                } else {
                    normal = normal.Normalized();
                }
                bestPen = pen;
                bestNormal = normal;
            };
            for (int x = cellOf(qMin.x); x <= cellOf(qMax.x); ++x)
                for (int y = cellOf(qMin.y); y <= cellOf(qMax.y); ++y)
                    for (int z = cellOf(qMin.z); z <= cellOf(qMax.z); ++z) {
                        const auto it = triangleGrid.find(CellKey(x, y, z));
                        if (it == triangleGrid.end()) continue;
                        for (const std::uint32_t idx : it->second) testTri(idx);
                    }
            for (const std::uint32_t idx : largeTriangles) testTri(idx);
            if (bestPen <= 0.0f) break;
            body.position += bestNormal * bestPen;
            correction += bestNormal * bestPen;
            const float vn = body.velocity.Dot(bestNormal);
            if (vn < 0.0f) body.velocity -= bestNormal * vn;
            if (bestNormal.y > 0.5f) { // chao/rampa: atrito
                const float fr = std::clamp(
                    SafeNonNegative(body.friction) * deltaTime * 8.0f,
                    0.0f, 1.0f);
                body.velocity.x *= 1.0f - fr;
                body.velocity.z *= 1.0f - fr;
            }
        }
    }
}

void PhysicsWorld3D::Clear() noexcept {
    bodies.clear();
    staticBoxes.clear();
    staticTriangles.clear();
    triangleGrid.clear();
    largeTriangles.clear();
    triangleSeen.clear();
    triangleGridDirty = false;
    accumulator = 0.0f;
}

void PhysicsWorld3D::SetFixedTimeStep(float seconds) noexcept {
    if (std::isfinite(seconds) && seconds > 1e-5f) {
        fixedTimeStep = seconds;
        accumulator = std::min(accumulator, fixedTimeStep);
    }
}

void PhysicsWorld3D::SetMaxSubSteps(int count) noexcept {
    maxSubSteps = std::clamp(count, 1, 64);
}

void PhysicsWorld3D::SetGroundPlane(float height) noexcept {
    if (std::isfinite(height)) {
        groundHeight = height;
        groundPlaneEnabled = true;
    }
}

void PhysicsWorld3D::SetWater(const WaterSurface3D& surface) noexcept {
    if (!IsFinite(surface.flow) || !std::isfinite(surface.height) ||
        !std::isfinite(surface.density) || !std::isfinite(surface.drag) ||
        !std::isfinite(surface.waveHeight) || !std::isfinite(surface.waveSpeed) ||
        !std::isfinite(surface.waveScale)) {
        return;
    }
    water = surface;
    water.density = std::clamp(water.density, 0.0f, 2.0f);
    water.drag = std::clamp(water.drag, 0.0f, 20.0f);
    water.waveHeight = std::max(0.0f, water.waveHeight);
    water.waveSpeed = std::clamp(water.waveSpeed, 0.0f, 8.0f);
    water.waveScale = std::clamp(water.waveScale, 0.05f, 8.0f);
    waterEnabled = true;
}

bool PhysicsWorld3D::IsOverWater(float x, float z) const noexcept {
    if (!waterEnabled) return false;
    return (water.halfWidth <= 0.0f || std::abs(x - water.centerX) <= water.halfWidth) &&
           (water.halfLength <= 0.0f || std::abs(z - water.centerZ) <= water.halfLength);
}

// As MESMAS ondas de Gerstner do kWaterVert (GPURenderer3D.cpp): o objeto
// boia exatamente na onda que aparece na tela. Mudou la, mude aqui.
float PhysicsWorld3D::GetWaterSurfaceHeight(float x, float z) const noexcept {
    if (!waterEnabled || !std::isfinite(x) || !std::isfinite(z)) return water.height;
    struct Wave { float dx, dz, length, amp, speed; };
    static constexpr Wave kWaves[] = {
        { 1.00f,  0.25f, 14.0f, 0.42f,  1.00f}, { 0.70f,  0.80f, 9.0f, 0.26f,  1.07f},
        {-0.35f,  1.00f,  6.3f, 0.16f,  0.93f}, { 0.95f, -0.55f, 4.1f, 0.10f,  1.15f},
        {-0.80f,  0.35f,  2.7f, 0.06f,  1.21f}, { 0.20f, -1.00f, 1.8f, 0.035f, 1.33f}};
    const float H = std::min(water.waveHeight, 2.0f);
    const float steep = std::clamp(water.choppiness, 0.0f, 1.0f) * 0.9f + 0.1f;
    const float cell = std::max(water.halfWidth, water.halfLength) * 2.0f / 96.0f;
    const float targetX = x + water.flow.x * waterElapsedTime * 0.018f;
    const float targetZ = z + water.flow.z * waterElapsedTime * 0.018f;
    float px = targetX, pz = targetZ, height = 0.0f;
    // Gerstner desloca tambem na horizontal: 3 iteracoes acham o ponto de origem.
    for (int iteration = 0; iteration < 3; ++iteration) {
        float offX = 0.0f, offZ = 0.0f;
        height = 0.0f;
        for (const Wave& w : kWaves) {
            const float wavelength = w.length / water.waveScale;
            float lod = 1.0f;
            if (cell > 0.0f) {
                const float t = std::clamp((wavelength - cell * 3.0f) / (cell * 3.0f), 0.0f, 1.0f);
                lod = t * t * (3.0f - 2.0f * t);
            }
            if (lod <= 0.0f) continue;
            const float k = 6.2831853f / wavelength;
            const float c = std::sqrt(9.8f / k) * water.waveSpeed * 0.85f * w.speed;
            const float len = std::sqrt(w.dx * w.dx + w.dz * w.dz);
            const float dx = w.dx / len, dz = w.dz / len;
            const float f = k * (dx * px + dz * pz - c * waterElapsedTime);
            const float amp = H * w.amp;
            const float q = steep / (k * std::max(amp, 1e-4f) * 6.0f);
            const float horizontal = q * lod * amp * lod * std::cos(f);
            offX += dx * horizontal;
            offZ += dz * horizontal;
            height += amp * lod * std::sin(f);
        }
        if (water.halfWidth > 0.0f && water.halfLength > 0.0f) {
            const float rim = std::min(
                0.5f - std::abs(x - water.centerX) / (water.halfWidth * 2.0f),
                0.5f - std::abs(z - water.centerZ) / (water.halfLength * 2.0f));
            const float t = std::clamp(rim / 0.14f, 0.0f, 1.0f);
            const float calm = t * t * (3.0f - 2.0f * t);
            offX *= calm;
            offZ *= calm;
            height *= calm;
        }
        px = targetX - offX;
        pz = targetZ - offZ;
    }
    return water.height + height;
}

void PhysicsWorld3D::Step(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }

    const float maxFrameTime = fixedTimeStep * static_cast<float>(maxSubSteps);
    accumulator += std::min(deltaTime, maxFrameTime);
    int steps = 0;
    while (accumulator >= fixedTimeStep && steps < maxSubSteps) {
        SimulateStep(fixedTimeStep);
        accumulator -= fixedTimeStep;
        ++steps;
    }
    if (steps == maxSubSteps && accumulator >= fixedTimeStep) {
        accumulator = std::fmod(accumulator, fixedTimeStep);
    }

    if (steps > 0) {
        for (const auto& body : bodies) {
            if (body) body->ClearForces();
        }
    }
}

void PhysicsWorld3D::SimulateStep(float deltaTime) {
    waterElapsedTime += deltaTime;
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) {
            continue;
        }
        const float inverseMass = body->GetInverseMass();
        Math::Vector3 acceleration = gravity + body->accumulatedForce * inverseMass;

        if (IsOverWater(body->position.x, body->position.z)) {
            // Fundo/topo reais: origem nos pes nao e centro. Com a
            // conta simetrica antiga, o equilibrio do empuxo parava
            // com os pes bem acima da superficie (flutuando no ar).
            float bottomOffset = 0.0f, topOffset = 0.0f;
            BodyVerticalExtent(*body, bottomOffset, topOffset);
            const float height = std::max(topOffset - bottomOffset, 1e-6f);
            const float surface = GetWaterSurfaceHeight(body->position.x, body->position.z);
            const float lower = body->position.y + bottomOffset;
            const float upper = body->position.y + topOffset;
            float submergedFraction = 0.0f;
            if (upper <= surface) {
                // Totalmente submerso (antes caía aqui em 0: sem empuxo
                // nem arrasto, o corpo atravessava a água até o chão).
                submergedFraction = 1.0f;
            } else if (lower < surface) {
                const float submergedDepth = std::clamp(surface - lower, 0.0f, height);
                submergedFraction = submergedDepth / height;
            }

            if (submergedFraction > 0.0f) {
                // Empuxo: a água empurra para cima com força proporcional
                // à fração submersa e à densidade da água em relação à do
                // corpo. Com density == water.density o corpo fica neutro
                // quando totalmente submerso; mais leve flutua, mais
                // pesado afunda.
                const float bodyDensity = std::max(body->density, 0.05f);
                // Limite no empuxo: corpo muito leve nao e catapultado.
                acceleration -= gravity * (std::min(water.density / bodyDensity, 10.0f) * submergedFraction);
                const Math::Vector3 relativeFlow = water.flow - body->velocity;
                const float drag = std::clamp(
                    water.drag * submergedFraction, 0.0f, 20.0f);
                acceleration += relativeFlow * drag;
                // Arrasto quadratico (slam): entrar rapido na agua
                // freia muito mais que o arrasto linear sozinho --
                // o carro do video perde o embalo ao bater na
                // superficie em vez de atravessar afundando reto.
                // Coeficiente limitado p/ nao travar o corpo de vez.
                const float relSpeed = relativeFlow.Length();
                const float quadDrag = std::clamp(
                    water.drag * 0.055f * submergedFraction *
                        std::min(relSpeed, 18.0f),
                    0.0f, 1.6f);
                acceleration += relativeFlow * quadDrag;
                // Amortecimento vertical perto da superficie: sem
                // ele o empuxo devolve o corpo como borracha
                // (quica e entra de novo); com ele, assenta boiando.
                if (submergedFraction < 1.0f) {
                    acceleration.y -= body->velocity.y * 1.8f *
                                      submergedFraction;
                }
                // Perto da superficie, o corpo escorrega pela encosta da onda.
                if (submergedFraction < 1.0f && water.waveHeight > 0.0f) {
                    constexpr float e = 0.25f;
                    const float bx = body->position.x, bz = body->position.z;
                    const float slopeX = (GetWaterSurfaceHeight(bx + e, bz) -
                                          GetWaterSurfaceHeight(bx - e, bz)) / (2.0f * e);
                    const float slopeZ = (GetWaterSurfaceHeight(bx, bz + e) -
                                          GetWaterSurfaceHeight(bx, bz - e)) / (2.0f * e);
                    const float push = std::abs(gravity.y) * submergedFraction * 0.35f;
                    acceleration.x -= slopeX * push;
                    acceleration.z -= slopeZ * push;
                }
            }

            const bool wasInWater = body->inWater;
            const bool isInWater = submergedFraction > 0.05f;
            if (isInWater != wasInWater) {
                body->inWater = isInWater;
                if (onWaterInteraction) {
                    WaterInteraction3D interaction;
                    interaction.entered = isInWater;
                    interaction.exited = wasInWater;
                    interaction.submergedFraction = submergedFraction;
                    interaction.horizontalSpeed = std::clamp(
                        std::hypot(body->velocity.x, body->velocity.z),
                        0.0f, 30.0f);
                    // Queda cheia + parte do avanco: corpo voando
                    // para a frente tambem abre a superficie.
                    interaction.impactSpeed = std::clamp(
                        std::hypot(body->velocity.y,
                                   0.65f * interaction.horizontalSpeed),
                        0.0f, 30.0f);
                    onWaterInteraction(*body, interaction);
                }
            }
        } else if (body->inWater) {
            body->inWater = false;
            if (onWaterInteraction) {
                const float planar = std::hypot(body->velocity.x, body->velocity.z);
                onWaterInteraction(*body, WaterInteraction3D{
                    false, true, 0.0f,
                    std::clamp(std::hypot(body->velocity.y, 0.65f * planar),
                               0.0f, 30.0f),
                    std::clamp(planar, 0.0f, 30.0f)});
            }
        }

        body->velocity += acceleration * deltaTime;
        if (body->inWater && body->velocity.y > 0.0f) {
            // Agua segura a subida (a queda mantem o embalo); forma implicita e estavel.
            body->velocity.y /= 1.0f + (5.0f + 2.0f * std::abs(body->velocity.y)) * deltaTime;
        }
        const float damping = std::exp(-SafeNonNegative(body->linearDamping) * deltaTime);
        body->velocity *= damping;
        body->previousPosition = body->position;
        body->position += body->velocity * deltaTime;

        if (!IsFinite(body->position) || !IsFinite(body->velocity)) {
            body->position = Math::Vector3::Zero;
            body->velocity = Math::Vector3::Zero;
        }
    }

    for (size_t i = 0; i < bodies.size(); ++i) {
        const auto& bodyA = bodies[i];
        if (!bodyA || !bodyA->enabled) continue;
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            const auto& bodyB = bodies[j];
            if (!bodyB || !bodyB->enabled ||
                (bodyA->type == BodyType3D::Static && bodyB->type == BodyType3D::Static)) {
                continue;
            }

            const Collision::CollisionManifold3D manifold =
                Collision::Collision3D::TestSphereVsSphere(bodyA->GetCollider(), bodyB->GetCollider());
            if (!manifold.hasCollision) continue;

            const float inverseMassA = bodyA->GetInverseMass();
            const float inverseMassB = bodyB->GetInverseMass();
            const float inverseMassSum = inverseMassA + inverseMassB;
            if (inverseMassSum <= 0.0f) continue;

            const Math::Vector3 relativeVelocity = bodyB->velocity - bodyA->velocity;
            const float normalVelocity = relativeVelocity.Dot(manifold.normal);
            if (normalVelocity < 0.0f) {
                const float restitution = std::min(
                    SafeNonNegative(bodyA->restitution), SafeNonNegative(bodyB->restitution));
                const float impulseMagnitude =
                    -(1.0f + restitution) * normalVelocity / inverseMassSum;
                const Math::Vector3 impulse = manifold.normal * impulseMagnitude;
                bodyA->velocity -= impulse * inverseMassA;
                bodyB->velocity += impulse * inverseMassB;

                const Math::Vector3 afterNormalVelocity = bodyB->velocity - bodyA->velocity;
                const Math::Vector3 tangentVelocity =
                    afterNormalVelocity - manifold.normal * afterNormalVelocity.Dot(manifold.normal);
                const float tangentLength = tangentVelocity.Length();
                if (tangentLength > 1e-6f) {
                    const Math::Vector3 tangent = tangentVelocity / tangentLength;
                    float frictionImpulse = -afterNormalVelocity.Dot(tangent) / inverseMassSum;
                    const float friction = std::sqrt(
                        SafeNonNegative(bodyA->friction) * SafeNonNegative(bodyB->friction));
                    frictionImpulse = std::clamp(
                        frictionImpulse, -impulseMagnitude * friction, impulseMagnitude * friction);
                    const Math::Vector3 frictionVector = tangent * frictionImpulse;
                    bodyA->velocity -= frictionVector * inverseMassA;
                    bodyB->velocity += frictionVector * inverseMassB;
                }
            }

            const float correctionMagnitude =
                std::max(manifold.penetrationDepth - 0.001f, 0.0f) * 0.8f / inverseMassSum;
            const Math::Vector3 correction = manifold.normal * correctionMagnitude;
            bodyA->position -= correction * inverseMassA;
            bodyB->position += correction * inverseMassB;

            if (onCollision) {
                onCollision(*bodyA, *bodyB, manifold);
            }
        }
    }

    // Dinamico x mesh estatico: colisao em cada poligono.
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) continue;
        ResolveMeshCollisions(*body, deltaTime);
    }

    // Dinamico x caixa estatica (fallback sem mesh): sem isso o corpo so tinha
    // esfera x esfera e atravessava plataforma larga/fina ate a agua.
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) continue;
        float halfH = SafeNonNegative(
            body->buoyancyHalfHeight > 0.0f ? body->buoyancyHalfHeight : body->radius);
        if (!body->collisionSamples.empty()) {
            float minY = body->collisionSamples[0].y;
            for (const auto& o : body->collisionSamples) minY = std::min(minY, o.y);
            halfH = std::max(-minY + body->sampleSkin, 0.01f);
        }
        for (const auto& box : staticBoxes) {
            const float top = box.center.y + std::abs(box.halfExtents.y);
            const float restY = top + halfH;
            const bool overXZ =
                std::abs(body->position.x - box.center.x) <= std::abs(box.halfExtents.x) + body->radius * 0.5f &&
                std::abs(body->position.z - box.center.z) <= std::abs(box.halfExtents.z) + body->radius * 0.5f;
            // Varredura do topo: cruzou o descanso neste passo = pousa,
            // mesmo que a plataforma seja fina (anti-tunel).
            if (overXZ && body->velocity.y <= 0.0f &&
                body->previousPosition.y >= restY - 0.02f &&
                body->position.y < restY) {
                body->position.y = restY;
                body->velocity.y = 0.0f;
                const float fr = std::clamp(SafeNonNegative(body->friction) * deltaTime * 8.0f, 0.0f, 1.0f);
                body->velocity.x *= 1.0f - fr;
                body->velocity.z *= 1.0f - fr;
                continue;
            }
            // Penetrou de lado/baixo: empurra para fora (normal da
            // funcao aponta da esfera para a caixa, entao inverte).
            auto manifold = Collision::Collision3D::TestSphereVsAABB(
                {body->position, halfH}, box);
            if (!manifold.hasCollision) continue;
            body->position -= manifold.normal * manifold.penetrationDepth;
            const float vn = body->velocity.Dot(manifold.normal);
            if (vn > 0.0f) body->velocity -= manifold.normal * vn;
        }
    }

    if (!groundPlaneEnabled) return;
    for (const auto& body : bodies) {
        if (!body || !body->enabled || body->type != BodyType3D::Dynamic) continue;
        // Mesma meia-altura vertical usada na água (ComputeNodeVerticalHalfHeight):
        // body->radius é o raio da esfera de colisão (cresce com largura/
        // profundidade) e não deve decidir a altura de descanso no chão.
        float radius = SafeNonNegative(
            body->buoyancyHalfHeight > 0.0f ? body->buoyancyHalfHeight : body->radius);
        if (!body->collisionSamples.empty()) {
            float minY = body->collisionSamples[0].y;
            for (const auto& o : body->collisionSamples) minY = std::min(minY, o.y);
            radius = std::max(-minY + body->sampleSkin, 0.01f);
        }
        const float penetration = groundHeight + radius - body->position.y;
        if (penetration <= 0.0f) continue;

        body->position.y += penetration;
        if (body->velocity.y < 0.0f) {
            body->velocity.y = -body->velocity.y * std::clamp(
                SafeNonNegative(body->restitution), 0.0f, 1.0f);
        }
        const float friction = std::clamp(SafeNonNegative(body->friction) * deltaTime, 0.0f, 1.0f);
        body->velocity.x *= 1.0f - friction;
        body->velocity.z *= 1.0f - friction;
    }
}

} // namespace Sharp::Physics
