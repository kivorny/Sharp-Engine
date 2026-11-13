#pragma once
#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/2D/Math/Vector2.hpp"
#include <cstdint>
namespace Sharp::Geometry {
struct Vertex3D {
 Math::Vector3 position{0,0,0}; Math::Vector3 normal{0,0,1}; Math::Vector2 uv{0,0}; uint32_t color=0xFFFFFFFF;
 Math::Vector3 tangent{1,0,0}; Math::Vector3 bitangent{0,1,0};
 constexpr Vertex3D()=default;
 constexpr Vertex3D(const Math::Vector3& p,const Math::Vector3& n={0,0,1},const Math::Vector2& tex={0,0},uint32_t c=0xFFFFFFFF):position(p),normal(n),uv(tex),color(c){}
 constexpr Vertex3D(const Math::Vector3&p,const Math::Vector3&n,const Math::Vector2&tex,uint32_t c,const Math::Vector3&t,const Math::Vector3&b):position(p),normal(n),uv(tex),color(c),tangent(t),bitangent(b){}
};
}
namespace Sharp { using Geometry::Vertex3D; }
