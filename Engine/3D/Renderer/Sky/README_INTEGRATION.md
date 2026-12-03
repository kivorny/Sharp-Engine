# SkyGL Integration — Sharp Engine

Pasta: `Engine/3D/Renderer/Sky/`

Contém o sistema de céu e nuvens volumétricas do [SkyGL](https://github.com/kotivas/skygl)
integrado à Sharp Engine, sem nenhuma simplificação dos algoritmos originais.

---

## Estrutura

```
Engine/3D/Renderer/Sky/
├── SkyGLIntegration.hpp   ← Bridge: Sharp ↔ SkyGL (ponto de entrada)
├── SkyGLIntegration.cpp   ← Implementação do bridge
│
├── shaders/               ← GLSL puro do SkyGL (inalterado)
│   ├── atmosphere/        ← Bruneton: transmittância, scattering, irradiância
│   │   ├── atmosphere.glsl                   (include hub)
│   │   ├── uniforms.glsl                     (UBO / constantes físicas)
│   │   ├── transmittance_functions.glsl
│   │   ├── scattering_functions.glsl
│   │   ├── irradiance_functions.glsl
│   │   ├── rendering_functions.glsl
│   │   ├── utility.glsl
│   │   ├── constants.glsl
│   │   ├── compute_transmittance_cs.glsl
│   │   ├── compute_direct_irradiance_cs.glsl
│   │   ├── compute_indirect_irradiance_cs.glsl
│   │   ├── compute_single_scattering_cs.glsl
│   │   ├── compute_multiple_scattering_cs.glsl
│   │   ├── compute_scattering_density_cs.glsl
│   │   ├── clear_2d_cs.glsl
│   │   └── clear_3d_cs.glsl
│   │
│   ├── clouds/
│   │   ├── base_noise.comp    ← Compute: gera textura 3D Perlin-Worley 128³
│   │   └── detail_noise.comp  ← Compute: gera textura 3D Worley 32³
│   │
│   ├── ray.vert          ← Vertex: raio por fragmento (fullscreen quad)
│   ├── sky_pass.frag     ← Frag: céu Bruneton (transmittância + scattering)
│   ├── clouds_pass.frag  ← Frag: raymarching volumétrico + nuvens alto/cirrus
│   ├── compose.vert / compose.frag  ← Tonemapping Hable, composição sky+clouds
│   ├── noise.glsl        ← Simplex 3D + Worley 3D (by Ashima Arts / Gustavson)
│   └── utility.glsl      ← remap, saturate, triplanar, raySphereIntersect
│
├── src/                   ← C++ do SkyGL (inalterado, namespace Sky::)
│   ├── Sky/
│   │   ├── SkySystem.hpp / .cpp        ← Orquestrador principal
│   │   ├── Constants.hpp               ← Resoluções de FBO, constantes físicas
│   │   ├── Sun.hpp                     ← Posição solar astronômica
│   │   ├── Weather.hpp / .cpp          ← Tipos, gerador de mapas de clima
│   │   ├── Atmosphere/
│   │   │   ├── AtmosphereModel.hpp/.cpp ← Pré-computação Bruneton (GPU)
│   │   │   └── TextureBuffer.hpp/.cpp   ← Buffers de textura do modelo
│   │   └── Clouds/
│   │       ├── CloudsModel.hpp/.cpp     ← Upload noise, weather, UBO params
│   ├── Gl/
│   │   ├── Shader.hpp/.cpp            ← Wrapper RAII (Shader + ComputeShader)
│   │   ├── Texture.hpp/.cpp           ← Wrapper RAII (Texture2D + Texture3D)
│   │   ├── UniformBuffer.hpp/.cpp     ← Wrapper UBO
│   │   └── GlUtils.hpp/.cpp           ← CreateFrameBuffer, CreateQuadVO
│   ├── Noise.hpp / Noise.cpp          ← Perlin + Worley CPU (gerador de mapas)
│   └── Utils.hpp / Utils.cpp          ← PTR_SAFE_DELETE, misc
│
└── res/
    ├── cirrus.png   ← Textura de nuvens cirrus (canal R do highCloudsMap)
    └── alto.png     ← Textura de nuvens alto (canal G do highCloudsMap)
```

---

## Como usar (C++)

```cpp
#include "Engine/3D/Renderer/Sky/SkyGLIntegration.hpp"

// --- setup (após glfw/glad iniciados) ---
Sharp::Renderer::SkyGLBridge sky;
sky.initialize(
    "Engine/3D/Renderer/Sky/shaders",   // caminho dos shaders
    "Engine/3D/Renderer/Sky/res"        // caminho das texturas PNG
);

// --- loop ---
sky.update(deltaTime);
sky.render(camera3d, viewportW, viewportH, /*targetFBO=*/0, /*gamma=*/2.2f, /*exposure=*/15.f);

// --- controles em runtime ---
sky.setWeather(Sky::WeatherType::PartlyCloudy, 90.f); // transição em 90s
sky.setTimeOfDay(43200.f);                             // meio-dia
```

---

## CMake (adicionar ao CMakeLists.txt existente)

```cmake
# Dentro do target Sharp-Engine (ou Engine3D):
target_sources(SharpEngine PRIVATE
    Engine/3D/Renderer/Sky/SkyGLIntegration.cpp
    Engine/3D/Renderer/Sky/src/Sky/SkySystem.cpp
    Engine/3D/Renderer/Sky/src/Sky/Weather.cpp
    Engine/3D/Renderer/Sky/src/Sky/Atmosphere/AtmosphereModel.cpp
    Engine/3D/Renderer/Sky/src/Sky/Atmosphere/TextureBuffer.cpp
    Engine/3D/Renderer/Sky/src/Sky/Clouds/CloudsModel.cpp
    Engine/3D/Renderer/Sky/src/Gl/Shader.cpp
    Engine/3D/Renderer/Sky/src/Gl/Texture.cpp
    Engine/3D/Renderer/Sky/src/Gl/UniformBuffer.cpp
    Engine/3D/Renderer/Sky/src/Gl/GlUtils.cpp
    Engine/3D/Renderer/Sky/src/Noise.cpp
    Engine/3D/Renderer/Sky/src/Utils.cpp
)

# Shader include path para o loader de shaders do SkyGL
# (SkyGL usa #include <atmosphere/atmosphere.glsl> etc.)
# Certifique-se de que o seu loader de shaders adiciona shaders/ ao include path.
```

---

## Notas de integração

| Ponto | Detalhe |
|---|---|
| **Camera3D** | `SkyGLBridge::MakeSkyCamera()` converte `Sharp::Camera::Camera3D` → `Sky::Camera`. Ajuste `toGlm()` em `.cpp` se seus accessors tiverem nomes diferentes. |
| **stb_image** | O `.cpp` define `STB_IMAGE_IMPLEMENTATION`. Se outro TU já o define, remova essa linha. |
| **FBO resolution** | Ajustável em `src/Sky/Constants.hpp`: `ATMOSPHERE_FRAME_WIDTH/HEIGHT`, `CLOUD_FRAME_WIDTH/HEIGHT`. |
| **Performance** | `clouds_pass.frag` usa `CLOUD_RAY_STEPS = 160` e `LIGHT_RAY_STEPS = 6`. Reduza para 80/4 em GPUs mobile. |
| **Pré-computação** | A atmosfera Bruneton é pré-computada em GPU na primeira chamada a `initialize()` (demora ~1–3 s, dependendo da GPU). |
| **Weather automático** | `SkySystem::update()` avança o sol e transiciona o clima automaticamente via grafo de probabilidade (Weather.hpp). |
