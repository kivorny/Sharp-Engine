#pragma once
// ===========================================================================
//  SkyGLIntegration.hpp  —  Sharp Engine  •  Engine/3D/Renderer/Sky/
// ===========================================================================
//  Bridge between Sharp Engine's GPURenderer3D / SkySettings and the SkyGL
//  sky+clouds system (Bruneton atmosphere + volumetric raymarching clouds).
//
//  Usage (inside GPURenderer3D or a dedicated SceneRenderer):
//
//    #include "Engine/3D/Renderer/Sky/SkyGLIntegration.hpp"
//
//    // 1. Instantiate once
//    Sharp::Renderer::SkyGLBridge bridge;
//
//    // 2. Init after the GL context is ready
//    bridge.initialize(shaderBasePath, highCloudsMapPath);
//
//    // 3. Each frame, build a Camera from Sharp's Camera3D and call render()
//    Sky::Camera skyCamera = SkyGLBridge::MakeSkyCamera(camera3d, width, height);
//    bridge.render(skyCamera, targetFBO, gamma, exposure);
//
//    // 4. Tick (sun cycle, weather transitions)
//    bridge.update(deltaTimeSeconds);
//
//  SHADER LOAD PATHS
//  -----------------
//  By default the bridge looks for shaders relative to the executable in:
//      Engine/3D/Renderer/Sky/shaders/
//  Override with setShaderBasePath() before initialize().
// ===========================================================================

#include "src/Sky/SkySystem.hpp"
#include "src/Sky/Constants.hpp"
#include "src/Gl/Shader.hpp"

// Sharp Engine types
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Renderer/Sky.hpp"   // SkySettings already in Sharp

#include <string>
#include <memory>

// Forward-declare stb_image usage (Sharp Engine already links stb)
// The implementation (.cpp) must do: #define STB_IMAGE_IMPLEMENTATION
// only if no other TU in the project already defines it.

namespace Sharp::Renderer {

// ---------------------------------------------------------------------------
//  SkyGLBridge
// ---------------------------------------------------------------------------
class SkyGLBridge {
public:
    SkyGLBridge();
    ~SkyGLBridge();

    // Non-copyable
    SkyGLBridge(const SkyGLBridge&) = delete;
    SkyGLBridge& operator=(const SkyGLBridge&) = delete;

    // ── Lifecycle ──────────────────────────────────────────────────────────

    /// Must be called once after the OpenGL context exists.
    /// @param shaderBasePath  Absolute or relative path to the
    ///                        Engine/3D/Renderer/Sky/shaders/ directory.
    /// @param highCloudsPath  Path to the high-altitude cloud image (PNG/JPG).
    ///                        Defaults to the bundled res/alto.png + res/cirrus.png
    ///                        packed into a 2-channel texture.
    void initialize(const std::string& shaderBasePath = "Engine/3D/Renderer/Sky/shaders",
                    const std::string& highCloudsPath  = "Engine/3D/Renderer/Sky/res");

    /// Advance the sky simulation.
    /// @param dt  Delta-time in real seconds.
    void update(double dt);

    /// Render the full sky (atmosphere + clouds + compose) into @p targetFBO.
    /// @param camera   Sharp Camera3D (position, view/proj matrices).
    /// @param targetFBO  OpenGL framebuffer name; 0 = default back-buffer.
    /// @param gamma    Display gamma (typically 2.2).
    /// @param exposure Exposure multiplier (typically 10–20 for a sunny day).
    void render(const Sharp::Camera::Camera3D& camera,
                int viewportWidth, int viewportHeight,
                uint32_t targetFBO = 0,
                float gamma        = 2.2f,
                float exposure     = 15.0f);

    // ── Runtime controls ───────────────────────────────────────────────────

    void setWeather(Sky::WeatherType preset, float transitionSeconds = 60.f);

    void setTimeOfDay(float seconds);        // 0 = midnight, 43200 = noon
    float getTimeOfDay() const;

    void setCloudsParameters(const Sky::Clouds::CloudsParameters& p);
    void recomputeAtmosphere(const Sky::Atm::AtmosphereParameters& p);

    [[nodiscard]] Sky::SkyDebugInfo getDebugInfo() const;

    // ── Helpers ────────────────────────────────────────────────────────────

    /// Convert Sharp Engine Camera3D into a SkyGL-compatible Camera struct.
    static Sky::Camera MakeSkyCamera(const Sharp::Camera::Camera3D& cam,
                                     int viewportWidth, int viewportHeight);

    /// Build default AtmosphereParameters matching the Earth preset.
    static Sky::Atm::AtmosphereParameters DefaultAtmosphereParameters();

    /// Build default CloudsParameters for a mid-range GPU.
    static Sky::Clouds::CloudsParameters DefaultCloudsParameters();

private:
    // ── Shader loading helpers ─────────────────────────────────────────────
    std::string _shaderBase;

    std::unique_ptr<Gl::Shader>        loadRenderShader(const std::string& vert,
                                                         const std::string& frag);
    std::unique_ptr<Gl::ComputeShader> loadComputeShader(const std::string& comp);

    // All shaders owned here so they outlive the SkySystem
    std::unique_ptr<Gl::ComputeShader> _clear2D, _clear3D;
    std::unique_ptr<Gl::ComputeShader> _transmittanceCS, _directIrrCS,
                                        _indirectIrrCS, _multipleScatCS,
                                        _scatDensityCS, _singleScatCS;
    std::unique_ptr<Gl::ComputeShader> _baseNoiseCS, _detailNoiseCS;
    std::unique_ptr<Gl::Shader>        _atmosphereShader, _cloudsShader, _composeShader;

    // ── Sky system ─────────────────────────────────────────────────────────
    std::unique_ptr<Sky::SkySystem> _sky;

    bool _initialized = false;
};

} // namespace Sharp::Renderer
