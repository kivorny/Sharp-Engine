// ===========================================================================
//  SkyGLIntegration.cpp  —  Sharp Engine  •  Engine/3D/Renderer/Sky/
// ===========================================================================
//  Implementation of SkyGLBridge.  Link this translation unit together with
//  all files under src/ (SkySystem, AtmosphereModel, CloudsModel, Weather,
//  Noise, Gl/*).  No new external dependencies beyond those already used by
//  SkyGL: glad, glfw, glm.
// ===========================================================================

#include "SkyGLIntegration.hpp"

// SkyGL internals
#include "src/Sky/Constants.hpp"
#include "src/Sky/Atmosphere/AtmosphereModel.hpp"
#include "src/Gl/GlUtils.hpp"

// Sharp Engine
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"

// stb_image — only define implementation here if not already defined elsewhere
// If another TU in Sharp already does #define STB_IMAGE_IMPLEMENTATION, remove
// the two lines below.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>  // Sharp Engine typically bundles stb in its vendor tree

#include <stdexcept>
#include <iostream>
#include <vector>
#include <cstring>

namespace Sharp::Renderer {

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

static glm::mat4 toGlm(const Sharp::Math::Matrix4x4& m) {
    // Sharp Matrix4x4 is row-major; GLM mat4 is column-major.
    return glm::mat4(
        m[0][0], m[1][0], m[2][0], m[3][0],
        m[0][1], m[1][1], m[2][1], m[3][1],
        m[0][2], m[1][2], m[2][2], m[3][2],
        m[0][3], m[1][3], m[2][3], m[3][3]
    );
}

static glm::vec3 toGlm(const Sharp::Math::Vector3& v) {
    return {v.x, v.y, v.z};
}

// ---------------------------------------------------------------------------
// SkyGLBridge
// ---------------------------------------------------------------------------

SkyGLBridge::SkyGLBridge() = default;
SkyGLBridge::~SkyGLBridge() = default;

// ── private helpers ─────────────────────────────────────────────────────────

std::unique_ptr<Gl::Shader>
SkyGLBridge::loadRenderShader(const std::string& vert, const std::string& frag) {
    auto s = std::make_unique<Gl::Shader>();
    s->load(_shaderBase + "/" + vert, _shaderBase + "/" + frag);
    return s;
}

std::unique_ptr<Gl::ComputeShader>
SkyGLBridge::loadComputeShader(const std::string& comp) {
    auto s = std::make_unique<Gl::ComputeShader>();
    s->load(_shaderBase + "/" + comp);
    return s;
}

// ── SkyGLBridge::initialize ─────────────────────────────────────────────────

void SkyGLBridge::initialize(const std::string& shaderBasePath,
                              const std::string& highCloudsPath)
{
    if (_initialized) return;
    _shaderBase = shaderBasePath;

    // ── 1. Load shaders ───────────────────────────────────────────────────

    // Atmosphere precompute compute shaders
    _clear2D        = loadComputeShader("atmosphere/clear_2d_cs.glsl");
    _clear3D        = loadComputeShader("atmosphere/clear_3d_cs.glsl");
    _transmittanceCS= loadComputeShader("atmosphere/compute_transmittance_cs.glsl");
    _directIrrCS    = loadComputeShader("atmosphere/compute_direct_irradiance_cs.glsl");
    _indirectIrrCS  = loadComputeShader("atmosphere/compute_indirect_irradiance_cs.glsl");
    _multipleScatCS = loadComputeShader("atmosphere/compute_multiple_scattering_cs.glsl");
    _scatDensityCS  = loadComputeShader("atmosphere/compute_scattering_density_cs.glsl");
    _singleScatCS   = loadComputeShader("atmosphere/compute_single_scattering_cs.glsl");

    // Cloud noise compute shaders
    _baseNoiseCS    = loadComputeShader("clouds/base_noise.comp");
    _detailNoiseCS  = loadComputeShader("clouds/detail_noise.comp");

    // Render-pass shaders
    _atmosphereShader = loadRenderShader("ray.vert",     "sky_pass.frag");
    _cloudsShader     = loadRenderShader("ray.vert",     "clouds_pass.frag");
    _composeShader    = loadRenderShader("compose.vert", "compose.frag");

    // ── 2. Load high-altitude cloud image ────────────────────────────────
    //  SkyGL expects a 2-channel (RG) image: R = cirrus, G = alto.
    //  We pack the two separate assets (cirrus.png, alto.png) into a single
    //  RG byte buffer that the CloudsModel will upload to its _highCloudsMap.

    const int mapSize = Sky::Clouds::HIGH_CLOUDS_MAP_SIZE; // 512
    std::vector<uint8_t> highCloudsRG(mapSize * mapSize * 2, 0);

    auto loadChannel = [&](const std::string& path, int channelOffset) {
        int w, h, ch;
        uint8_t* data = stbi_load(path.c_str(), &w, &h, &ch, 1);
        if (!data) {
            std::cerr << "[SkyGLBridge] Warning: could not load " << path
                      << " – channel will be zero.\n";
            return;
        }
        // Nearest-neighbour blit into mapSize x mapSize
        for (int y = 0; y < mapSize; ++y) {
            for (int x = 0; x < mapSize; ++x) {
                int sx = x * w / mapSize;
                int sy = y * h / mapSize;
                highCloudsRG[(y * mapSize + x) * 2 + channelOffset] = data[sy * w + sx];
            }
        }
        stbi_image_free(data);
    };

    loadChannel(highCloudsPath + "/cirrus.png", 0);  // → R
    loadChannel(highCloudsPath + "/alto.png",   1);  // → G

    // ── 3. Build SkyShaders struct ───────────────────────────────────────
    Sky::SkyShaders shaders{};
    shaders.clear2DShader          = _clear2D.get();
    shaders.clear3DShader          = _clear3D.get();
    shaders.transmittanceShader    = _transmittanceCS.get();
    shaders.directIrradianceShader = _directIrrCS.get();
    shaders.indirectIrradianceShader = _indirectIrrCS.get();
    shaders.multipleScatteringShader = _multipleScatCS.get();
    shaders.scatteringDensityShader  = _scatDensityCS.get();
    shaders.singleScatteringShader   = _singleScatCS.get();
    shaders.baseNoiseShader          = _baseNoiseCS.get();
    shaders.detailNoiseShader        = _detailNoiseCS.get();
    shaders.atmosphereShader         = _atmosphereShader.get();
    shaders.cloudsShader             = _cloudsShader.get();
    shaders.composeShader            = _composeShader.get();

    // ── 4. Create & initialise SkySystem ─────────────────────────────────
    _sky = std::make_unique<Sky::SkySystem>();
    _sky->initialize(DefaultCloudsParameters(),
                     DefaultAtmosphereParameters(),
                     shaders,
                     highCloudsRG.data());

    _initialized = true;
    std::cout << "[SkyGLBridge] Initialized successfully.\n";
}

// ── SkyGLBridge::update ─────────────────────────────────────────────────────

void SkyGLBridge::update(double dt) {
    if (!_initialized) return;
    _sky->update(dt);
}

// ── SkyGLBridge::render ─────────────────────────────────────────────────────

void SkyGLBridge::render(const Sharp::Camera::Camera3D& cam,
                          int viewportWidth, int viewportHeight,
                          uint32_t targetFBO,
                          float gamma, float exposure)
{
    if (!_initialized) return;

    Sky::Camera skyCamera = MakeSkyCamera(cam, viewportWidth, viewportHeight);
    _sky->render(skyCamera, static_cast<uint16_t>(targetFBO), gamma, exposure);
}

// ── SkyGLBridge::MakeSkyCamera ──────────────────────────────────────────────

Sky::Camera SkyGLBridge::MakeSkyCamera(const Sharp::Camera::Camera3D& cam,
                                         int viewportWidth, int viewportHeight)
{
    Sky::Camera sc;
    // SkyGL Camera only needs view/projection matrices and the world position.
    // Sharp Camera3D exposes GetViewMatrix() / GetProjectionMatrix() as Matrix4x4.
    sc.viewMatrix       = toGlm(cam.GetViewMatrix());
    sc.projectionMatrix = toGlm(cam.GetProjectionMatrix());
    sc.position         = toGlm(cam.GetPosition());
    return sc;
}

// ── SkyGLBridge::setWeather ─────────────────────────────────────────────────

void SkyGLBridge::setWeather(Sky::WeatherType preset, float transitionSeconds) {
    if (!_initialized) return;
    _sky->setWeather(preset, transitionSeconds);
}

void SkyGLBridge::setTimeOfDay(float seconds) {
    if (!_initialized) return;
    _sky->setTime(seconds);
}

float SkyGLBridge::getTimeOfDay() const {
    if (!_initialized) return 0.f;
    return _sky->getTime();
}

void SkyGLBridge::setCloudsParameters(const Sky::Clouds::CloudsParameters& p) {
    if (!_initialized) return;
    _sky->setCloudsParameters(p);
}

void SkyGLBridge::recomputeAtmosphere(const Sky::Atm::AtmosphereParameters& p) {
    if (!_initialized) return;
    _sky->recomputeAtmosphere(p);
}

Sky::SkyDebugInfo SkyGLBridge::getDebugInfo() const {
    return _sky->getDebugInfo();
}

// ── DefaultAtmosphereParameters ─────────────────────────────────────────────

Sky::Atm::AtmosphereParameters SkyGLBridge::DefaultAtmosphereParameters() {
    using namespace Sky::Atm;
    AtmosphereParameters p;
    p.maxOzoneNumberDensity     = 300.0 * DOBSON_UNIT / 15000.0;
    p.rayleigh                  = 1.24062e-6;
    p.rayleighScaleHeight       = 8000.0;
    p.mieScaleHeight            = 1200.0;
    p.mieAngstromAlpha          = 0.0;
    p.mieAngstromBeta           = 5.328e-3;
    p.mieSingleScatteringAlbedo = 0.9;
    p.miePhaseFunctionG         = 0.8;
    p.groundAlbedo              = 0.1;
    p.luminance                 = Luminance::Approximate;
    p.numScatteringOrders       = 4;
    return p;
}

// ── DefaultCloudsParameters ─────────────────────────────────────────────────

Sky::Clouds::CloudsParameters SkyGLBridge::DefaultCloudsParameters() {
    using namespace Sky;
    Clouds::CloudsParameters p;
    p.maxDistance          = 150000.f;   // 150 km view distance
    p.sigmaS               = 0.003f;
    p.sigmaA               = 0.0003f;
    p.cloudLayerThickness  = Clouds::CLOUD_LAYER_THICKNESS;
    p.cloudLayerBottom     = Clouds::CLOUD_LAYER_BOTTOM;
    p.highCloudsHeight     = Clouds::HIGH_CLOUDS_HEIGHT;
    p.highCloudsScale      = 200000.f;
    p.weatherMapScale      = 100000.f;
    p.baseNoiseScale       = 10000.f;
    p.detailNoiseScale     = 2000.f;
    return p;
}

} // namespace Sharp::Renderer
