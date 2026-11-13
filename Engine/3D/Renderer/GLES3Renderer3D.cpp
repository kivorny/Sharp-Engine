#include "Engine/3D/Renderer/GLES3Renderer3D.hpp"
#include <algorithm>
#include <cstddef>
#include <array>
#include <vector>
#include <iostream>
#if defined(ANDROID)||defined(__ANDROID__)||defined(SHARP_HAS_GLES3)
#define SHARP_HAS_GL 1
#include <GLES3/gl3.h>
#else
#define SHARP_HAS_GL 0
#endif
namespace Sharp::Renderer {
GLES3Renderer3D::GLES3Renderer3D()=default;
GLES3Renderer3D::~GLES3Renderer3D(){Shutdown();}
bool GLES3Renderer3D::Initialize(){
#if SHARP_HAS_GL
 if(m_Initialized)return true;
 if(!CompileShaders())return false;
 glGenVertexArrays(1,&m_SkyVAO);glGenBuffers(1,&m_SkyVBO);glBindVertexArray(m_SkyVAO);glBindBuffer(GL_ARRAY_BUFFER,m_SkyVBO);const float q[]={-1,-1,3,-1,-1,3};glBufferData(GL_ARRAY_BUFFER,sizeof(q),q,GL_STATIC_DRAW);glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(float),nullptr);glBindVertexArray(0);
 glGenVertexArrays(1,&m_DynamicVAO);glGenBuffers(1,&m_DynamicVBO);glGenBuffers(1,&m_DynamicEBO);glGenVertexArrays(1,&m_LineVAO);glGenBuffers(1,&m_LineVBO);m_GridCacheValid=false;m_GridVertexCount=0;
 uint8_t white[]={255,255,255,255},normal[]={128,128,255,255};glGenTextures(1,&m_DefaultWhiteTexture);glBindTexture(GL_TEXTURE_2D,m_DefaultWhiteTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,white);glGenTextures(1,&m_DefaultNormalTexture);glBindTexture(GL_TEXTURE_2D,m_DefaultNormalTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,normal);m_Initialized=true;if(m_Width&&m_Height)CreateFramebuffer();return true;
#else
 return false;
#endif
}
void GLES3Renderer3D::Shutdown(){
#if SHARP_HAS_GL
 if(!m_Initialized)return;DestroyFramebuffer();DestroyShaders();for(auto&x:m_TextureCache)glDeleteTextures(1,&x.second);if(m_DefaultWhiteTexture)glDeleteTextures(1,&m_DefaultWhiteTexture);if(m_DefaultNormalTexture)glDeleteTextures(1,&m_DefaultNormalTexture);glDeleteVertexArrays(1,&m_SkyVAO);glDeleteBuffers(1,&m_SkyVBO);glDeleteVertexArrays(1,&m_DynamicVAO);glDeleteBuffers(1,&m_DynamicVBO);glDeleteBuffers(1,&m_DynamicEBO);glDeleteVertexArrays(1,&m_LineVAO);glDeleteBuffers(1,&m_LineVBO);m_Initialized=false;
#endif
}
bool GLES3Renderer3D::CreateFramebuffer(){
#if SHARP_HAS_GL
 DestroyFramebuffer();glGenFramebuffers(1,&m_FBO);glBindFramebuffer(GL_FRAMEBUFFER,m_FBO);glGenTextures(1,&m_ColorTexture);glBindTexture(GL_TEXTURE_2D,m_ColorTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,m_Width,m_Height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,m_ColorTexture,0);glGenRenderbuffers(1,&m_DepthRBO);glBindRenderbuffer(GL_RENDERBUFFER,m_DepthRBO);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,m_Width,m_Height);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,m_DepthRBO);bool ok=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;glBindFramebuffer(GL_FRAMEBUFFER,0);return ok;
#else
 return false;
#endif
}
void GLES3Renderer3D::DestroyFramebuffer(){
#if SHARP_HAS_GL
 if(m_DepthRBO)glDeleteRenderbuffers(1,&m_DepthRBO);if(m_ColorTexture)glDeleteTextures(1,&m_ColorTexture);if(m_FBO)glDeleteFramebuffers(1,&m_FBO);
#endif
 m_DepthRBO=m_ColorTexture=m_FBO=0;}
void GLES3Renderer3D::Resize(int w,int h){if(w<=0||h<=0)return;if(w==m_Width&&h==m_Height&&(!m_Initialized||m_FBO))return;m_Width=w;m_Height=h;if(m_Initialized)CreateFramebuffer();}
void GLES3Renderer3D::BeginFrame(){
#if SHARP_HAS_GL
 if(!m_Initialized&&!Initialize())return;if(!m_FBO)CreateFramebuffer();glBindFramebuffer(GL_FRAMEBUFFER,m_FBO);glViewport(0,0,m_Width,m_Height);
#endif
}
void GLES3Renderer3D::EndFrame(){
#if SHARP_HAS_GL
 glBindFramebuffer(GL_FRAMEBUFFER,0);
#endif
}
void GLES3Renderer3D::Clear(const Color&c,float d){
#if SHARP_HAS_GL
 glClearColor(c.r,c.g,c.b,c.a);glClearDepthf(d);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
#else
 (void)c;(void)d;
#endif
}
void GLES3Renderer3D::ClearDepth(float d){
#if SHARP_HAS_GL
 glClearDepthf(d);glClear(GL_DEPTH_BUFFER_BIT);
#else
 (void)d;
#endif
}
void GLES3Renderer3D::SetLightDirection(const Math::Vector3&v){m_LightDirection=v.Normalized();}void GLES3Renderer3D::SetLightColor(const Color&v){m_LightColor=v;}void GLES3Renderer3D::SetAmbientIntensity(float v){m_AmbientIntensity=v;}void GLES3Renderer3D::SetDiffuseStrength(float v){m_DiffuseStrength=v;}void GLES3Renderer3D::SetSpecularStrength(float v){m_SpecularStrength=v;}void GLES3Renderer3D::SetShininess(float v){m_Shininess=v;}void GLES3Renderer3D::SetToneMappingEnabled(bool v){m_ToneMappingEnabled=v;}void GLES3Renderer3D::SetExposure(float v){m_Exposure=std::max(0.0f,v);}void GLES3Renderer3D::SetGammaCorrectionEnabled(bool v){m_GammaCorrectionEnabled=v;}void GLES3Renderer3D::SetGamma(float v){m_Gamma=std::max(.1f,v);}void GLES3Renderer3D::SetFog(const FogSettings&v){m_Fog=v;}void GLES3Renderer3D::SetSky(const SkySettings&v){m_Sky=v;m_SkyEnabled=true;}void GLES3Renderer3D::ClearSky(){m_SkyEnabled=false;}
uint32_t GLES3Renderer3D::CompileShader(uint32_t type,const char*src){
#if SHARP_HAS_GL
 GLuint s=glCreateShader(type);glShaderSource(s,1,&src,nullptr);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){glDeleteShader(s);return 0;}return s;
#else
 (void)type;(void)src;return 0;
#endif
}
uint32_t GLES3Renderer3D::LinkProgram(uint32_t vs,uint32_t fs){
#if SHARP_HAS_GL
 GLuint p=glCreateProgram();glAttachShader(p,vs);glAttachShader(p,fs);glLinkProgram(p);GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);return 0;}return p;
#else
 (void)vs;(void)fs;return 0;
#endif
}
bool GLES3Renderer3D::CompileShaders(){
#if SHARP_HAS_GL
 const char*vs=R"(#version 300 es
precision highp float;layout(location=0)in vec3 p;layout(location=1)in vec3 n;layout(location=2)in vec2 uv;layout(location=3)in uint c;layout(location=4)in vec3 t;layout(location=5)in vec3 b;uniform mat4 model,view,projection;out vec3 N;out vec3 T;out vec3 B;out vec2 U;out vec3 P;void main(){vec4 w=model*vec4(p,1);P=w.xyz;mat3 nm=mat3(transpose(inverse(model)));N=normalize(nm*n);T=normalize(mat3(model)*t);B=normalize(mat3(model)*b);U=uv;gl_Position=projection*view*w;})";
 const char*fs=R"(#version 300 es
precision highp float;in vec3 N;in vec3 T;in vec3 B;in vec2 U;in vec3 P;out vec4 color;uniform vec4 albedo;uniform vec3 lightDir;uniform vec4 lightColor;uniform float ambient,diffuse,metallic,roughness,specular,emissive,exposure,gamma;uniform sampler2D albedoMap,normalMap,metallicMap,roughnessMap,aoMap,emissiveMap;uniform int hasAlbedo,hasNormal,hasMetallic,hasRoughness,hasAO,hasEmissive;uniform int fogEnabled;uniform vec4 fogColor;uniform float fogStart,fogEnd;uniform vec3 cameraPos;uniform vec2 uvTiling,uvOffset;void main(){vec2 texUV=U*uvTiling+uvOffset;vec4 base=albedo;if(hasAlbedo==1)base*=texture(albedoMap,texUV);vec3 n=normalize(N);if(hasNormal==1){vec3 tangentNormal=texture(normalMap,texUV).xyz*2.-1.;n=normalize(mat3(normalize(T),normalize(B),normalize(N))*tangentNormal);}float m=metallic;if(hasMetallic==1)m*=texture(metallicMap,texUV).r;float r=roughness;if(hasRoughness==1)r*=texture(roughnessMap,texUV).r;float ao=hasAO==1?texture(aoMap,texUV).r:1.;float d=max(dot(n,normalize(-lightDir)),0.);vec3 col=base.rgb*(ambient+diffuse*d)*lightColor.rgb*ao+vec3(emissive);if(hasEmissive==1)col+=texture(emissiveMap,texUV).rgb*emissive;col=vec3(1)-exp(-col*exposure);col=pow(max(col,vec3(0)),vec3(1./gamma));if(fogEnabled==1){float f=clamp((length(cameraPos-P)-fogStart)/max(fogEnd-fogStart,0.001),0.,1.);col=mix(col,fogColor.rgb,f);}color=vec4(col,base.a);})";
 const char*sv=R"(#version 300 es
precision highp float;layout(location=0)in vec2 p;out vec2 uv;void main(){uv=p*.5+.5;gl_Position=vec4(p,1,1);})";
 const char*sf=R"(#version 300 es
precision highp float;in vec2 uv;out vec4 color;uniform vec4 zenith,horizon,ground;void main(){float h=clamp(uv.y,0.,1.);color=vec4(mix(mix(ground.rgb,horizon.rgb,smoothstep(0.,.55,h)),zenith.rgb,smoothstep(.45,1.,h)),1);})";
 const char*lv=R"(#version 300 es
precision highp float;layout(location=0)in vec3 p;layout(location=1)in vec4 c;uniform mat4 vp;out vec4 C;void main(){C=c;gl_Position=vp*vec4(p,1);})";const char*lf=R"(#version 300 es
precision highp float;in vec4 C;out vec4 color;void main(){color=C;})";
 GLuint a=CompileShader(GL_VERTEX_SHADER,vs),b=CompileShader(GL_FRAGMENT_SHADER,fs);m_MeshProgram=LinkProgram(a,b);glDeleteShader(a);glDeleteShader(b);a=CompileShader(GL_VERTEX_SHADER,sv);b=CompileShader(GL_FRAGMENT_SHADER,sf);m_SkyProgram=LinkProgram(a,b);glDeleteShader(a);glDeleteShader(b);a=CompileShader(GL_VERTEX_SHADER,lv);b=CompileShader(GL_FRAGMENT_SHADER,lf);m_LineProgram=LinkProgram(a,b);glDeleteShader(a);glDeleteShader(b);return m_MeshProgram&&m_SkyProgram&&m_LineProgram;
#else
 return false;
#endif
}
void GLES3Renderer3D::DestroyShaders(){
#if SHARP_HAS_GL
 if(m_MeshProgram)glDeleteProgram(m_MeshProgram);if(m_SkyProgram)glDeleteProgram(m_SkyProgram);if(m_LineProgram)glDeleteProgram(m_LineProgram);
#endif
 m_MeshProgram=m_SkyProgram=m_LineProgram=0;}
uint32_t GLES3Renderer3D::GetOrCreateGLTexture(const std::shared_ptr<Texture2D>&t){
#if SHARP_HAS_GL
 if(!t||!t->IsValid())return m_DefaultWhiteTexture;auto i=m_TextureCache.find(t.get());if(i!=m_TextureCache.end())return i->second;GLuint id;glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,t->GetWidth(),t->GetHeight(),0,GL_RGBA,GL_UNSIGNED_BYTE,t->GetData());glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);m_TextureCache[t.get()]=id;return id;
#else
 (void)t;return 0;
#endif
}
void GLES3Renderer3D::SetupMaterialUniforms(const Material3D&m){
#if SHARP_HAS_GL
 auto L=[&](const char*n){return glGetUniformLocation(m_MeshProgram,n);};glUniform4f(L("albedo"),m.albedo.r,m.albedo.g,m.albedo.b,m.albedo.a);glUniform3f(L("lightDir"),m_LightDirection.x,m_LightDirection.y,m_LightDirection.z);glUniform4f(L("lightColor"),m_LightColor.r,m_LightColor.g,m_LightColor.b,m_LightColor.a);glUniform1f(L("ambient"),m_AmbientIntensity);glUniform1f(L("diffuse"),m_DiffuseStrength);glUniform1f(L("metallic"),m.metallic);glUniform1f(L("roughness"),m.roughness);glUniform1f(L("specular"),m_SpecularStrength);glUniform1f(L("emissive"),m.emissive);glUniform1f(L("exposure"),m_Exposure);glUniform1f(L("gamma"),m_Gamma);glUniform2f(L("uvTiling"),m.uvTiling.x,m.uvTiling.y);glUniform2f(L("uvOffset"),m.uvOffset.x,m.uvOffset.y);glUniform1i(L("fogEnabled"),m_Fog.enabled?1:0);glUniform4f(L("fogColor"),m_Fog.color.r,m_Fog.color.g,m_Fog.color.b,m_Fog.color.a);glUniform1f(L("fogStart"),m_Fog.start);glUniform1f(L("fogEnd"),m_Fog.end);std::shared_ptr<Texture2D>maps[]={m.albedoMap,m.normalMap,m.metallicMap,m.roughnessMap,m.aoMap,m.emissiveMap};const char*names[]={"albedoMap","normalMap","metallicMap","roughnessMap","aoMap","emissiveMap"};const char*flags[]={"hasAlbedo","hasNormal","hasMetallic","hasRoughness","hasAO","hasEmissive"};for(int i=0;i<6;++i){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,maps[i]?GetOrCreateGLTexture(maps[i]):m_DefaultWhiteTexture);glUniform1i(L(names[i]),i);glUniform1i(L(flags[i]),maps[i]&&maps[i]->IsValid()?1:0);}
#else
 (void)m;
#endif
}
void GLES3Renderer3D::DrawSky(const Camera3D&c){
#if SHARP_HAS_GL
 if(!m_Initialized||!m_SkyEnabled)return;glDisable(GL_DEPTH_TEST);glUseProgram(m_SkyProgram);glBindVertexArray(m_SkyVAO);glUniform4f(glGetUniformLocation(m_SkyProgram,"zenith"),m_Sky.zenithColor.r,m_Sky.zenithColor.g,m_Sky.zenithColor.b,m_Sky.zenithColor.a);glUniform4f(glGetUniformLocation(m_SkyProgram,"horizon"),m_Sky.horizonColor.r,m_Sky.horizonColor.g,m_Sky.horizonColor.b,m_Sky.horizonColor.a);glUniform4f(glGetUniformLocation(m_SkyProgram,"ground"),m_Sky.groundColor.r,m_Sky.groundColor.g,m_Sky.groundColor.b,m_Sky.groundColor.a);glDrawArrays(GL_TRIANGLES,0,3);glBindVertexArray(0);glEnable(GL_DEPTH_TEST);
#else
 (void)c;
#endif
}
void GLES3Renderer3D::DrawGrid(const Camera3D&c,float spacing,const Color&color){
#if SHARP_HAS_GL
 if(!m_Initialized)return;spacing=std::max(1.0f,spacing);if(!m_GridCacheValid||spacing!=m_CachedGridSpacing||color!=m_CachedGridColor){std::vector<float>d;for(int i=-100;i<=100;i+=std::max(1,(int)spacing)){for(auto v: {std::array<float,3>{(float)i,0,-100},std::array<float,3>{(float)i,0,100},std::array<float,3>{-100,0,(float)i},std::array<float,3>{100,0,(float)i}}){d.insert(d.end(),v.begin(),v.end());d.insert(d.end(),{color.r,color.g,color.b,color.a});}}m_GridVertexCount=(int)(d.size()/7);m_CachedGridSpacing=spacing;m_CachedGridColor=color;m_GridCacheValid=true;glBindBuffer(GL_ARRAY_BUFFER,m_LineVBO);glBufferData(GL_ARRAY_BUFFER,d.size()*sizeof(float),d.data(),GL_STATIC_DRAW);}Math::Matrix4x4 vp=c.GetProjectionMatrix()*c.GetViewMatrix();glUseProgram(m_LineProgram);glUniformMatrix4fv(glGetUniformLocation(m_LineProgram,"vp"),1,GL_FALSE,vp.m.data());glBindVertexArray(m_LineVAO);glBindBuffer(GL_ARRAY_BUFFER,m_LineVBO);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,7*sizeof(float),nullptr);glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,7*sizeof(float),(void*)(3*sizeof(float)));glDrawArrays(GL_LINES,0,m_GridVertexCount);glBindVertexArray(0);
#else
 (void)c;(void)spacing;(void)color;
#endif
}
void GLES3Renderer3D::DrawMesh(const Geometry::Mesh3D&m,const Math::Transform3D&t,const Camera3D&c,const Material3D&mat){DrawMesh(m,t.GetWorldMatrix(),c,mat);}void GLES3Renderer3D::DrawMesh(const Geometry::Mesh3D&m,const Math::Matrix4x4&model,const Camera3D&c,const Material3D&mat){
#if SHARP_HAS_GL
 if(!m_Initialized||m.vertices.empty())return;glUseProgram(m_MeshProgram);glUniformMatrix4fv(glGetUniformLocation(m_MeshProgram,"model"),1,GL_FALSE,model.m.data());Math::Matrix4x4 view=c.GetViewMatrix(),proj=c.GetProjectionMatrix();glUniformMatrix4fv(glGetUniformLocation(m_MeshProgram,"view"),1,GL_FALSE,view.m.data());glUniformMatrix4fv(glGetUniformLocation(m_MeshProgram,"projection"),1,GL_FALSE,proj.m.data());SetupMaterialUniforms(mat);glUniform3f(glGetUniformLocation(m_MeshProgram,"cameraPos"),c.position.x,c.position.y,c.position.z);glBindVertexArray(m_DynamicVAO);glBindBuffer(GL_ARRAY_BUFFER,m_DynamicVBO);glBufferData(GL_ARRAY_BUFFER,m.vertices.size()*sizeof(Geometry::Vertex3D),m.vertices.data(),GL_DYNAMIC_DRAW);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m_DynamicEBO);glBufferData(GL_ELEMENT_ARRAY_BUFFER,m.indices.size()*sizeof(uint32_t),m.indices.data(),GL_DYNAMIC_DRAW);GLsizei s=sizeof(Geometry::Vertex3D);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,s,(void*)offsetof(Geometry::Vertex3D,position));glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,s,(void*)offsetof(Geometry::Vertex3D,normal));glEnableVertexAttribArray(2);glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,s,(void*)offsetof(Geometry::Vertex3D,uv));glDisableVertexAttribArray(3);glVertexAttribI4ui(3,255,255,255,255);glEnableVertexAttribArray(4);glVertexAttribPointer(4,3,GL_FLOAT,GL_FALSE,s,(void*)offsetof(Geometry::Vertex3D,tangent));glEnableVertexAttribArray(5);glVertexAttribPointer(5,3,GL_FLOAT,GL_FALSE,s,(void*)offsetof(Geometry::Vertex3D,bitangent));glDrawElements(GL_TRIANGLES,m.indices.size(),GL_UNSIGNED_INT,nullptr);glBindVertexArray(0);
#else
 (void)m;(void)model;(void)c;(void)mat;
#endif
}
}
