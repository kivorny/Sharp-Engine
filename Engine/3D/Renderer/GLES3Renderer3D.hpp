#pragma once
#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Geometry/Mesh3D.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"
#include "Engine/3D/Math/Transform3D.hpp"
#include "Engine/3D/Renderer/Material3D.hpp"
#include "Engine/3D/Renderer/Sky.hpp"
#include <cstdint>
#include <memory>
#include <unordered_map>
namespace Sharp::Renderer {
class GLES3Renderer3D {
public:
 GLES3Renderer3D(); ~GLES3Renderer3D(); GLES3Renderer3D(const GLES3Renderer3D&)=delete; GLES3Renderer3D& operator=(const GLES3Renderer3D&)=delete;
 bool Initialize(); void Shutdown(); bool IsInitialized()const{return m_Initialized;}
 void Resize(int w,int h); int GetWidth()const{return m_Width;} int GetHeight()const{return m_Height;}
 uint32_t GetColorTexture()const{return m_ColorTexture;} uint32_t GetFramebuffer()const{return m_FBO;}
 void BeginFrame(); void EndFrame(); void Clear(const Color& color=Color::Black,float depth=1.0f); void ClearDepth(float depth=1.0f); void SetLightDirection(const Math::Vector3&); void SetLightColor(const Color&); void SetAmbientIntensity(float); void SetDiffuseStrength(float); void SetSpecularStrength(float); void SetShininess(float); void SetToneMappingEnabled(bool); void SetExposure(float); float GetExposure()const{return m_Exposure;} void SetGammaCorrectionEnabled(bool); void SetGamma(float); void SetFog(const FogSettings&); void SetSky(const SkySettings&); void ClearSky(); void DrawSky(const Camera3D&); void DrawGrid(const Camera3D&,float spacing=1.0f,const Color& color=Color(1,1,1,0.25f));
 void DrawMesh(const Geometry::Mesh3D&,const Math::Matrix4x4&,const Camera3D&,const Material3D&); void DrawMesh(const Geometry::Mesh3D&,const Math::Transform3D&,const Camera3D&,const Material3D&);
private:
 bool CreateFramebuffer(); void DestroyFramebuffer(); bool CompileShaders(); void DestroyShaders(); uint32_t CompileShader(uint32_t,const char*); uint32_t LinkProgram(uint32_t,uint32_t); uint32_t GetOrCreateGLTexture(const std::shared_ptr<Texture2D>&); void SetupMaterialUniforms(const Material3D&);
 bool m_Initialized=false; int m_Width=0,m_Height=0; uint32_t m_FBO=0,m_ColorTexture=0,m_DepthRBO=0,m_MeshProgram=0,m_SkyProgram=0,m_LineProgram=0,m_SkyVAO=0,m_SkyVBO=0,m_LineVAO=0,m_LineVBO=0,m_DynamicVAO=0,m_DynamicVBO=0,m_DynamicEBO=0; float m_CachedGridSpacing=0.0f; Color m_CachedGridColor{Color::Transparent}; bool m_GridCacheValid=false; int m_GridVertexCount=0; Math::Vector3 m_LightDirection{0,-1,0}; Color m_LightColor{Color::White}; float m_AmbientIntensity=.25f,m_DiffuseStrength=.8f,m_SpecularStrength=.3f,m_Shininess=32,m_Exposure=1,m_Gamma=2.2f; bool m_ToneMappingEnabled=true,m_GammaCorrectionEnabled=true; FogSettings m_Fog; SkySettings m_Sky; bool m_SkyEnabled=false; std::unordered_map<const Texture2D*,uint32_t> m_TextureCache; uint32_t m_DefaultWhiteTexture=0,m_DefaultNormalTexture=0;
};
}
namespace Sharp { using Renderer::GLES3Renderer3D; }
