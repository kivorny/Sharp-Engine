#pragma once

#include "Engine/2D/Renderer/SoftwareRenderer2D.hpp"
#include "Engine/3D/Renderer/SoftwareRenderer3D.hpp"
#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/3D/Renderer/DepthBuffer.hpp"
#include "Engine/2D/Renderer/Camera2D.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"

namespace Sharp::Engine {
    using Framebuffer = Sharp::Renderer::Framebuffer;
    using DepthBuffer = Sharp::Renderer::DepthBuffer;
    using SoftwareRenderer2D = Sharp::Renderer::SoftwareRenderer2D;
    using SoftwareRenderer3D = Sharp::Renderer::SoftwareRenderer3D;
    using Camera2D = Sharp::Renderer::Camera2D;
    using Camera3D = Sharp::Renderer::Camera3D;
}
