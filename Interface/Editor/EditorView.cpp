#include "Interface/Editor/EditorView.hpp"
#include "Interface/Editor/TransformGizmo.hpp"
#include "Engine/3D/Math/Transform3D.hpp"
#include "Engine/3D/Renderer/GPURenderer3D.hpp"
#include "Engine/3D/Loaders/OBJLoader.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#if defined(ANDROID) || defined(__ANDROID__)
#include <GLES3/gl3.h>
#define SHARP_EDITOR_HAS_GPU_3D 1
#else
#define SHARP_EDITOR_HAS_GPU_3D 0
#endif
#include "Interface/Icons/EmbeddedIcons.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Engine/2D/Input/Input.hpp"
#include "Functions/Editor/Tools/2D/Scene2D.hpp"
#include "Functions/Editor/Tools/3D/SceneTools.hpp"
#include "Functions/Editor/Tools/3D/Scene3D.hpp"
#include "Functions/Export/CppProjectExporter.hpp"
#include "Functions/Export/ApkPackager.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include "Functions/Plugins/PluginManager.hpp"
#define NANOSVG_IMPLEMENTATION
#include <nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvgrast.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#if defined(__linux__) || defined(__ANDROID__)
#include <unistd.h>
#endif

namespace Sharp::Interface {

namespace {

constexpr float kDegToRad = 0.01745329252f;

std::size_t EstimateStreamedMeshBytes(
    const Loaders::OBJResult& result,
    const Renderer::GPURenderer3D* gpuRenderer) {
    std::size_t bytes =
        result.mesh.vertices.capacity() * sizeof(Geometry::Vertex3D) +
        result.mesh.indices.capacity() * sizeof(std::uint32_t) +
        result.mesh.parts.capacity() * sizeof(Geometry::Mesh3D::Part) +
        result.parts.capacity() * sizeof(Loaders::OBJPart) +
        result.materialRanges.capacity() * sizeof(Loaders::OBJMaterialRange) +
        result.materials.capacity() * sizeof(Loaders::OBJMaterial);
    for (const auto& lod : result.mesh.lodLevels) {
        bytes += lod.indices.capacity() * sizeof(std::uint32_t);
    }
    for (const auto& part : result.mesh.parts) bytes += part.name.capacity();
    for (const auto& part : result.parts) bytes += part.name.capacity();
    for (const auto& material : result.materials) {
        bytes += material.name.capacity() + material.diffuseTextureFile.capacity() +
                 material.metallicTextureFile.capacity() +
                 material.roughnessTextureFile.capacity() +
                 material.diffuseTexturePath.capacity() +
                 material.metallicTexturePath.capacity() +
                 material.roughnessTexturePath.capacity();
        if (material.diffuseTexture) bytes += material.diffuseTexture->GetByteSize();
        if (material.metallicTexture) bytes += material.metallicTexture->GetByteSize();
        if (material.roughnessTexture) bytes += material.roughnessTexture->GetByteSize();
    }
    bytes += result.diffuseTexturePath.capacity() +
             result.materialWarning.capacity() + result.errorMessage.capacity();
    if (gpuRenderer) bytes += gpuRenderer->GetMeshMemoryUsage(result.mesh);
    return bytes;
}

Renderer::Material3D CreateOBJRenderMaterial(
    const Loaders::OBJMaterial& source, const Renderer::Color& albedo,
    float specular) {
    Renderer::Material3D material;
    material.albedo = albedo;
    material.metallic = source.metallic;
    material.roughness = source.roughness;
    material.specular = specular;
    material.albedoMap = source.diffuseTexture;
    material.metallicMap = source.metallicTexture;
    material.roughnessMap = source.roughnessTexture;
    return material;
}

void QueueOBJTextureReleases(Renderer::GPURenderer3D* renderer,
                             const Loaders::OBJResult& result) {
    if (!renderer) return;
    for (const auto& material : result.materials) {
        renderer->QueueMaterialTextureRelease(material.diffuseTexture);
        renderer->QueueMaterialTextureRelease(material.metallicTexture);
        renderer->QueueMaterialTextureRelease(material.roughnessTexture);
    }
}

// Gizmo de transformar: eixos do mundo e cores padrão (X vermelho,
// Y verde, Z azul).
Math::Vector3 GizmoAxisVector(int axis) {
    return axis == 0 ? Math::Vector3(1.0f, 0.0f, 0.0f)
         : axis == 1 ? Math::Vector3(0.0f, 1.0f, 0.0f)
                     : Math::Vector3(0.0f, 0.0f, 1.0f);
}

ImU32 GizmoAxisColor(int axis, int alpha = 235) {
    static constexpr int kColors[3][3] = {{242, 64, 64}, {64, 214, 76}, {76, 128, 255}};
    const int a = std::clamp(axis, 0, 2);
    return IM_COL32(kColors[a][0], kColors[a][1], kColors[a][2], alpha);
}

// O toque só agarra um joystick quando COMEÇA em cima dele; o gizmo
// não deve roubar esse toque (e vice-versa).
bool IsPointerOnJoystick(const ImVec2& p, const ImVec2& viewportPos,
                         const ImVec2& contentSize, float scale) {
    const float outer = 65.0f * scale;
    const float margin = 16.0f * scale;
    const float cy = viewportPos.y + contentSize.y - margin - outer;
    const ImVec2 left(viewportPos.x + margin + outer, cy);
    const ImVec2 right(viewportPos.x + contentSize.x - margin - outer, cy);
    const float grab = outer * 1.35f;
    const auto inside = [&](const ImVec2& c) {
        const float dx = p.x - c.x;
        const float dy = p.y - c.y;
        return dx * dx + dy * dy <= grab * grab;
    };
    return inside(left) || inside(right);
}

std::string NormalizeScenePath(std::string path) {
    for (char& c : path) {
        if (c == '\\') c = '/';
    }
    return path;
}

std::string GetFriendlyNodeTypeName(const std::string& type) {
    if (type == "Cena3D" || type == "Scene3D") return "Cena 3D";
    if (type == "Node3D") return "Grupo 3D";
    if (type == "MeshInstance3D") return "Objeto 3D";
    if (type == "Camera3D") return "Câmera 3D";
    if (type == "Light3D" || type == "DirectionalLight") return "Luz";
    if (type == "Sky3D") return "Céu";
    if (type == "Water3D") return "Água";
    if (type == "Sun3D") return "Sol";
    if (type == "Node2D") return "Nó 2D";
    if (type == "Sprite2D") return "Imagem 2D";
    if (type == "Camera2D") return "Câmera 2D";
    if (type == "RigidBody2D") return "Corpo rígido 2D";
    if (type == "CollisionShape" || type == "CollisionShape2D") return "Forma de colisão";
    if (type == "Control") return "Interface";
    if (type == "Label") return "Texto";
    if (type == "Button") return "Botão";
    if (type == "Animacao" || type == "Animation" ||
        type == "AnimationPlayer" || type == "AnimationNode") return "Animação";
    return type;
}

// Icones dos nodes desenhados em vetor (primitivas ImGui), sem
// textura PNG/SVG: as texturas chegavam ao celular com o desenho
// pequeno dentro do canvas e o icone virava um pontinho na arvore,
// mesmo com recorte por alpha. Vetor preenche a caixa inteira
// (min..min+size) sempre, em qualquer escala. Coordenadas no
// espaco 64x64 do SVG original de cada node.
void DrawNodeTypeIcon(ImDrawList* dl, const std::string& type,
                      const ImVec2& min, float size) {
    if (!dl || size <= 0.0f) return;
    const float u = size / 64.0f;
    const auto P = [&](float x, float y) {
        return ImVec2(min.x + x * u, min.y + y * u);
    };
    const float th = std::max(2.0f, 4.5f * u);       // traco principal
    const float th2 = std::max(1.5f, 3.0f * u);      // traco fino
    const ImU32 silver = IM_COL32(235, 240, 248, 255);
    const ImU32 blue = IM_COL32(37, 99, 235, 255);
    const ImU32 light = IM_COL32(96, 165, 250, 255);
    const ImU32 yellow = IM_COL32(250, 204, 21, 255);
    const ImU32 cyan = IM_COL32(34, 211, 238, 255);
    const ImU32 red = IM_COL32(242, 64, 64, 255);
    const ImU32 green = IM_COL32(64, 214, 76, 255);
    const auto diamond = [&](float cx, float cy, float r, ImU32 fill) {
        dl->AddQuadFilled(P(cx, cy - r), P(cx + r, cy), P(cx, cy + r),
                          P(cx - r, cy), fill);
        dl->AddQuad(P(cx, cy - r), P(cx + r, cy), P(cx, cy + r),
                    P(cx - r, cy), silver, th2);
    };
    const auto cube = [&](ImU32 edge, ImU32 face) {
        // Cubo isometrico: face frontal + topo + lateral.
        dl->AddQuadFilled(P(14, 24), P(40, 24), P(40, 52), P(14, 52), face);
        dl->AddQuadFilled(P(14, 24), P(26, 12), P(52, 12), P(40, 24), light);
        dl->AddQuadFilled(P(40, 24), P(52, 12), P(52, 40), P(40, 52), blue);
        dl->AddQuad(P(14, 24), P(40, 24), P(40, 52), P(14, 52), edge, th2);
        dl->AddLine(P(14, 24), P(26, 12), edge, th2);
        dl->AddLine(P(26, 12), P(52, 12), edge, th2);
        dl->AddLine(P(52, 12), P(52, 40), edge, th2);
        dl->AddLine(P(52, 40), P(40, 52), edge, th2);
        dl->AddLine(P(40, 24), P(52, 12), edge, th2);
    };

    if (type == "Animacao" || type == "Animation" ||
        type == "AnimationPlayer" || type == "AnimationNode") {
        // O desenho do Animation.svg em vetor: curva de movimento
        // prata, 3 keyframes em losango azul e play prata embaixo.
        const ImVec2 curve[] = {P(8, 40), P(18, 39), P(24, 24), P(34, 14),
                                P(44, 22), P(56, 20)};
        for (int i = 0; i + 1 < 6; ++i)
            dl->AddLine(curve[i], curve[i + 1], silver, th);
        diamond(12, 40, 9, blue);
        diamond(34, 14, 9, blue);
        diamond(50, 22, 9, light);
        dl->AddTriangleFilled(P(24, 42), P(44, 53), P(24, 62), silver);
    } else if (type == "Cena3D" || type == "Scene3D") {
        cube(silver, blue);
    } else if (type == "MeshInstance3D") {
        cube(light, IM_COL32(30, 41, 59, 255));
    } else if (type == "Node3D" || type == "Node2D") {
        // Eixos X/Y/Z a partir do centro.
        dl->AddLine(P(32, 32), P(56, 32), red, th);
        dl->AddTriangleFilled(P(56, 26), P(56, 38), P(63, 32), red);
        dl->AddLine(P(32, 32), P(32, 8), green, th);
        dl->AddTriangleFilled(P(26, 8), P(38, 8), P(32, 1), green);
        dl->AddLine(P(32, 32), P(12, 52), light, th);
        dl->AddTriangleFilled(P(6, 46), P(18, 58), P(4, 60), light);
        dl->AddCircleFilled(P(32, 32), 5.0f * u, silver, 16);
    } else if (type == "Sky3D") {
        // Nuvem: circulos + base reta.
        dl->AddCircleFilled(P(24, 38), 13.0f * u, light, 24);
        dl->AddCircleFilled(P(40, 30), 16.0f * u, silver, 24);
        dl->AddRectFilled(P(12, 36), P(54, 50), silver, 6.0f * u);
        dl->AddCircleFilled(P(50, 14), 7.0f * u, yellow, 20);
    } else if (type == "Sun3D") {
        for (int i = 0; i < 8; ++i) {
            const float a = static_cast<float>(i) * 0.7853981f;
            dl->AddLine(P(32 + 19 * std::cos(a), 32 + 19 * std::sin(a)),
                        P(32 + 28 * std::cos(a), 32 + 28 * std::sin(a)),
                        yellow, th);
        }
        dl->AddCircleFilled(P(32, 32), 15.0f * u, yellow, 28);
        dl->AddCircle(P(32, 32), 15.0f * u, IM_COL32(217, 119, 6, 255), 28, th2);
    } else if (type == "Water3D") {
        for (int row = 0; row < 3; ++row) {
            const float y = 20.0f + row * 14.0f;
            ImVec2 prev = P(6, y);
            for (int i = 1; i <= 12; ++i) {
                const float x = 6.0f + i * (52.0f / 12.0f);
                const ImVec2 pt = P(x, y + 5.0f * std::sin(i * 1.05f + row));
                dl->AddLine(prev, pt, row == 1 ? cyan : light, th);
                prev = pt;
            }
        }
    } else if (type == "Camera3D" || type == "Camera2D") {
        dl->AddRectFilled(P(6, 20), P(40, 48), silver, 5.0f * u);
        dl->AddTriangleFilled(P(40, 28), P(58, 18), P(58, 50), blue);
        dl->AddTriangleFilled(P(40, 28), P(40, 40), P(58, 50), blue);
        dl->AddCircleFilled(P(23, 34), 9.0f * u, blue, 24);
        dl->AddCircleFilled(P(23, 34), 4.5f * u, light, 16);
        dl->AddRectFilled(P(14, 12), P(28, 20), light, 3.0f * u);
    } else if (type == "Light3D" || type == "DirectionalLight") {
        for (int i = 0; i < 5; ++i) {
            const float a = -2.356f + i * 0.589f; // leque superior
            dl->AddLine(P(32 + 22 * std::cos(a), 30 + 22 * std::sin(a)),
                        P(32 + 29 * std::cos(a), 30 + 29 * std::sin(a)),
                        yellow, th2);
        }
        dl->AddCircleFilled(P(32, 30), 17.0f * u, yellow, 28);
        dl->AddCircle(P(32, 30), 17.0f * u, silver, 28, th2);
        dl->AddRectFilled(P(24, 46), P(40, 52), silver, 2.0f * u);
        dl->AddRectFilled(P(26, 54), P(38, 59), light, 2.0f * u);
    } else if (type == "Sprite2D") {
        dl->AddRectFilled(P(8, 12), P(56, 52), IM_COL32(30, 41, 59, 255), 4.0f * u);
        dl->AddRect(P(8, 12), P(56, 52), silver, 4.0f * u, 0, th2);
        dl->AddCircleFilled(P(44, 24), 6.0f * u, yellow, 18);
        dl->AddTriangleFilled(P(10, 50), P(28, 30), P(40, 50), green);
        dl->AddTriangleFilled(P(30, 50), P(44, 36), P(54, 50), light);
    } else if (type == "RigidBody2D") {
        dl->AddCircleFilled(P(32, 38), 18.0f * u, blue, 28);
        dl->AddCircle(P(32, 38), 18.0f * u, silver, 28, th2);
        dl->AddLine(P(32, 4), P(32, 16), red, th);
        dl->AddTriangleFilled(P(25, 14), P(39, 14), P(32, 24), red);
    } else if (type == "CollisionShape" || type == "CollisionShape2D") {
        // Retangulo tracejado de colisao.
        for (int i = 0; i < 4; ++i) {
            const float x = 10.0f + i * 12.0f;
            dl->AddLine(P(x, 14), P(x + 8, 14), green, th);
            dl->AddLine(P(x, 50), P(x + 8, 50), green, th);
            const float y = 14.0f + i * 10.0f;
            dl->AddLine(P(10, y), P(10, y + 7), green, th);
            dl->AddLine(P(54, y), P(54, y + 7), green, th);
        }
        dl->AddCircleFilled(P(32, 32), 6.0f * u, silver, 16);
    } else if (type == "Control") {
        dl->AddRectFilled(P(8, 12), P(56, 52), IM_COL32(30, 41, 59, 255), 5.0f * u);
        dl->AddRect(P(8, 12), P(56, 52), silver, 5.0f * u, 0, th2);
        dl->AddLine(P(16, 26), P(48, 26), light, th2);
        dl->AddCircleFilled(P(38, 26), 6.0f * u, blue, 16);
        dl->AddLine(P(16, 40), P(48, 40), light, th2);
        dl->AddCircleFilled(P(24, 40), 6.0f * u, blue, 16);
    } else if (type == "Label") {
        dl->AddLine(P(14, 14), P(50, 14), silver, th);
        dl->AddLine(P(32, 14), P(32, 52), silver, th);
    } else if (type == "Button") {
        dl->AddRectFilled(P(8, 18), P(56, 46), blue, 10.0f * u);
        dl->AddRect(P(8, 18), P(56, 46), silver, 10.0f * u, 0, th2);
        dl->AddTriangleFilled(P(27, 25), P(27, 39), P(40, 32), silver);
    } else {
        diamond(32, 32, 22, blue);
        dl->AddCircleFilled(P(32, 32), 6.0f * u, silver, 16);
    }
}

// Simbolo de script anexado: pagina com canto dobrado e </> dentro,
// desenhado ao lado do nome na arvore quando o node tem script.
void DrawScriptBadge(ImDrawList* dl, const ImVec2& min, float size) {
    if (!dl || size <= 0.0f) return;
    const float u = size / 64.0f;
    const auto P = [&](float x, float y) {
        return ImVec2(min.x + x * u, min.y + y * u);
    };
    const float th = std::max(1.5f, 4.0f * u);
    const ImU32 silver = IM_COL32(235, 240, 248, 255);
    const ImU32 blue = IM_COL32(37, 99, 235, 255);
    const ImU32 light = IM_COL32(96, 165, 250, 255);
    // Pagina.
    dl->AddRectFilled(P(14, 6), P(50, 58), blue, 5.0f * u);
    dl->AddRect(P(14, 6), P(50, 58), silver, 5.0f * u, 0, th);
    // Canto dobrado.
    dl->AddTriangleFilled(P(38, 6), P(50, 18), P(38, 18), light);
    dl->AddLine(P(38, 6), P(38, 18), silver, th);
    dl->AddLine(P(38, 18), P(50, 18), silver, th);
    // </> dentro da pagina.
    dl->AddLine(P(27, 28), P(20, 35), silver, th);
    dl->AddLine(P(20, 35), P(27, 42), silver, th);
    dl->AddLine(P(37, 28), P(44, 35), silver, th);
    dl->AddLine(P(44, 35), P(37, 42), silver, th);
    dl->AddLine(P(34, 26), P(30, 44), light, th);
}

bool DecodeBase64(std::string_view encoded, std::vector<uint8_t>& decoded) {
    uint32_t buffer = 0;
    int bitCount = 0;
    bool paddingStarted = false;
    for (unsigned char character : encoded) {
        if (std::isspace(character)) continue;
        if (character == '=') {
            paddingStarted = true;
            continue;
        }
        if (paddingStarted) return false;

        int value = -1;
        if (character >= 'A' && character <= 'Z') value = character - 'A';
        else if (character >= 'a' && character <= 'z') value = character - 'a' + 26;
        else if (character >= '0' && character <= '9') value = character - '0' + 52;
        else if (character == '+') value = 62;
        else if (character == '/') value = 63;
        if (value < 0) return false;

        buffer = (buffer << 6) | static_cast<uint32_t>(value);
        bitCount += 6;
        if (bitCount >= 8) {
            bitCount -= 8;
            decoded.push_back(static_cast<uint8_t>((buffer >> bitCount) & 0xFF));
        }
    }
    return bitCount < 6 && !decoded.empty();
}


// Os icones dos nodes sao PNGs embutidos em SVG (ou vetor) com o
// desenho pequeno no meio de um canvas transparente grande: desenhar
// o canvas inteiro fazia o icone parecer um pontinho na arvore,
// mesmo aumentando o tamanho. Aqui recorta pelo alpha e reescala
// para o desenho preencher ~92% do canvas final.
std::shared_ptr<Renderer::Texture2D> CropIconToContent(
    const std::vector<uint8_t>& pixels, int width, int height) {
    constexpr int kOut = 128;
    int minX = width, minY = height, maxX = -1, maxY = -1;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t i = static_cast<size_t>((y * width + x) * 4 + 3);
            if (i < pixels.size() && pixels[i] > 8) {
                minX = std::min(minX, x); maxX = std::max(maxX, x);
                minY = std::min(minY, y); maxY = std::max(maxY, y);
            }
        }
    }
    std::vector<uint8_t> out(static_cast<size_t>(kOut * kOut * 4), 0);
    if (maxX < minX || maxY < minY) {
        return std::make_shared<Renderer::Texture2D>(kOut, kOut, std::move(out));
    }
    const int cropW = maxX - minX + 1;
    const int cropH = maxY - minY + 1;
    const float fit = (kOut * 0.92f) / static_cast<float>(std::max(cropW, cropH));
    const int dstW = std::max(1, static_cast<int>(cropW * fit));
    const int dstH = std::max(1, static_cast<int>(cropH * fit));
    const int offX = (kOut - dstW) / 2;
    const int offY = (kOut - dstH) / 2;
    for (int y = 0; y < dstH; ++y) {
        const int srcY = minY + y * cropH / dstH;
        for (int x = 0; x < dstW; ++x) {
            const int srcX = minX + x * cropW / dstW;
            const size_t src = static_cast<size_t>((srcY * width + srcX) * 4);
            const size_t dst = static_cast<size_t>(((y + offY) * kOut + x + offX) * 4);
            if (src + 3 < pixels.size())
                std::copy_n(pixels.begin() + src, 4, out.begin() + dst);
        }
    }
    return std::make_shared<Renderer::Texture2D>(kOut, kOut, std::move(out));
}

std::shared_ptr<Renderer::Texture2D> LoadSvgTexture(const std::string& relativePath) {
    std::vector<uint8_t> svgBytes;
    std::string svgMarkup;
    const std::string assetName = std::filesystem::path(relativePath).filename().string();
    if (Sharp::Platform::AndroidAssetManager::ReadAsset(relativePath, svgBytes) ||
        Sharp::Platform::AndroidAssetManager::ReadAsset(assetName, svgBytes)) {
        svgMarkup.assign(svgBytes.begin(), svgBytes.end());
    } else {
        std::filesystem::path path(relativePath);
#if defined(SHARP_ENGINE_SOURCE_DIR)
        if (!std::filesystem::exists(path))
            path = std::filesystem::path(SHARP_ENGINE_SOURCE_DIR) / relativePath;
#endif
        std::ifstream input(path, std::ios::binary);
        if (!input) return nullptr;
        svgMarkup.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    }
    if (svgMarkup.empty()) return nullptr;

    // NanoSVG handles vector paths, but not the embedded PNG images used by these node logos.
    constexpr std::string_view pngDataPrefix = "data:image/png;base64,";
    const size_t pngDataStart = svgMarkup.find(pngDataPrefix);
    if (pngDataStart != std::string::npos) {
        const size_t dataStart = pngDataStart + pngDataPrefix.size();
        const size_t dataEnd = svgMarkup.find_first_of("\"'", dataStart);
        if (dataEnd == std::string::npos) return nullptr;

        std::vector<uint8_t> pngBytes;
        if (!DecodeBase64(std::string_view(svgMarkup).substr(dataStart, dataEnd - dataStart),
                          pngBytes)) {
            return nullptr;
        }
        auto source = Renderer::Texture2D::LoadFromMemory(pngBytes.data(), pngBytes.size());
        if (!source || !source->IsValid()) return nullptr;

        return CropIconToContent(source->GetPixelBuffer(),
                                 source->GetWidth(), source->GetHeight());
    }

    NSVGimage* image = nsvgParse(svgMarkup.data(), "px", 96.0f);
    if (!image) return nullptr;
    if (image->width <= 0.0f || image->height <= 0.0f) {
        nsvgDelete(image);
        return nullptr;
    }

    constexpr int iconSize = 256;
    const float rasterScale = static_cast<float>(iconSize) / std::max(image->width, image->height);
    const float offsetX = (static_cast<float>(iconSize) - image->width * rasterScale) * 0.5f;
    const float offsetY = (static_cast<float>(iconSize) - image->height * rasterScale) * 0.5f;
    std::vector<uint8_t> pixels(static_cast<size_t>(iconSize * iconSize * 4), 0);
    NSVGrasterizer* rasterizer = nsvgCreateRasterizer();
    if (!rasterizer) {
        nsvgDelete(image);
        return nullptr;
    }
    nsvgRasterize(rasterizer, image, offsetX, offsetY, rasterScale,
                  pixels.data(), iconSize, iconSize, iconSize * 4);
    nsvgDeleteRasterizer(rasterizer);
    nsvgDelete(image);

    constexpr float cornerRadius = 8.0f;
    for (int y = 0; y < iconSize; ++y) {
        for (int x = 0; x < iconSize; ++x) {
            const float cornerX = x < cornerRadius ? cornerRadius - x - 0.5f :
                                 x >= iconSize - cornerRadius ? x - (iconSize - cornerRadius) + 0.5f : 0.0f;
            const float cornerY = y < cornerRadius ? cornerRadius - y - 0.5f :
                                 y >= iconSize - cornerRadius ? y - (iconSize - cornerRadius) + 0.5f : 0.0f;
            if (cornerX == 0.0f || cornerY == 0.0f) continue;
            const float distance = std::sqrt(cornerX * cornerX + cornerY * cornerY);
            const float coverage = std::clamp(cornerRadius + 0.5f - distance, 0.0f, 1.0f);
            const size_t alphaIndex = static_cast<size_t>((y * iconSize + x) * 4 + 3);
            pixels[alphaIndex] = static_cast<uint8_t>(pixels[alphaIndex] * coverage);
        }
    }
    return CropIconToContent(pixels, iconSize, iconSize);
}

// Helper to render procedural 3-line hamburger icon inside a button
bool HamburgerButton(const char* strId, const ImVec2& size) {
    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(strId, size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Enlarge hamburger bars for high-DPI and mobile touch screens
    float barW = std::min(size.x * 0.52f, 22.0f * scale);
    float barH = std::max(2.5f * scale, 3.0f);
    float spacingY = std::max(4.5f * scale, 5.0f);
    float totalH = 3.0f * barH + 2.0f * spacingY;

    float startX = pos.x + (size.x - barW) * 0.5f;
    float startY = pos.y + (size.y - totalH) * 0.5f;

    ImU32 col = ImGui::GetColorU32(ImGuiCol_Text);
    for (int i = 0; i < 2; ++i) {
        float y = startY + static_cast<float>(i) * (barH + spacingY);
        dl->AddRectFilled(ImVec2(startX, y), ImVec2(startX + barW, y + barH), col, 1.5f * scale);
    }

    ImGui::PopStyleColor(3);
    return clicked;
}

// Helper to render a Play button with a sideways triangle icon (no emojis)
bool PlayIconButton(const char* strId, const ImVec2& size, bool isPlaying) {
    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    if (isPlaying) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.114f, 0.306f, 0.847f, 1.0f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    }

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(strId, size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 iconColor = isPlaying ? IM_COL32(255, 255, 255, 255) : ImGui::GetColorU32(ImGuiCol_Text);

    // Sideways triangle icon pointing right: enlarged for mobile visibility
    float triW = std::min(size.x * 0.38f, 16.0f * scale);
    float triH = std::min(size.y * 0.46f, 18.0f * scale);
    float cx = pos.x + size.x * 0.5f;
    float cy = pos.y + size.y * 0.5f;

    ImVec2 p0(cx - triW * 0.45f, cy - triH * 0.5f);
    ImVec2 p1(cx - triW * 0.45f, cy + triH * 0.5f);
    ImVec2 p2(cx + triW * 0.55f, cy);

    dl->AddTriangleFilled(p0, p1, p2, iconColor);

    ImGui::PopStyleColor(3);
    return clicked;
}

// Helper to render a Restart / Reload button with a circular arrow icon (no emojis)
bool RestartIconButton(const char* strId, const ImVec2& size) {
    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(strId, size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_Text);

    float cx = pos.x + size.x * 0.5f;
    float cy = pos.y + size.y * 0.5f;
    float r = std::min(size.y * 0.25f, 9.0f * scale);
    float th = std::max(2.4f * scale, 2.5f);

    // Draw circular arc of ~280 degrees
    constexpr float PI = 3.1415926535f;
    float aMin = -PI * 0.45f;
    float aMax = PI * 1.15f;
    dl->PathArcTo(ImVec2(cx, cy), r, aMin, aMax, 20);
    dl->PathStroke(iconColor, 0, th);

    // Draw arrowhead at end of arc (aMax)
    float endX = cx + r * std::cos(aMax);
    float endY = cy + r * std::sin(aMax);
    float headSize = std::max(4.8f * scale, 5.0f);

    ImVec2 tip(endX, endY);
    ImVec2 base1(endX - headSize * 0.75f, endY - headSize * 0.95f);
    ImVec2 base2(endX + headSize * 0.95f, endY - headSize * 0.4f);
    dl->AddTriangleFilled(tip, base1, base2, iconColor);

    ImGui::PopStyleColor(3);
    return clicked;
}

void SetJoystickFromPointer(const ImVec2& center,
                            float outerRadius,
                            float knobRadius,
                            Math::Vector2& value,
                            const ImVec2& pointer) {
    const float dx = pointer.x - center.x;
    const float dy = pointer.y - center.y;
    const float travelRadius = std::max(outerRadius - knobRadius, 1.0f);
    float stickX = dx / travelRadius;
    float stickY = -dy / travelRadius;
    const float length = std::sqrt(stickX * stickX + stickY * stickY);
    if (length > 1.0f) {
        stickX /= length;
        stickY /= length;
    }
    value = Math::Vector2(stickX, stickY);
}

void ApplyJoystickDeadzone(Math::Vector2& value, float deadzone = 0.16f) {
    const float length = value.Length();
    if (length <= deadzone || length < 1e-5f) {
        value = Math::Vector2(0.0f, 0.0f);
        return;
    }
    const float scaled = (length - deadzone) / (1.0f - deadzone);
    value = value * (scaled / length);
}

void DrawVirtualJoystick(ImDrawList* drawList,
                         const ImVec2& center,
                         float outerRadius,
                         float knobRadius,
                         const Math::Vector2& value) {
    const float travelRadius = std::max(outerRadius - knobRadius, 1.0f);
    const ImVec2 knobCenter(center.x + value.x * travelRadius,
                            center.y - value.y * travelRadius);
    drawList->AddCircleFilled(center, outerRadius, IM_COL32(0, 0, 0, 80), 32);
    drawList->AddCircle(center, outerRadius, IM_COL32(255, 255, 255, 180), 32, 2.0f);
    drawList->AddCircleFilled(knobCenter, knobRadius, IM_COL32(37, 99, 235, 210), 32);
    drawList->AddCircle(knobCenter, knobRadius, IM_COL32(255, 255, 255, 230), 32, 2.0f);
}

bool ExportPlatformButton(
    const char* id,
    const char* label,
    Functions::ExportPlatform platform,
    float scale,
    float buttonWidth
) {
    const ImVec2 size(buttonWidth, 76.0f * scale);
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::Button(id, size);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float centerX = position.x + size.x * 0.5f;
    const float iconTop = position.y + 8.0f * scale;
    const ImU32 foreground = ImGui::GetColorU32(ImGuiCol_Text);

    if (platform == Functions::ExportPlatform::Android) {
        const ImU32 green = IM_COL32(61, 220, 132, 255);
        const ImVec2 headMin(centerX - 16.0f * scale, iconTop + 3.0f * scale);
        const ImVec2 headMax(centerX + 16.0f * scale, iconTop + 21.0f * scale);
        draw->AddLine(ImVec2(centerX - 9.0f * scale, iconTop + 4.0f * scale),
                      ImVec2(centerX - 15.0f * scale, iconTop - 3.0f * scale), green, 2.0f * scale);
        draw->AddLine(ImVec2(centerX + 9.0f * scale, iconTop + 4.0f * scale),
                      ImVec2(centerX + 15.0f * scale, iconTop - 3.0f * scale), green, 2.0f * scale);
        draw->AddRectFilled(headMin, headMax, green, 8.0f * scale,
                            ImDrawFlags_RoundCornersTop);
        draw->AddCircleFilled(ImVec2(centerX - 8.0f * scale, iconTop + 12.0f * scale),
                              1.5f * scale, IM_COL32(20, 32, 28, 255));
        draw->AddCircleFilled(ImVec2(centerX + 8.0f * scale, iconTop + 12.0f * scale),
                              1.5f * scale, IM_COL32(20, 32, 28, 255));
        draw->AddRectFilled(ImVec2(centerX - 16.0f * scale, iconTop + 19.0f * scale),
                            ImVec2(centerX + 16.0f * scale, iconTop + 34.0f * scale),
                            green, 3.0f * scale);
        draw->AddRectFilled(ImVec2(centerX - 22.0f * scale, iconTop + 20.0f * scale),
                            ImVec2(centerX - 18.0f * scale, iconTop + 32.0f * scale),
                            green, 2.0f * scale);
        draw->AddRectFilled(ImVec2(centerX + 18.0f * scale, iconTop + 20.0f * scale),
                            ImVec2(centerX + 22.0f * scale, iconTop + 32.0f * scale),
                            green, 2.0f * scale);
        draw->AddRectFilled(ImVec2(centerX - 12.0f * scale, iconTop + 32.0f * scale),
                            ImVec2(centerX - 6.0f * scale, iconTop + 39.0f * scale),
                            green, 2.0f * scale);
        draw->AddRectFilled(ImVec2(centerX + 6.0f * scale, iconTop + 32.0f * scale),
                            ImVec2(centerX + 12.0f * scale, iconTop + 39.0f * scale),
                            green, 2.0f * scale);
    } else if (platform == Functions::ExportPlatform::Windows) {
        const float pane = 11.0f * scale;
        const float gap = 2.0f * scale;
        const float left = centerX - pane - gap * 0.5f;
        const float top = iconTop + 4.0f * scale;
        const ImU32 blue = IM_COL32(0, 164, 239, 255);
        draw->AddRectFilled(ImVec2(left, top), ImVec2(left + pane, top + pane), blue);
        draw->AddRectFilled(ImVec2(left + pane + gap, top), ImVec2(left + 2.0f * pane + gap, top + pane), blue);
        draw->AddRectFilled(ImVec2(left, top + pane + gap), ImVec2(left + pane, top + 2.0f * pane + gap), blue);
        draw->AddRectFilled(ImVec2(left + pane + gap, top + pane + gap),
                            ImVec2(left + 2.0f * pane + gap, top + 2.0f * pane + gap), blue);
    } else {
        const float top = iconTop + 2.0f * scale;
        const ImU32 black = IM_COL32(30, 30, 30, 255);
        const ImU32 white = IM_COL32(245, 245, 245, 255);
        const ImU32 orange = IM_COL32(255, 166, 35, 255);
        draw->AddEllipseFilled(ImVec2(centerX, top + 17.0f * scale),
                               ImVec2(13.0f * scale, 18.0f * scale), black);
        draw->AddEllipseFilled(ImVec2(centerX, top + 20.0f * scale),
                               ImVec2(8.0f * scale, 11.0f * scale), white);
        draw->AddTriangleFilled(ImVec2(centerX - 4.0f * scale, top + 15.0f * scale),
                                ImVec2(centerX + 4.0f * scale, top + 15.0f * scale),
                                ImVec2(centerX, top + 20.0f * scale), orange);
        draw->AddCircleFilled(ImVec2(centerX - 5.0f * scale, top + 7.0f * scale), 1.8f * scale, white);
        draw->AddCircleFilled(ImVec2(centerX + 5.0f * scale, top + 7.0f * scale), 1.8f * scale, white);
        draw->AddLine(ImVec2(centerX - 7.0f * scale, top + 34.0f * scale),
                      ImVec2(centerX - 14.0f * scale, top + 37.0f * scale), orange, 3.0f * scale);
        draw->AddLine(ImVec2(centerX + 7.0f * scale, top + 34.0f * scale),
                      ImVec2(centerX + 14.0f * scale, top + 37.0f * scale), orange, 3.0f * scale);
    }

    const ImVec2 labelSize = ImGui::CalcTextSize(label);
    draw->AddText(ImVec2(centerX - labelSize.x * 0.5f,
                         position.y + size.y - labelSize.y - 7.0f * scale),
                  foreground, label);
    return clicked;
}

std::string DefaultExportDirectory(
    const std::string& projectPath,
    Functions::ExportPlatform platform
) {
#if defined(__ANDROID__)
    const std::string documentsDirectory =
        Platform::AndroidAssetManager::GetExternalDocumentsDirectory();
    if (!documentsDirectory.empty()) {
        const char* target = platform == Functions::ExportPlatform::Android ? "Android" :
                             platform == Functions::ExportPlatform::Windows ? "Windows" : "Linux";
        return (std::filesystem::path(documentsDirectory) / "Sharp Engine" / "Exports" /
                (std::filesystem::path(projectPath).filename().string() + "-" + target)).string();
    }
#endif
    const char* home = std::getenv("HOME");
#if defined(_WIN32)
    if (!home || !*home) home = std::getenv("USERPROFILE");
#endif
    std::filesystem::path base = home && *home
        ? std::filesystem::path(home)
        : std::filesystem::temp_directory_path();
    const char* target = platform == Functions::ExportPlatform::Android ? "Android" :
                         platform == Functions::ExportPlatform::Windows ? "Windows" : "Linux";
    return (base / "Documents" / "Sharp Engine" / "Exports" /
            (std::filesystem::path(projectPath).filename().string() + "-" + target)).string();
}

} // namespace

EditorView::EditorView() {
    m_ActiveBottomTab = BottomBarTab::FileManagement;
    m_AIChatMessages.push_back({"Sharp AI", "Olá! Sou o Assistente AI do Sharp Engine. Como posso ajudar com sua cena, nós ou scripts hoje?"});
}

void EditorView::ClearStreamedMeshes() {
    for (const auto& [assetKey, result] : m_MeshCache) {
        (void)assetKey;
        if (result && m_GPURenderer3D) {
            m_GPURenderer3D->QueueMeshRelease(result->mesh);
            QueueOBJTextureReleases(m_GPURenderer3D.get(), *result);
        }
    }
    m_MeshCache.clear();
    m_MeshLastUseFrame.clear();
    m_MeshLoadFailures.clear();
    m_ActiveStreamingRegions.clear();
    m_PrefetchStreamingRegions.clear();
    m_PreviewMeshResource.reset();
}

bool EditorView::IsStreamingPositionActiveForTest(
    const Math::Vector3& position) const {
    if (!IsWorldStreamingEnabled()) return true;
    StreamingObjectBounds bounds;
    bounds.center = position;
    bounds.halfExtents = {0.5f, 0.5f, 0.5f};
    bounds.radius = 0.87f;
    StreamingCameraView camera;
    camera.position = m_CameraPos;
    camera.forward = ComputeCameraForward();
    camera.aspect = m_LastViewportAspect;
    return DecideStreamingObjectActive(
        bounds, 0, camera, m_WorldStreamingSettings, true,
        nullptr, 0, nullptr);
}

std::size_t EditorView::GetStreamedMeshBytesForTest() const noexcept {
    std::size_t bytes = 0;
    for (const auto& [assetKey, result] : m_MeshCache) {
        (void)assetKey;
        if (result) bytes += EstimateStreamedMeshBytes(*result, m_GPURenderer3D.get());
    }
    return bytes;
}

void EditorView::ProcessWorldStreaming() {
    // Opcao do projeto (hub Projeto > Opcoes do jogo): sem o usuario
    // ligar o World Streaming, nada de regioes/prefetch/prune nem
    // sono por visibilidade. Todos os meshes carregam e desenham,
    // como um jogo comum. No editor editando tambem e assim: o
    // streaming por visibilidade so vale no Play/jogo exportado.
    const bool streamingEnabled = IsWorldStreamingEnabled();
    const bool visibilityStreaming = streamingEnabled && IsPlaying();
    ++m_EditorFrame;
    m_ActiveStreamingAssets.clear();
    m_ActiveStreamingRegions.clear();
    m_PrefetchStreamingRegions.clear();
    m_StreamingDebugDots.clear();
    if (!visibilityStreaming) {
        m_StreamingNodeActive.clear();
        m_StreamingActiveCount = 0;
        m_StreamingTotalCount = 0;
        // Desligou no meio do Play: nenhum corpo fica dormindo.
        for (auto& [id, info] : m_PlayBodies) {
            (void)id;
            if (info.body) info.body->enabled = true;
        }
    }

    // Unidade de streaming: o objeto de cima (MeshInstance3D ou
    // Node3D com corpo/script) e todos os descendentes dele dormem
    // e acordam juntos, para um modelo nao aparecer pela metade.
    struct StreamingUnit {
        std::vector<uint32_t> nodeIds;
        std::vector<std::string> assetKeys;
        Math::Vector3 min{1e30f, 1e30f, 1e30f};
        Math::Vector3 max{-1e30f, -1e30f, -1e30f};
        bool alwaysActive = false;
        bool occluderCandidate = true;
        bool hasBounds = false;
    };
    std::vector<StreamingUnit> units;
    std::vector<std::string> looseAssets; // mesh fora de unidade (nao deve ocorrer)
    if (m_WorkspaceMode == WorkspaceMode::Mode3D) {
        const auto root = m_Functions.GetRootNode();
        std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                           const Math::Matrix4x4&, int)> collect;
        collect = [&](const std::shared_ptr<Functions::SceneNode>& node,
                      const Math::Matrix4x4& parentMatrix, int unitIndex) {
            if (!node || !node->visible) return;
            Math::Matrix4x4 worldMatrix = parentMatrix;
            if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
                node->type == Functions::EditorTools::kWater3DType ||
                node->type == "Light3D" || node->type == "Camera3D" ||
                node->type == Functions::EditorTools::kSun3DType ||
                node->type == "Animacao") {
                const Math::Transform3D transform(
                    Math::Vector3(node->position[0], node->position[1], node->position[2]),
                    Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                                node->rotation[1] * kDegToRad,
                                                node->rotation[2] * kDegToRad),
                    Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
                worldMatrix = parentMatrix * transform.GetWorldMatrix();
            }
            const Math::Vector3 worldPosition =
                worldMatrix.MultiplyPoint(Math::Vector3::Zero);

            const bool startsUnit = unitIndex < 0 &&
                (node->type == "MeshInstance3D" ||
                 (node->type == "Node3D" &&
                  (node->isRigidBody || !node->scriptPath.empty())));
            if (startsUnit) {
                units.push_back(StreamingUnit{});
                unitIndex = static_cast<int>(units.size()) - 1;
                // Corpo dinamico em movimento nao serve de occluder
                // (a caixa dele anda); estatico/sem corpo, sim.
                if (node->isRigidBody &&
                    node->bodyType != Functions::PhysicsBodyType::Static) {
                    units[static_cast<size_t>(unitIndex)].occluderCandidate = false;
                }
            }
            if (unitIndex >= 0) {
                StreamingUnit& unit = units[static_cast<size_t>(unitIndex)];
                unit.nodeIds.push_back(node->id);
                // Camera/luz/agua/ceu/sol dentro do objeto: nunca dorme.
                if (node->type == "Camera3D" || node->type == "Light3D" ||
                    node->type == Functions::EditorTools::kWater3DType ||
                    node->type == Functions::EditorTools::kSun3DType ||
                    node->type == "Sky3D") {
                    unit.alwaysActive = true;
                }
                if (node->type == "MeshInstance3D" &&
                    node->meshPartIndex != Functions::kMeshPartGroupOnly) {
                    if (!node->meshPath.empty()) {
                        unit.assetKeys.push_back(node->meshPath);
                    }
                    // Caixa no mundo a partir dos bounds do mesh
                    // (cubo padrao quando nao ha arquivo/carregou).
                    Math::Vector3 boundsCenter{0.0f, 0.0f, 0.0f};
                    Math::Vector3 boundsExtent{1.0f, 1.0f, 1.0f};
                    if (!node->meshPath.empty()) {
                        const auto it = m_MeshCache.find(node->meshPath);
                        if (it != m_MeshCache.end() && it->second) {
                            const auto bounds = it->second->mesh.ComputeBounds();
                            if (bounds.valid) {
                                boundsCenter = bounds.center;
                                boundsExtent = bounds.extent;
                            }
                        }
                    }
                    const auto axisLen = [&](int c) {
                        return Math::Vector3(worldMatrix(0, c), worldMatrix(1, c),
                                             worldMatrix(2, c)).Length();
                    };
                    const Math::Vector3 center =
                        worldMatrix.MultiplyPoint(boundsCenter);
                    const Math::Vector3 half{
                        std::max(boundsExtent.x * 0.5f * axisLen(0), 0.01f),
                        std::max(boundsExtent.y * 0.5f * axisLen(1), 0.01f),
                        std::max(boundsExtent.z * 0.5f * axisLen(2), 0.01f)};
                    unit.min.x = std::min(unit.min.x, center.x - half.x);
                    unit.min.y = std::min(unit.min.y, center.y - half.y);
                    unit.min.z = std::min(unit.min.z, center.z - half.z);
                    unit.max.x = std::max(unit.max.x, center.x + half.x);
                    unit.max.y = std::max(unit.max.y, center.y + half.y);
                    unit.max.z = std::max(unit.max.z, center.z + half.z);
                    unit.hasBounds = true;
                }
            } else if (node->type == "MeshInstance3D" &&
                       !node->meshPath.empty()) {
                looseAssets.push_back(node->meshPath);
            }
            (void)worldPosition;
            for (const auto& child : node->children) {
                collect(child, worldMatrix, unitIndex);
            }
        };
        if (root) {
            for (const auto& child : root->children) {
                collect(child, Math::Matrix4x4::Identity(), -1);
            }
        }
    }

    // Decisao por visibilidade (so Play/exportado com a opcao ligada).
    std::vector<bool> unitDesired(units.size(), true);
    std::vector<bool> unitCurrent(units.size(), true);
    std::vector<float> unitDistance(units.size(), 0.0f);
    if (visibilityStreaming && !units.empty()) {
        // Regioes continuam como dica de prefetch de mesh.
        const WorldStreamingRegionPlan plan = PlanWorldStreamingRegions(
            m_CameraPos, ComputeCameraForward(), m_WorldStreamingSettings);
        m_ActiveStreamingRegions = plan.active;
        m_PrefetchStreamingRegions = plan.prefetch;

        std::vector<StreamingObjectBounds> bounds(units.size());
        std::vector<StreamingOccluder> occluders;
        occluders.reserve(units.size());
        for (std::size_t i = 0; i < units.size(); ++i) {
            const StreamingUnit& unit = units[i];
            StreamingObjectBounds b;
            if (unit.hasBounds) {
                b.center = (unit.min + unit.max) * 0.5f;
                b.halfExtents = (unit.max - unit.min) * 0.5f;
            } else {
                b.center = m_CameraPos; // sem geometria: perto, ativo
                b.halfExtents = {0.5f, 0.5f, 0.5f};
            }
            b.radius = std::max(b.halfExtents.Length(), 0.01f);
            bounds[i] = b;
            unitDistance[i] = (b.center - m_CameraPos).Length();
            const float minHalf = std::min(
                {b.halfExtents.x, b.halfExtents.y, b.halfExtents.z});
            const float maxHalf = std::max(
                {b.halfExtents.x, b.halfExtents.y, b.halfExtents.z});
            if (unit.occluderCandidate && unit.hasBounds &&
                minHalf >= 0.75f && maxHalf <= 200.0f &&
                !unit.nodeIds.empty()) {
                occluders.push_back(
                    StreamingOccluder{b.center, b.halfExtents, unit.nodeIds[0]});
            }
        }

        StreamingCameraView camera;
        camera.position = m_CameraPos;
        camera.forward = ComputeCameraForward();
        camera.aspect = m_LastViewportAspect;
        std::size_t occlusionBudget =
            m_WorldStreamingSettings.maxOcclusionTestsPerFrame;
        const bool firstDecision = m_StreamingNodeActive.empty();
        std::vector<StreamingTransition> transitions;
        for (std::size_t i = 0; i < units.size(); ++i) {
            const uint32_t rootId =
                units[i].nodeIds.empty() ? 0 : units[i].nodeIds[0];
            const auto it = m_StreamingNodeActive.find(rootId);
            unitCurrent[i] = it == m_StreamingNodeActive.end() || it->second;
            unitDesired[i] = units[i].alwaysActive ||
                DecideStreamingObjectActive(
                    bounds[i], rootId, camera, m_WorldStreamingSettings,
                    unitCurrent[i], occluders.data(), occluders.size(),
                    &occlusionBudget);
            if (unitDesired[i] != unitCurrent[i]) {
                transitions.push_back(StreamingTransition{
                    i, unitDesired[i], unitDistance[i]});
            }
        }
        // Orcamento por frame (na primeira decisao do Play aplica
        // tudo de uma vez, para nao desenhar o mundo inteiro e ir
        // apagando aos poucos na frente do jogador).
        std::vector<bool> apply(units.size(), firstDecision);
        if (!firstDecision) {
            for (const std::size_t index : SelectStreamingTransitions(
                     transitions,
                     m_WorldStreamingSettings.maxTransitionsPerFrame)) {
                apply[transitions[index].index] = true;
            }
        }
        m_StreamingActiveCount = 0;
        m_StreamingTotalCount = units.size();
        const bool debugDots = m_Functions.GetCurrentProject()
                                       .worldStreamingDebug &&
                                   !m_PlayerMode;
        for (std::size_t i = 0; i < units.size(); ++i) {
            const bool active = apply[i] ? unitDesired[i] : unitCurrent[i];
            unitCurrent[i] = active;
            if (active) ++m_StreamingActiveCount;
            for (const uint32_t nodeId : units[i].nodeIds) {
                m_StreamingNodeActive[nodeId] = active;
                const auto body = m_PlayBodies.find(nodeId);
                if (body != m_PlayBodies.end() && body->second.body) {
                    // Dormindo: fisica pausa preservando posicao e
                    // velocidade; acordar retoma de onde parou.
                    body->second.body->enabled = active;
                }
            }
            if (debugDots) {
                m_StreamingDebugDots.push_back(StreamingDebugDot{
                    bounds[i].center, bounds[i].radius, active});
            }
        }
    }

    // Assets: ativo carrega/mantem; dormindo mas desejado ou em
    // regiao de prefetch so pre-carrega; resto pode ser podado.
    std::unordered_map<std::string, float> prioritizedAssets;
    const auto offerAsset = [&](const std::string& assetKey, bool active,
                                float distance) {
        const float priority = distance * distance +
            (active ? 0.0f : 1'000'000.0f);
        const auto existing = prioritizedAssets.find(assetKey);
        if (existing == prioritizedAssets.end() ||
            priority < existing->second) {
            prioritizedAssets.insert_or_assign(assetKey, priority);
        }
        if (active) {
            m_ActiveStreamingAssets.insert(assetKey);
            m_MeshLastUseFrame[assetKey] = m_EditorFrame;
        }
    };
    for (std::size_t i = 0; i < units.size(); ++i) {
        const bool active = !visibilityStreaming || unitCurrent[i];
        const bool wanted = !visibilityStreaming || unitDesired[i];
        for (const std::string& assetKey : units[i].assetKeys) {
            if (active || wanted) {
                offerAsset(assetKey, active, unitDistance[i]);
            }
        }
    }
    for (const std::string& assetKey : looseAssets) {
        offerAsset(assetKey, true, 0.0f);
    }

    std::vector<std::pair<std::string, float>> requests;
    requests.reserve(prioritizedAssets.size());
    for (const auto& [assetKey, priority] : prioritizedAssets) {
        if (m_MeshCache.contains(assetKey)) continue;
        const auto failed = m_MeshLoadFailures.find(assetKey);
        const bool retryFailedLoad = failed != m_MeshLoadFailures.end() &&
            m_EditorFrame > failed->second && m_EditorFrame - failed->second > 120;
        if (failed != m_MeshLoadFailures.end() && !retryFailedLoad) continue;
        if (retryFailedLoad) m_MeshLoadFailures.erase(failed);
        requests.emplace_back(assetKey, priority);
    }
    std::sort(requests.begin(), requests.end(),
              [](const auto& left, const auto& right) { return left.second < right.second; });
    for (const auto& [assetKey, priority] : requests) {
        std::string meshFilePath = m_Functions.GetProjectPath();
        if (!meshFilePath.empty() && meshFilePath.back() != '/') meshFilePath += '/';
        meshFilePath += assetKey;
        m_WorldStreaming.RequestMesh(
            assetKey, std::move(meshFilePath), priority);
    }

    if (m_ShowMeshPreview && !m_PreviewMeshPath.empty()) {
        m_ActiveStreamingAssets.insert(m_PreviewMeshPath);
        if (m_PreviewMeshLoaded) {
            m_MeshLastUseFrame[m_PreviewMeshPath] = m_EditorFrame;
        }
    }

    for (auto& completed : m_WorldStreaming.TakeCompleted()) {
        if (!completed.result.success) {
            m_MeshLoadFailures[completed.assetKey] = m_EditorFrame;
            const std::string message = completed.result.errorMessage.empty()
                ? "Falha ao carregar o recurso 3D: " + completed.assetKey
                : completed.assetKey + ": " + completed.result.errorMessage;
            m_Functions.AddLog("[ERROR] Streaming: " + message);
            if (m_ShowMeshPreview && completed.assetKey == m_PreviewMeshPath) {
                m_PreviewMeshError = true;
                m_PreviewErrorMessage = completed.result.errorMessage.empty()
                    ? "Erro ao ler o arquivo 3D."
                    : completed.result.errorMessage;
            }
            continue;
        }

        auto result = std::make_shared<Loaders::OBJResult>(std::move(completed.result));
        m_MeshCache.insert_or_assign(completed.assetKey, result);
        m_MeshLastUseFrame[completed.assetKey] = m_EditorFrame;
        if (m_ShowMeshPreview && completed.assetKey == m_PreviewMeshPath) {
            ApplyPreviewMeshResult(result);
        }
    }

    PruneStreamedMeshes();
}

void EditorView::ApplyPreviewMeshResult(
    const std::shared_ptr<Loaders::OBJResult>& result) {
    if (!result || !result->success) return;
    m_PreviewMeshResource = result;
    m_PreviewMeshLoaded = true;
    m_PreviewPartNames.clear();
    for (const auto& part : result->parts) {
        m_PreviewPartNames.push_back(part.name);
    }
    m_PreviewMaterialWarning = result->materialWarning;
    m_PreviewMaterialCount = result->materials.size();
    m_PreviewHasMaterials = !result->materials.empty();
    m_PreviewDiffuseTexture.clear();
    m_PreviewDiffuseTextureExists = false;
    if (!result->diffuseTexturePath.empty()) {
        const size_t slash = result->diffuseTexturePath.find_last_of("/\\");
        m_PreviewDiffuseTexture = slash == std::string::npos
            ? result->diffuseTexturePath
            : result->diffuseTexturePath.substr(slash + 1);
        m_PreviewDiffuseTextureExists = result->diffuseTextureExists;
    }
    m_PreviewBounds = result->mesh.ComputeBounds();
    m_MeshLastUseFrame[m_PreviewMeshPath] = m_EditorFrame;
}

void EditorView::PruneStreamedMeshes() {
    constexpr std::size_t kMinimumMeshCacheBudget = 16u * 1024u * 1024u;
    constexpr std::size_t kMaximumMeshCacheBudget = 128u * 1024u * 1024u;
    constexpr std::uint64_t kUnusedFrameLimit = 120;
    std::size_t meshCacheBudget = 64u * 1024u * 1024u;
#if defined(__linux__) || defined(__ANDROID__)
    const long physicalPages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (physicalPages > 0 && pageSize > 0) {
        const auto physicalMemory = static_cast<std::uint64_t>(physicalPages) *
                                    static_cast<std::uint64_t>(pageSize);
        const auto adaptiveBudget = physicalMemory / 16u;
        meshCacheBudget = static_cast<std::size_t>(std::clamp<std::uint64_t>(
            adaptiveBudget, kMinimumMeshCacheBudget, kMaximumMeshCacheBudget));
    }
#else
    meshCacheBudget = kMaximumMeshCacheBudget;
#endif
    std::size_t residentBytes = 0;
    for (const auto& [assetKey, result] : m_MeshCache) {
        (void)assetKey;
        if (result) {
            residentBytes += EstimateStreamedMeshBytes(*result, m_GPURenderer3D.get());
        }
    }

    for (auto it = m_MeshCache.begin(); it != m_MeshCache.end();) {
        const auto lastUse = m_MeshLastUseFrame.find(it->first);
        const bool unused = m_ActiveStreamingAssets.count(it->first) == 0;
        const bool expired = lastUse == m_MeshLastUseFrame.end() ||
            (m_EditorFrame > lastUse->second &&
             m_EditorFrame - lastUse->second > kUnusedFrameLimit);
        if (unused && expired) {
            if (it->second && m_GPURenderer3D) {
                m_GPURenderer3D->QueueMeshRelease(it->second->mesh);
                QueueOBJTextureReleases(m_GPURenderer3D.get(), *it->second);
            }
            if (it->second) {
                residentBytes -= EstimateStreamedMeshBytes(
                    *it->second, m_GPURenderer3D.get());
            }
            m_MeshLastUseFrame.erase(it->first);
            it = m_MeshCache.erase(it);
        } else {
            ++it;
        }
    }

    while (residentBytes > meshCacheBudget) {
        auto victim = m_MeshCache.end();
        std::uint64_t oldestUse = std::numeric_limits<std::uint64_t>::max();
        for (auto it = m_MeshCache.begin(); it != m_MeshCache.end(); ++it) {
            if (m_ActiveStreamingAssets.count(it->first) != 0) continue;
            const auto lastUse = m_MeshLastUseFrame.find(it->first);
            const std::uint64_t used = lastUse == m_MeshLastUseFrame.end()
                ? 0
                : lastUse->second;
            if (used < oldestUse) {
                oldestUse = used;
                victim = it;
            }
        }
        if (victim == m_MeshCache.end()) break;
        if (victim->second && m_GPURenderer3D) {
            m_GPURenderer3D->QueueMeshRelease(victim->second->mesh);
            QueueOBJTextureReleases(m_GPURenderer3D.get(), *victim->second);
        }
        if (victim->second) {
            residentBytes -= EstimateStreamedMeshBytes(
                *victim->second, m_GPURenderer3D.get());
        }
        m_MeshLastUseFrame.erase(victim->first);
        m_MeshCache.erase(victim);
    }
}

EditorView::~EditorView() {
    if (m_ViewportTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_ViewportTextureID);
        m_ViewportTextureID = 0;
    }
    if (m_PreviewTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_PreviewTextureID);
        m_PreviewTextureID = 0;
    }
    if (m_FolderIconID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_FolderIconID);
        m_FolderIconID = 0;
    }
    if (m_FileIconID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_FileIconID);
        m_FileIconID = 0;
    }
    for (const auto& [type, iconID] : m_SceneNodeIconIDs) {
        (void)type;
        if (iconID != 0) ImGuiSoftwareRenderer::UnregisterTexture(iconID);
    }
}

void EditorView::EnsureFileManagerIcons() {
    if (m_FolderIconID == 0 && s_PastaIconPngSize > 0) {
        m_FolderIconTexture = Renderer::Texture2D::LoadFromMemory(s_PastaIconPngData, s_PastaIconPngSize);
        if (m_FolderIconTexture && m_FolderIconTexture->IsValid()) {
            m_FolderIconID = ImGuiSoftwareRenderer::RegisterTexture(m_FolderIconTexture);
        }
    }
    if (m_FileIconID == 0 && s_ArquivoIconPngSize > 0) {
        m_FileIconTexture = Renderer::Texture2D::LoadFromMemory(s_ArquivoIconPngData, s_ArquivoIconPngSize);
        if (m_FileIconTexture && m_FileIconTexture->IsValid()) {
            m_FileIconID = ImGuiSoftwareRenderer::RegisterTexture(m_FileIconTexture);
        }
    }
    {
        const unsigned char* logoData[3] = {s_AndroidLogoPngData, s_WindowsLogoPngData, s_LinuxLogoPngData};
        const size_t logoSize[3] = {s_AndroidLogoPngSize, s_WindowsLogoPngSize, s_LinuxLogoPngSize};
        for (int i = 0; i < 3; ++i) {
            if (m_PlatformLogoIDs[i] == 0 && logoSize[i] > 0) {
                m_PlatformLogoTextures[i] =
                    Renderer::Texture2D::LoadFromMemory(logoData[i], logoSize[i]);
                if (m_PlatformLogoTextures[i] && m_PlatformLogoTextures[i]->IsValid()) {
                    m_PlatformLogoIDs[i] =
                        ImGuiSoftwareRenderer::RegisterTexture(m_PlatformLogoTextures[i]);
                }
            }
        }
    }
    if (m_Model3DIconID == 0 && s_Modelo3DIconPngSize > 0) {
        m_Model3DIconTexture = Renderer::Texture2D::LoadFromMemory(s_Modelo3DIconPngData, s_Modelo3DIconPngSize);
        if (m_Model3DIconTexture && m_Model3DIconTexture->IsValid()) {
            m_Model3DIconTexture = CropIconToContent(
                m_Model3DIconTexture->GetPixelBuffer(),
                m_Model3DIconTexture->GetWidth(), m_Model3DIconTexture->GetHeight());
        }
        if (m_Model3DIconTexture && m_Model3DIconTexture->IsValid()) {
            m_Model3DIconID = ImGuiSoftwareRenderer::RegisterTexture(m_Model3DIconTexture);
        }
    }
}

void EditorView::EnsureSceneNodeIcons() {
    EnsureFileManagerIcons();
    struct SvgIcon {
        const char* key;
        const char* path;
    };
    static constexpr SvgIcon icons[] = {
        {"scene2D", "Functions/Editor/Tools/images nodes/2D/Scene2D.svg"},
        {"camera", "Functions/Editor/Tools/images nodes/3D/Camera.svg"},
        {"light", "Functions/Editor/Tools/images nodes/3D/Light.svg"},
        {"mesh", "Functions/Editor/Tools/images nodes/3D/Mesh.svg"},
        {"scene3D", "Functions/Editor/Tools/images nodes/3D/Scene3D.svg"},
        {"sky", "Functions/Editor/Tools/images nodes/3D/Sky.svg"},
        {"sun", "Functions/Editor/Tools/images nodes/3D/Sun.svg"},
        {"water", "Functions/Editor/Tools/images nodes/3D/Water.svg"},
        {"posicao", "Functions/Editor/Tools/images nodes/3D/Position.svg"},
        {"rotacao", "Functions/Editor/Tools/images nodes/3D/Rotation.svg"},
        {"escala", "Functions/Editor/Tools/images nodes/3D/Scale.svg"},
        {"animacao", "Functions/Editor/Tools/images nodes/Animation.svg"},
    };
    for (const auto& icon : icons) {
        if (m_SceneNodeIconIDs.contains(icon.key)) continue;
        auto texture = LoadSvgTexture(icon.path);
        if (!texture || !texture->IsValid()) continue;
        const ImTextureID iconID = ImGuiSoftwareRenderer::RegisterTexture(texture);
        if (iconID == 0) continue;
        m_SceneNodeIconTextures.emplace(icon.key, std::move(texture));
        m_SceneNodeIconIDs.emplace(icon.key, iconID);
    }
}

bool EditorView::IsModel3DFile(const std::string& fileName) {
    std::string lowerName = fileName;
    std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string exts[] = {".obj", ".gltf", ".glb", ".stl", ".ply"};
    for (const auto& ext : exts) {

        if (lowerName.size() >= ext.size() &&
            lowerName.compare(lowerName.size() - ext.size(), ext.size(), ext) == 0) {
            return true;
        }
    }
    return false;
}

void EditorView::SetHamburgerMenuOpen(bool open) noexcept {
    m_ShowHamburgerMenu = open;
    if (open) {
        m_OpenHamburgerMenuRequested = true;
    }
}

void EditorView::SetWorkspaceMode(WorkspaceMode mode) {
    m_WorkspaceMode = mode;
    if (mode == WorkspaceMode::Mode2D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode2D);
    } else if (mode == WorkspaceMode::Mode3D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode3D);
    }
}

bool EditorView::OpenProject(const std::string& projectPath) {
    CloseMeshPreview();
    m_WorldStreaming.Reset();
    ClearStreamedMeshes();
    m_ShouldReturnToHub = false;
    m_CurrentProjectPath = projectPath;
    m_IsModified = false;
    m_ShowHamburgerMenu = false;
    m_OpenHamburgerMenuRequested = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_ExportStatus.clear();
    m_ShowRestartConfirmModal = false;
    m_ShowExitConfirmModal = false;
    m_ShowSelectMainSceneModal = false;
    m_ShowSceneCreationHub = false;
    m_OpenSceneCreationHubRequested = false;
    m_ScrollToActiveScene = false;
    m_PressedSceneTabPath.clear();
    m_SceneTabPressDuration = 0.0f;
    m_SceneTabActionPath.clear();
    m_ShowSceneTabActionsModal = false;
    m_OpenSceneTabActionsModalRequested = false;
    m_ShowSceneRenameModal = false;
    m_OpenSceneRenameModalRequested = false;
    m_SceneActionError.clear();
    m_CutSceneNode.reset();
    m_ShowScriptCreationModal = false;
    m_OpenScriptCreationModalRequested = false;
    m_CurrentEditingScript.clear();
    m_ScriptEditorLoadedPath.clear();
    m_ScriptEditorBuffer[0] = '\0';
    m_SaveError.clear();
    m_CurrentFileBrowserPath.clear();
    m_SelectedBrowserItem.clear();
    const bool loaded = m_Functions.LoadProject(projectPath);
    if (loaded && !m_PlayerMode) {
        // Projeto aberto/criado comeca sem nenhum node selecionado:
        // inspector fica inativo ate o usuario tocar num node.
        m_Functions.ClearSelection();
    }
    return loaded;
}

void EditorView::CloseProject(bool saveModifications) {
    if (saveModifications && IsModified()) {
        // Salva os arquivos novos e modificados na pasta do projeto (Sharp Projects)
        if (!m_Functions.SaveProject()) {
            m_IsModified = true;
            m_SaveError = "Não foi possível salvar o projeto. Verifique o espaço e as permissões e tente novamente.";
            m_ShowExitConfirmModal = true;
            return;
        }
    } else {
        // Sai sem salvar: descarta tudo que está só na memória
        m_Functions.DiscardUnsavedChanges();
    }
    m_SaveError.clear();
    CloseMeshPreview();
    m_WorldStreaming.Reset();
    ClearStreamedMeshes();
    m_Functions.CloseProject();
    m_ShouldReturnToHub = true;
    m_CurrentProjectPath.clear();
    m_IsModified = false;
    m_ShowHamburgerMenu = false;
    m_OpenHamburgerMenuRequested = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_ExportStatus.clear();
    m_ShowRestartConfirmModal = false;
    m_ShowExitConfirmModal = false;
    m_ShowSelectMainSceneModal = false;
    m_ShowSceneCreationHub = false;
    m_OpenSceneCreationHubRequested = false;
    m_ScrollToActiveScene = false;
    m_PressedSceneTabPath.clear();
    m_SceneTabPressDuration = 0.0f;
    m_SceneTabActionPath.clear();
    m_ShowSceneTabActionsModal = false;
    m_OpenSceneTabActionsModalRequested = false;
    m_ShowSceneRenameModal = false;
    m_OpenSceneRenameModalRequested = false;
    m_SceneActionError.clear();
    m_CutSceneNode.reset();
    m_ShowScriptCreationModal = false;
    m_OpenScriptCreationModalRequested = false;
    m_CurrentEditingScript.clear();
    m_ScriptEditorLoadedPath.clear();
    m_ScriptEditorBuffer[0] = '\0';
}

void EditorView::RestartEditor(bool saveModifications) {
    if (saveModifications && IsModified()) {
        // Salva os arquivos novos e modificados na pasta do projeto (Sharp Projects)
        if (!m_Functions.SaveProject()) {
            m_IsModified = true;
            m_SaveError = "Não foi possível salvar o projeto. Verifique o espaço e as permissões e tente novamente.";
            m_ShowRestartConfirmModal = true;
            return;
        }
    } else {
        // Reinicia sem salvar: descarta tudo que está só na memória
        m_Functions.DiscardUnsavedChanges();
    }

    const std::string projPath = m_CurrentProjectPath;
    m_SaveError.clear();
    CloseMeshPreview();

    // Fecha o editor atual por completo...
    m_Functions.CloseProject();
    m_Functions = Functions::EditorFunctions();

    // ...e inicia um editor novo, do zero, do mesmo projeto
    m_ShouldReturnToHub = false;
    m_WorkspaceMode = WorkspaceMode::Mode2D;
    m_IsModified = false;
    m_ShowRestartConfirmModal = false;
    m_ShowExitConfirmModal = false;
    m_ShowSelectMainSceneModal = false;
    m_ShowSceneCreationHub = false;
    m_OpenSceneCreationHubRequested = false;
    m_ScrollToActiveScene = false;
    m_PressedSceneTabPath.clear();
    m_SceneTabPressDuration = 0.0f;
    m_SceneTabActionPath.clear();
    m_ShowSceneTabActionsModal = false;
    m_OpenSceneTabActionsModalRequested = false;
    m_ShowSceneRenameModal = false;
    m_OpenSceneRenameModalRequested = false;
    m_SceneActionError.clear();
    m_ShowHamburgerMenu = false;
    m_OpenHamburgerMenuRequested = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;

    if (!projPath.empty() && m_Functions.LoadProject(projPath)) {
        m_CurrentProjectPath = projPath;
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
        m_Functions.AddLog("[INFO] Editor reiniciado com sucesso.");
    } else if (!projPath.empty()) {
        // Projeto não pôde ser reaberto: volta para a página principal
        m_CurrentProjectPath.clear();
        m_ShouldReturnToHub = true;
    }
}

bool EditorView::IsPlaying() const noexcept {
    return m_Functions.GetPlayState() == Functions::EditorPlayState::Playing;
}

void EditorView::TriggerPlayToggle() {
    if (IsPlaying()) {
        ClearPlayPhysics(true);
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
        return;
    }

    if (m_PlayerMode) {
        // LoadProject opens the legacy scene.sharp / a default scene
        // (sky + sun only); the exported game must start on the project's
        // main scene. LoadScene rejects paths without the Scenes/ prefix
        // or .shcn extension and its result was ignored, so a mainScene
        // stored as just "Cena3D" silently left the default scene on
        // screen: sky and joysticks, no water/nodes. Normalize, check the
        // result, and fall back to the available scenes.
        auto tryLoadScene = [this](std::string path) {
            std::replace(path.begin(), path.end(), '\\', '/');
            if (path.empty()) return false;
            if (path.rfind("Scenes/", 0) != 0) path = "Scenes/" + path;
            if (path.size() < 5 || path.compare(path.size() - 5, 5, ".shcn") != 0)
                path += ".shcn";
            return m_Functions.LoadScene(path);
        };
        auto treeHas3D = [this]() {
            std::vector<Functions::SceneNode*> pending;
            if (auto root = m_Functions.GetRootNode()) pending.push_back(root.get());
            while (!pending.empty()) {
                Functions::SceneNode* node = pending.back();
                pending.pop_back();
                if (node->type == Functions::EditorTools::kCena3DType ||
                    node->type == Functions::EditorTools::kScene3DType ||
                    node->type == Functions::EditorTools::kWater3DType ||
                    node->type == "MeshInstance3D")
                    return true;
                for (const auto& child : node->children)
                    if (child) pending.push_back(child.get());
            }
            return false;
        };
        bool loaded = false;
        if (m_Functions.HasMainScene())
            loaded = tryLoadScene(m_Functions.GetMainScene());
        if (!loaded) {
            for (const auto& scene : m_Functions.GetAvailableScenes()) {
                if (tryLoadScene(scene) && treeHas3D()) { loaded = true; break; }
            }
        }
        // Start looking through the scene Camera3D node when there is
        // one; joysticks then move from there. Without it, keep the
        // default framing.
        {
            std::function<bool(const std::shared_ptr<Functions::SceneNode>&,
                               const Math::Matrix4x4&, const Math::Quaternion&)>
                findCamera;
            findCamera = [&](const std::shared_ptr<Functions::SceneNode>& node,
                             const Math::Matrix4x4& parentMatrix,
                             const Math::Quaternion& parentRotation) -> bool {
                if (!node || !node->visible) return false;
                Math::Matrix4x4 worldMatrix = parentMatrix;
                Math::Quaternion worldRotation = parentRotation;
                if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
                    node->type == Functions::EditorTools::kWater3DType ||
                    node->type == "Light3D" || node->type == "Camera3D") {
                    const Math::Quaternion localRotation = Math::Quaternion::FromEuler(
                        node->rotation[0] * kDegToRad, node->rotation[1] * kDegToRad,
                        node->rotation[2] * kDegToRad);
                    worldMatrix = parentMatrix * Math::Transform3D(
                        Math::Vector3(node->position[0], node->position[1],
                                      node->position[2]),
                        localRotation,
                        Math::Vector3(node->scale[0], node->scale[1],
                                      node->scale[2])).GetWorldMatrix();
                    worldRotation = (parentRotation * localRotation).Normalized();
                }
                if (node->type == "Camera3D") {
                    m_CameraPos = worldMatrix.MultiplyPoint(Math::Vector3::Zero);
                    const Math::Vector3 forward =
                        (worldRotation * Math::Vector3(0.0f, 0.0f, -1.0f)).Normalized();
                    m_CameraPitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
                    m_CameraYaw = std::atan2(forward.x, forward.z);
                    return true;
                }
                for (const auto& child : node->children)
                    if (findCamera(child, worldMatrix, worldRotation)) return true;
                return false;
            };
            bool foundCamera = false;
            if (auto root = m_Functions.GetRootNode())
                foundCamera = findCamera(root, Math::Matrix4x4::Identity(),
                                         Math::Quaternion::Identity());
            // A Camera3D dropped at the origin sits at y=0, exactly on
            // the water/ground plane, looking horizontally: the plane
            // is edge-on/coplanar and rasterizes to nothing, so the
            // exported game showed sky only even though the scene and
            // Water3D were loaded and drawn. When the authored camera
            // is at/below the highest water plane (or there is none),
            // frame the scene like the editor default camera
            // (center + (0, 2.4, 7), pitch -0.16) so nodes are visible.
            // A camera placed above the plane is respected as authored.
            float waterPlaneY = -1.0e30f;
            Math::Vector3 sceneCenter(0.0f, 0.0f, 0.0f);
            int centerCount = 0;
            std::vector<Functions::SceneNode*> pending;
            if (auto root = m_Functions.GetRootNode()) pending.push_back(root.get());
            while (!pending.empty()) {
                Functions::SceneNode* node = pending.back();
                pending.pop_back();
                if (node->type == Functions::EditorTools::kWater3DType) {
                    waterPlaneY = std::max(waterPlaneY, node->position[1]);
                    sceneCenter += Math::Vector3(node->position[0], node->position[1],
                                                 node->position[2]);
                    ++centerCount;
                } else if (node->type == "MeshInstance3D") {
                    sceneCenter += Math::Vector3(node->position[0], node->position[1],
                                                 node->position[2]);
                    ++centerCount;
                }
                for (const auto& child : node->children)
                    if (child) pending.push_back(child.get());
            }
            if (centerCount > 0) sceneCenter = sceneCenter * (1.0f / centerCount);
            const bool cameraDegenerate = !foundCamera ||
                (waterPlaneY > -1.0e29f && m_CameraPos.y <= waterPlaneY + 0.25f);
            if (cameraDegenerate && treeHas3D()) {
                m_CameraPos = sceneCenter + Math::Vector3(0.0f, 2.4f, 7.0f);
                m_CameraYaw = 3.14159265f;
                m_CameraPitch = -0.16f;
            }
        }
        bool is3D = false;
        std::vector<Functions::SceneNode*> stack;
        if (auto root = m_Functions.GetRootNode()) stack.push_back(root.get());
        while (!stack.empty() && !is3D) {
            Functions::SceneNode* node = stack.back();
            stack.pop_back();
            if (node->type == Functions::EditorTools::kCena3DType ||
                node->type == Functions::EditorTools::kScene3DType) {
                is3D = true;
                break;
            }
            for (const auto& child : node->children)
                if (child) stack.push_back(child.get());
        }
        SetWorkspaceMode(is3D ? WorkspaceMode::Mode3D : WorkspaceMode::Mode2D);
        m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
        // Jogo exportado: animacao com keyframes roda sozinha,
        // mesmo se o autoplay ficou desligado no editor.
        Functions::UpdateAnimations(m_Functions.GetRootNode(), 0.0f, true, true);
        return;
    }

    if (m_Functions.HasMainScene()) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
        return;
    }

    // No main scene defined yet: ask the user which scene should start the game.
    m_ShowSelectMainSceneModal = true;
}

void EditorView::SelectMainScene(const std::string& sceneRelativePath) {
    if (sceneRelativePath.empty()) return;

    const std::string chosenScene = NormalizeScenePath(sceneRelativePath);

    // If the chosen scene is the one currently open in memory and it has not
    // been written to disk yet, save it now so it becomes a real .shcn file.
    if (m_Functions.IsCurrentSceneUnsaved()) {
        if (NormalizeScenePath(m_Functions.GetCurrentScenePath()) == chosenScene) {
            m_Functions.SaveCurrentScene();
        }
    }

    m_Functions.SetMainScene(chosenScene);
    m_ShowSelectMainSceneModal = false;
    m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
}

void EditorView::TriggerRestartPlay() {
    ClearPlayPhysics(true);
    m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
}

// ════════════════════════════════════════════════════════════════
//  Física 3D no Play: objetos x água
// ════════════════════════════════════════════════════════════════
//
//  Por que nada acontecia antes: o PhysicsWorld3D já sabia flutuar,
//  arrastar e avisar a entrada na água — mas ninguém o usava no
//  editor. O Play era só um estado (Playing/Stopped) e a viewport
//  desenhava os nós sempre na posição salva na cena.
//
//  Agora, ao apertar Play, o mundo físico é montado a partir da
//  cena: cada MeshInstance3D/Node3D com "Corpo rígido" vira um corpo
//  (esfera aproximada pelo tamanho do mesh), o primeiro Water3D
//  visível vira a superfície de água (altura, densidade, correnteza
//  e ondas do inspetor) e o chão fica 4 m abaixo da água, para o
//  objeto poder afundar. Ao entrar na água com velocidade, o impacto
//  vira um ripple (anel + espuma) no renderer; enquanto o objeto
//  boia, ele balança com as ondas e solta anéis fracos. Ao parar,
//  as posições originais voltam e nada do Play é salvo.

float EditorView::ComputeNodeCollisionRadius(
    const std::shared_ptr<Functions::SceneNode>& node) const {
    if (!node) return 0.5f;
    const float maxScale = std::max({std::abs(node->scale[0]),
                                     std::abs(node->scale[1]),
                                     std::abs(node->scale[2]), 0.01f});
    // "Objeto 3D" raiz de modelo importado: só agrupa os filhos, sem
    // geometria própria — o raio cobre as partes dele.
    if (node->meshPartIndex == Functions::kMeshPartGroupOnly) {
        float radius = 0.0f;
        for (const auto& child : node->children) {
            if (!child || !child->visible) continue;
            const float childRadius = ComputeNodeCollisionRadius(child);
            const float offset = std::sqrt(child->position[0] * child->position[0] +
                                           child->position[1] * child->position[1] +
                                           child->position[2] * child->position[2]);
            radius = std::max(radius, childRadius + offset * maxScale);
        }
        return std::max(radius, 0.25f);
    }
    float largestExtent = 1.0f; // cubo padrão (1 x 1 x 1)
    if (!node->meshPath.empty()) {
        const auto it = m_MeshCache.find(node->meshPath);
        if (it != m_MeshCache.end()) {
            largestExtent = std::max(it->second->mesh.ComputeBounds().largestExtent, 0.01f);
        }
    } else if (m_EditorMeshesInitialized) {
        largestExtent = std::max(m_CubeMesh.ComputeBounds().largestExtent, 0.01f);
    }
    return 0.5f * largestExtent * maxScale;
}

// Antes, flutuação e chão usavam ComputeNodeCollisionRadius (que usa a
// MAIOR escala entre X/Y/Z) como meia-altura vertical. Isso misturava os
// eixos: só mudar a largura (X) de um cubo já inflava o "raio" usado como
// meia-altura em Y, fazendo o objeto boiar/descansar bem mais alto do que
// deveria — sem nunca encostar de verdade na água (e, no shader, o corpo
// enviado para o reflexo/espuma ficava com um raio enorme, aparecendo como
// aquela bolinha branca extra sobre a água). Aqui usamos só a escala em Y.
bool EditorView::ComputeNodeVerticalExtent(
    const std::shared_ptr<Functions::SceneNode>& node,
    float& bottom, float& top) const {
    if (!node || !node->visible) return false;
    const float scaleY = node->scale[1] == 0.0f ? 1.0f : node->scale[1];
    bool has = false;
    float lo = 0.0f, hi = 0.0f;
    const auto include = [&](float a, float b) {
        if (!has) { lo = a; hi = b; has = true; }
        else { lo = std::min(lo, a); hi = std::max(hi, b); }
    };
    // Geometria propria (grupo de modelo importado nao tem).
    if (node->type == "MeshInstance3D" &&
        node->meshPartIndex != Functions::kMeshPartGroupOnly) {
        float meshLo = -0.5f, meshHi = 0.5f; // cubo padrao
        const Geometry::Mesh3D* mesh = nullptr;
        if (!node->meshPath.empty()) {
            const auto it = m_MeshCache.find(node->meshPath);
            if (it != m_MeshCache.end() && it->second) mesh = &it->second->mesh;
        } else if (m_EditorMeshesInitialized) {
            mesh = &m_CubeMesh;
        }
        if (mesh && !mesh->vertices.empty()) {
            // So os vertices da parte: bounds do mesh inteiro em cada
            // parte inflava a altura (e o empuxo) do personagem.
            bool first = true;
            const auto take = [&](uint32_t id) {
                if (id >= mesh->vertices.size()) return;
                const float y = mesh->vertices[id].position.y;
                if (first) { meshLo = meshHi = y; first = false; }
                else { meshLo = std::min(meshLo, y); meshHi = std::max(meshHi, y); }
            };
            if (node->meshPartIndex >= 0 &&
                node->meshPartIndex < static_cast<int>(mesh->parts.size()) &&
                !mesh->indices.empty()) {
                const auto& part = mesh->parts[static_cast<size_t>(node->meshPartIndex)];
                const size_t start = std::min<size_t>(part.indexStart, mesh->indices.size());
                const size_t count = std::min<size_t>(part.indexCount, mesh->indices.size() - start);
                for (size_t i = start; i < start + count; ++i) take(mesh->indices[i]);
            } else {
                for (uint32_t i = 0; i < mesh->vertices.size(); ++i) take(i);
            }
        }
        include(meshLo, meshHi);
    }
    // Filhos/partes andam junto: entram no fundo/topo do corpo.
    for (const auto& child : node->children) {
        float childLo = 0.0f, childHi = 0.0f;
        if (ComputeNodeVerticalExtent(child, childLo, childHi)) {
            include(childLo + child->position[1], childHi + child->position[1]);
        }
    }
    if (!has) return false;
    bottom = lo * scaleY;
    top = hi * scaleY;
    if (bottom > top) std::swap(bottom, top);
    return top > bottom;
}

float EditorView::ComputeNodeVerticalHalfHeight(
    const std::shared_ptr<Functions::SceneNode>& node) const {
    float bottom = 0.0f, top = 0.0f;
    if (ComputeNodeVerticalExtent(node, bottom, top)) {
        return std::max(0.5f * (top - bottom), 0.01f);
    }
    return 0.5f;
}

void EditorView::BuildPlayPhysics() {
    ClearPlayPhysics(false);
    auto root = m_Functions.GetRootNode();
    if (!root) return;
    EnsureEditorMeshes();

    m_PlayPhysics.SetFixedTimeStep(1.0f / 60.0f);
    // 3, nao 8: frame lento nao pode virar espiral de fisica.
    m_PlayPhysics.SetMaxSubSteps(3);

    std::shared_ptr<Functions::SceneNode> waterNode;
    Math::Vector3 waterWorldPos{0.0f, 0.0f, 0.0f};
    Math::Vector3 waterWorldScale{1.0f, 1.0f, 1.0f};

    // Percorre a cena com o transform do pai (igual ao desenho):
    // a posição do corpo é a posição no mundo; os filhos de um nó
    // com corpo andam junto com ele, então não ganham corpo próprio.
    std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                       const Math::Matrix4x4&)> visit;
    visit = [&](const std::shared_ptr<Functions::SceneNode>& node,
                const Math::Matrix4x4& parentMatrix) {
        if (!node || !node->visible) return;
        Math::Matrix4x4 localMatrix = Math::Matrix4x4::Identity();
        if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
            node->type == Functions::EditorTools::kWater3DType) {
            const Math::Transform3D nodeTransform(
                Math::Vector3(node->position[0], node->position[1], node->position[2]),
                Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                            node->rotation[1] * kDegToRad,
                                            node->rotation[2] * kDegToRad),
                Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
            localMatrix = nodeTransform.GetWorldMatrix();
        }
        const Math::Matrix4x4 worldMatrix = parentMatrix * localMatrix;

        if (node->type == Functions::EditorTools::kWater3DType && !waterNode) {
            waterNode = node;
            waterWorldPos = worldMatrix.MultiplyPoint(Math::Vector3::Zero);
            const auto axis = [&](int c) {
                return Math::Vector3(worldMatrix(0, c), worldMatrix(1, c),
                                     worldMatrix(2, c)).Length();
            };
            waterWorldScale = Math::Vector3(axis(0), axis(1), axis(2));
        }

        // Plataforma/objeto comum (sem corpo rigido, ou estatico):
        // colisao em cada poligono do mesh (triangulos no mundo),
        // nao caixa por cima. Sem mesh carregado, caixa de reserva.
        if (node->type == "MeshInstance3D" &&
            node->meshPartIndex != Functions::kMeshPartGroupOnly &&
            !(node->isRigidBody &&
              node->bodyType != Functions::PhysicsBodyType::Static)) {
            const Geometry::Mesh3D* mesh = nullptr;
            if (!node->meshPath.empty()) {
                const auto it = m_MeshCache.find(node->meshPath);
                if (it != m_MeshCache.end() && it->second) {
                    mesh = &it->second->mesh;
                }
            } else if (m_EditorMeshesInitialized) {
                mesh = &m_CubeMesh;
            }
            bool addedTriangles = false;
            if (mesh && mesh->indices.size() >= 3) {
                size_t start = 0;
                size_t count = mesh->indices.size();
                if (node->meshPartIndex >= 0 &&
                    node->meshPartIndex <
                        static_cast<int>(mesh->parts.size())) {
                    const auto& part =
                        mesh->parts[static_cast<size_t>(node->meshPartIndex)];
                    start = part.indexStart;
                    count = part.indexCount;
                }
                if (start < mesh->indices.size()) {
                    count = std::min(count, mesh->indices.size() - start);
                    std::vector<std::array<Math::Vector3, 3>> triangles;
                    triangles.reserve(count / 3);
                    for (size_t i = start; i + 2 < start + count; i += 3) {
                        const uint32_t a = mesh->indices[i];
                        const uint32_t b = mesh->indices[i + 1];
                        const uint32_t c = mesh->indices[i + 2];
                        if (a >= mesh->vertices.size() ||
                            b >= mesh->vertices.size() ||
                            c >= mesh->vertices.size()) continue;
                        triangles.push_back({
                            worldMatrix.MultiplyPoint(mesh->vertices[a].position),
                            worldMatrix.MultiplyPoint(mesh->vertices[b].position),
                            worldMatrix.MultiplyPoint(mesh->vertices[c].position)});
                    }
                    if (!triangles.empty()) {
                        m_PlayPhysics.AddStaticMeshTriangles(triangles);
                        addedTriangles = true;
                        // Plataforma de cubo padrao: caixa estatica junto
                        // garante descanso firme no topo (varredura
                        // anti-tunel), sem depender so dos triangulos.
                        if (node->meshPath.empty()) {
                            const auto axisLen2 = [&](int c) {
                                return Math::Vector3(worldMatrix(0, c), worldMatrix(1, c),
                                                     worldMatrix(2, c)).Length();
                            };
                            Collision::AABBCollider3D topBox;
                            topBox.center = worldMatrix.MultiplyPoint(Math::Vector3::Zero);
                            topBox.halfExtents = {std::max(axisLen2(0) * 0.5f, 0.01f),
                                                  std::max(axisLen2(1) * 0.5f, 0.01f),
                                                  std::max(axisLen2(2) * 0.5f, 0.01f)};
                            m_PlayPhysics.AddStaticBox(topBox);
                        }
                    }
                }
            }
            if (!addedTriangles) {
                Math::Vector3 extent{1.0f, 1.0f, 1.0f};
                Math::Vector3 center{0.0f, 0.0f, 0.0f};
                if (!node->meshPath.empty()) {
                    const auto it = m_MeshCache.find(node->meshPath);
                    if (it != m_MeshCache.end()) {
                        const auto bounds = it->second->mesh.ComputeBounds();
                        if (bounds.valid) { extent = bounds.extent; center = bounds.center; }
                    }
                }
                const auto axisLen = [&](int c) {
                    return Math::Vector3(worldMatrix(0, c), worldMatrix(1, c),
                                         worldMatrix(2, c)).Length();
                };
                Collision::AABBCollider3D box;
                box.center = worldMatrix.MultiplyPoint(center);
                box.halfExtents = {std::max(extent.x * axisLen(0) * 0.5f, 0.01f),
                                   std::max(extent.y * axisLen(1) * 0.5f, 0.01f),
                                   std::max(extent.z * axisLen(2) * 0.5f, 0.01f)};
                m_PlayPhysics.AddStaticBox(box);
            }
        }
        if ((node->type == "MeshInstance3D" || node->type == "Node3D") &&
            node->isRigidBody &&
            node->bodyType != Functions::PhysicsBodyType::Static) {
            const Physics::BodyType3D bodyType =
                node->bodyType == Functions::PhysicsBodyType::Static
                    ? Physics::BodyType3D::Static
                    : node->bodyType == Functions::PhysicsBodyType::Kinematic
                          ? Physics::BodyType3D::Kinematic
                          : Physics::BodyType3D::Dynamic;
            auto body = m_PlayPhysics.CreateBody(bodyType);
            body->position = worldMatrix.MultiplyPoint(Math::Vector3::Zero);
            body->radius = ComputeNodeCollisionRadius(node);
            // Meia-altura vertical de verdade (só escala em Y) — não o raio
            // da esfera de colisão, que cresce junto com largura/profundidade.
            body->buoyancyHalfHeight = ComputeNodeVerticalHalfHeight(node);
            // Fundo/topo reais p/ empuxo: origem nos pes nao e centro,
            // senao o personagem flutua no ar sobre a agua.
            float extentBottom = 0.0f, extentTop = 0.0f;
            if (ComputeNodeVerticalExtent(node, extentBottom, extentTop)) {
                body->buoyancyBottomOffset = extentBottom;
                body->buoyancyTopOffset = extentTop;
            }
            body->SetMass(std::clamp(node->mass, 0.1f, 100.0f));
            // Na água, a massa do nó vale como densidade relativa:
            // abaixo de 1 o corpo flutua, acima de 1 ele afunda.
            body->density = std::clamp(node->mass, 0.1f, 2.0f);
            body->friction = std::clamp(node->friction, 0.0f, 1.0f);
            // Contorno real do personagem: amostra vertices do mesh
            // dele (e das partes filhas) p/ colisao seguir a silhueta
            // - pe, cabeca, braco - nao caixa/capsula por cima.
            {
                std::vector<Math::Vector3> samples;
                std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                                   const Math::Matrix4x4&)> collect =
                    [&](const std::shared_ptr<Functions::SceneNode>& n,
                        const Math::Matrix4x4& parentM) {
                    if (!n || !n->visible) return;
                    Math::Matrix4x4 localM = Math::Matrix4x4::Identity();
                    if (n != node &&
                        (n->type == "MeshInstance3D" || n->type == "Node3D")) {
                        const Math::Transform3D t(
                            Math::Vector3(n->position[0], n->position[1], n->position[2]),
                            Math::Quaternion::FromEuler(n->rotation[0] * kDegToRad,
                                                        n->rotation[1] * kDegToRad,
                                                        n->rotation[2] * kDegToRad),
                            Math::Vector3(n->scale[0], n->scale[1], n->scale[2]));
                        localM = t.GetWorldMatrix();
                    }
                    const Math::Matrix4x4 worldM = parentM * localM;
                    if (n->type == "MeshInstance3D" &&
                        n->meshPartIndex != Functions::kMeshPartGroupOnly) {
                        const Geometry::Mesh3D* mesh = nullptr;
                        if (!n->meshPath.empty()) {
                            const auto it = m_MeshCache.find(n->meshPath);
                            if (it != m_MeshCache.end() && it->second)
                                mesh = &it->second->mesh;
                        } else if (m_EditorMeshesInitialized) {
                            mesh = &m_CubeMesh;
                        }
                        if (mesh && !mesh->vertices.empty()) {
                            // So vertices usados pela parte (ou todos).
                            std::vector<uint32_t> ids;
                            if (n->meshPartIndex >= 0 &&
                                n->meshPartIndex < static_cast<int>(mesh->parts.size()) &&
                                !mesh->indices.empty()) {
                                const auto& part = mesh->parts[static_cast<size_t>(n->meshPartIndex)];
                                const size_t start = std::min<size_t>(part.indexStart, mesh->indices.size());
                                const size_t count = std::min<size_t>(part.indexCount, mesh->indices.size() - start);
                                ids.reserve(count);
                                for (size_t i = start; i < start + count; ++i)
                                    ids.push_back(mesh->indices[i]);
                            }
                            const size_t total = ids.empty() ? mesh->vertices.size() : ids.size();
                            // Teto mobile: ~96 pontos por parte (512
                            // amostras x triangulos x substeps era o
                            // peso do Play no celular).
                            const size_t stride = std::max<size_t>(1, total / 96);
                            Math::Vector3 lo{1e30f,1e30f,1e30f}, hi{-1e30f,-1e30f,-1e30f};
                            std::array<Math::Vector3,6> extremes{};
                            for (size_t i = 0; i < total; ++i) {
                                const uint32_t id = ids.empty() ? static_cast<uint32_t>(i) : ids[i];
                                if (id >= mesh->vertices.size()) continue;
                                const Math::Vector3 w =
                                    worldM.MultiplyPoint(mesh->vertices[id].position) - body->position;
                                if (w.x < lo.x) { lo.x = w.x; extremes[0] = w; }
                                if (w.x > hi.x) { hi.x = w.x; extremes[1] = w; }
                                if (w.y < lo.y) { lo.y = w.y; extremes[2] = w; }
                                if (w.y > hi.y) { hi.y = w.y; extremes[3] = w; }
                                if (w.z < lo.z) { lo.z = w.z; extremes[4] = w; }
                                if (w.z > hi.z) { hi.z = w.z; extremes[5] = w; }
                                if (i % stride == 0) samples.push_back(w);
                            }
                            for (const auto& e : extremes) samples.push_back(e);
                        }
                    }
                    for (const auto& child : n->children) collect(child, worldM);
                };
                collect(node, worldMatrix);
                if (samples.size() > 192) {
                    // Mantem os pes (menores Y) + amostra uniforme do resto.
                    std::sort(samples.begin(), samples.end(),
                              [](const Math::Vector3& a, const Math::Vector3& b){ return a.y < b.y; });
                    std::vector<Math::Vector3> capped(samples.begin(), samples.begin() + 48);
                    const size_t stride = (samples.size() - 48) / 144 + 1;
                    for (size_t i = 48; i < samples.size() && capped.size() < 192; i += stride)
                        capped.push_back(samples[i]);
                    samples = std::move(capped);
                }
                // Sem mesh de verdade (so cubo padrao sem caminho e
                // grupo vazio) mantem capsula: amostras so se houver
                // geometria importada ou parte de modelo.
                const bool hasRealMesh = !node->meshPath.empty() ||
                    node->meshPartIndex == Functions::kMeshPartGroupOnly;
                if (hasRealMesh && samples.size() >= 4)
                    body->collisionSamples = std::move(samples);
            }
            body->restitution = std::clamp(node->bounce, 0.0f, 1.0f);
            m_PlayBodies[node->id] = PlayBodyInfo{
                node, body, parentMatrix.Inversed(), -100.0f};
            m_PlayStartPositions[node->id] = {node->position[0],
                                              node->position[1],
                                              node->position[2]};
            return; // filhos andam junto com o pai
        }
        for (const auto& child : node->children) visit(child, worldMatrix);
    };
    for (const auto& child : root->children) {
        visit(child, Math::Matrix4x4::Identity());
    }

    if (waterNode) {
        Physics::WaterSurface3D surface;
        surface.height = waterWorldPos.y;
        surface.density = std::clamp(waterNode->waterDensity, 0.1f, 2.0f);
        surface.drag = 2.5f;
        surface.waveHeight = waterNode->waterWaveHeight;
        surface.waveSpeed = waterNode->waterWaveSpeed;
        surface.waveScale = waterNode->waterWaveScale;
        surface.flow = Math::Vector3(waterNode->waterFlow[0], 0.0f,
                                     waterNode->waterFlow[2]);
        surface.choppiness = waterNode->waterChoppiness;
        surface.centerX = waterWorldPos.x;
        surface.centerZ = waterWorldPos.z;
        // Tamanho com a escala do no (a escala dos pais nao entra aqui).
        float areaWidth = waterNode->waterWidth;
        float areaLength = waterNode->waterLength;
        Functions::EditorTools::WaterEffectiveSize(
            waterNode->waterWidth, waterNode->waterLength,
            waterWorldScale.x, waterWorldScale.z, areaWidth, areaLength);
        surface.halfWidth = areaWidth * 0.5f;
        surface.halfLength = areaLength * 0.5f;
        m_PlayPhysics.SetWater(surface);
        // Chão na base do bloco de água: o objeto pode afundar de verdade em
        // vez de parar no plano do chão (y=0) no meio da água.
        // Chao da fisica na base do bloco de agua.
        m_PlayPhysics.SetGroundPlane(
            surface.height - 2.0f * std::max(waterWorldScale.y, 0.05f));
    } else {
        m_PlayPhysics.ClearWater();
        m_PlayPhysics.SetGroundPlane(0.0f);
    }

    // Entrada na agua: a propria malha deforma (cavidade, coroa ao
    // redor do corpo, rebote, churn, ondas). Sem efeito 2D/sprite/
    // folha. Velocidade de entrada manda na amplitude, massa/raio
    // no tamanho, e a velocidade horizontal alonga a reacao.
    m_PlayPhysics.onWaterInteraction = [this](Physics::RigidBody3D& body,
                                              const Physics::WaterInteraction3D& in) {
        if (!in.entered || in.impactSpeed < 0.35f) return;
        const float weight = std::clamp(std::sqrt(std::max(body.GetMass(), 0.01f)), 0.55f, 3.0f);
        const float strength = std::clamp(0.30f + in.impactSpeed / 8.0f, 0.30f, 1.9f);
        const float radius = std::clamp(std::max(body.radius, 0.15f) * (0.85f + 0.20f * weight), 0.15f, 3.0f);
        // Amplitude maior que a do PR #125: no celular a coroa lia
        // como mancha achatada, nao como agua subindo ao redor do
        // corpo. A coroa do shader usa ~1,05x isto de altura.
        const float amplitude = std::clamp(0.10f + in.impactSpeed * 0.105f * (0.65f + 0.35f * weight), 0.08f, 1.6f);
        m_PendingRipples.push_back(PendingRipple{
            body.position.x,
            m_PlayPhysics.GetWaterSurfaceHeight(body.position.x, body.position.z),
            body.position.z, strength, m_SkyTime, radius, amplitude,
            body.velocity.x, body.velocity.z});
        // Churn do corpo: a agua continua fervendo ao redor dele
        // enquanto afunda/boia, decaindo nos proximos segundos.
        for (auto& [id, info] : m_PlayBodies) {
            (void)id;
            if (info.body.get() == &body) {
                info.churn = std::clamp(0.35f + in.impactSpeed / 14.0f, 0.0f, 1.0f);
                info.lastWakeX = body.position.x;
                info.lastWakeZ = body.position.z;
                break;
            }
        }
        m_Functions.AddLog("[INFO] Objeto entrou na água.");
    };

    m_PlayPhysicsBuilt = true;
    m_PlayPhysicsRoot = root;
    if (!m_PlayBodies.empty()) {
        m_Functions.AddLog("[INFO] Física 3D no Play: " +
                           std::to_string(m_PlayBodies.size()) +
                           (m_PlayBodies.size() == 1 ? " corpo." : " corpos."));
    }
}

void EditorView::ClearPlayPhysics(bool restorePositions) {
    if (restorePositions) {
        for (const auto& [id, pos] : m_PlayStartPositions) {
            const auto it = m_PlayBodies.find(id);
            if (it != m_PlayBodies.end() && it->second.node) {
                it->second.node->position[0] = pos[0];
                it->second.node->position[1] = pos[1];
                it->second.node->position[2] = pos[2];
            }
        }
    }
    m_PlayBodies.clear();
    m_PlayStartPositions.clear();
    m_PendingRipples.clear();
    m_PlayPhysics.onWaterInteraction = nullptr;
    m_PlayPhysics.Clear();
    m_PlayPhysics.ClearWater();
    if (m_GPURenderer3D) {
        m_GPURenderer3D->ClearWaterRipples();
        m_GPURenderer3D->SetWaterBodies(nullptr, 0);
    }
    if (m_SoftwareRenderer3D) m_SoftwareRenderer3D->ClearWaterRipples();
    m_PlayPhysicsBuilt = false;
    m_PlayPhysicsRoot.reset();
}

void EditorView::StepPlayPhysics(float deltaTime) {
    if (!m_PlayPhysicsBuilt) return;
    m_PlayPhysics.SetWaterTime(m_SkyTime);
    m_PlayPhysics.Step(deltaTime);

    for (auto& [id, info] : m_PlayBodies) {
        (void)id;
        if (!info.node || !info.body) continue;
        // O corpo guarda a posição no mundo; o nó guarda a local ao pai.
        const Math::Vector3 local = info.parentInverse.MultiplyPoint(info.body->position);
        info.node->position[0] = local.x;
        info.node->position[1] = local.y;
        info.node->position[2] = local.z;
    }

    // Fracao submersa a partir do fundo/topo reais do corpo (origem
    // nos pes em modelo importado, nao o centro).
    const auto submergedOf = [this](const PlayBodyInfo& info) {
        float bottomOffset = -std::max(info.body->buoyancyHalfHeight, 0.001f);
        float topOffset = -bottomOffset;
        if (!info.body->collisionSamples.empty()) {
            bottomOffset = topOffset = info.body->collisionSamples[0].y;
            for (const auto& o : info.body->collisionSamples) {
                bottomOffset = std::min(bottomOffset, o.y);
                topOffset = std::max(topOffset, o.y);
            }
        } else if (info.body->buoyancyTopOffset > info.body->buoyancyBottomOffset) {
            bottomOffset = info.body->buoyancyBottomOffset;
            topOffset = info.body->buoyancyTopOffset;
        }
        const float surface = m_PlayPhysics.GetWaterSurfaceHeight(
            info.body->position.x, info.body->position.z);
        return std::clamp(
            (surface - (info.body->position.y + bottomOffset)) /
                std::max(topOffset - bottomOffset, 0.001f), 0.0f, 1.0f);
    };

    // Reacao continua: corpo parcialmente submerso em movimento
    // deixa esteira (ripples fracos atras, por distancia percorrida)
    // e mantem o churn; boiando, solta aneis fracos ao balancar.
    // A bow wave/esteira em V/espuma continua vem do shader, a
    // partir do movimento enviado mais abaixo.
    if (m_PlayPhysics.HasWater()) {
        const float churnDecay = std::exp(-std::max(deltaTime, 0.0f) * 1.15f);
        for (auto& [id, info] : m_PlayBodies) {
            (void)id;
            if (!info.body || info.body->GetType() != Physics::BodyType3D::Dynamic) continue;
            info.churn *= churnDecay;
            if (!m_PlayPhysics.IsOverWater(info.body->position.x, info.body->position.z)) continue;
            const float submerged = submergedOf(info);
            const float planar = std::hypot(info.body->velocity.x, info.body->velocity.z);
            const float cut = std::clamp(
                std::min(submerged / 0.22f, (1.0f - submerged) / 0.20f), 0.0f, 1.0f);
            if (cut > 0.0f) {
                // Andando submerso mantem a agua agitada; balanco
                // vertical forte (afundando/subindo) tambem.
                info.churn = std::max(info.churn,
                    std::clamp(planar / 9.0f, 0.0f, 0.85f) * cut);
                if (std::abs(info.body->velocity.y) > 1.5f) {
                    info.churn = std::max(info.churn,
                        std::clamp(std::abs(info.body->velocity.y) / 10.0f,
                                   0.0f, 0.8f) * cut);
                }
            }
            bool emittedWake = false;
            if (submerged > 0.04f && submerged < 0.98f && planar > 0.9f) {
                const float dx = info.body->position.x - info.lastWakeX;
                const float dz = info.body->position.z - info.lastWakeZ;
                const float spacing = std::max(info.body->radius * 0.7f, 0.45f);
                if (dx * dx + dz * dz > spacing * spacing) {
                    info.lastWakeX = info.body->position.x;
                    info.lastWakeZ = info.body->position.z;
                    const float inv = 1.0f / planar;
                    m_PendingRipples.push_back(PendingRipple{
                        info.body->position.x -
                            info.body->velocity.x * inv * info.body->radius * 0.7f,
                        m_PlayPhysics.GetWaterSurfaceHeight(
                            info.body->position.x, info.body->position.z),
                        info.body->position.z -
                            info.body->velocity.z * inv * info.body->radius * 0.7f,
                        std::clamp(0.18f + planar * 0.055f, 0.2f, 0.85f) *
                            std::max(cut, 0.25f),
                        m_SkyTime,
                        std::clamp(info.body->radius * 0.85f, 0.15f, 2.2f),
                        std::clamp(0.03f + planar * 0.012f, 0.03f, 0.16f),
                        info.body->velocity.x, info.body->velocity.z});
                    emittedWake = true;
                }
            }
            const float speed = info.body->velocity.Length();
            if (!emittedWake && submerged > 0.05f && submerged < 0.95f &&
                speed > 0.3f && m_SkyTime - info.lastBobRippleTime > 0.7f) {
                info.lastBobRippleTime = m_SkyTime;
                m_PendingRipples.push_back(PendingRipple{
                    info.body->position.x,
                    m_PlayPhysics.GetWaterSurfaceHeight(
                        info.body->position.x, info.body->position.z),
                    info.body->position.z,
                    std::clamp(0.2f + planar * 0.1f, 0.2f, 0.8f), m_SkyTime,
                    std::clamp(info.body->radius, 0.15f, 1.5f), 0.05f,
                    info.body->velocity.x, info.body->velocity.z});
            }
        }
    }

    // Objetos cortando a superficie vao para o shader (reflexo,
    // espuma de contato, bow wave, esteira e churn continuos).
    // Corpo voando acima da agua ou ja afundado inteiro nao entra:
    // antes ele ganhava anel de espuma mesmo no ar.
    if (m_GPURenderer3D) {
        float bodies[16] = {};
        float foam[4] = {};
        float motion[16] = {};
        int count = 0;
        for (const auto& [id, info] : m_PlayBodies) {
            (void)id;
            if (count == 4) break;
            if (!info.body || !m_PlayPhysics.HasWater() ||
                !m_PlayPhysics.IsOverWater(info.body->position.x,
                                           info.body->position.z)) continue;
            const float submerged = submergedOf(info);
            if (submerged <= 0.02f) continue;
            bodies[count * 4 + 0] = info.body->position.x;
            bodies[count * 4 + 1] = info.body->position.y;
            bodies[count * 4 + 2] = info.body->position.z;
            bodies[count * 4 + 3] = info.body->radius;
            motion[count * 4 + 0] = info.body->velocity.x;
            motion[count * 4 + 1] = info.body->velocity.z;
            motion[count * 4 + 2] = submerged;
            motion[count * 4 + 3] = info.churn;
            // O anel de espuma so aparece forte com movimento/churn;
            // parado, vira so uma linha d'agua fraca.
            const float speed = info.body->velocity.Length();
            foam[count] = std::clamp(speed / 2.2f + info.churn * 0.7f,
                                     0.0f, 1.0f);
            ++count;
        }
        m_GPURenderer3D->SetWaterBodies(bodies, count);
        m_GPURenderer3D->SetWaterBodyFoam(foam, count);
        m_GPURenderer3D->SetWaterBodyMotion(motion, count);
    }
}

void EditorView::DrainPendingRipples() {
    if (m_PendingRipples.empty()) return;
#if SHARP_EDITOR_HAS_GPU_3D
    if (m_GPURenderer3D) {
        for (const auto& ripple : m_PendingRipples) {
            m_GPURenderer3D->AddWaterRipple(
                Math::Vector3(ripple.x, ripple.y, ripple.z), ripple.strength, ripple.time,
                ripple.radius, ripple.amplitude, ripple.velX, ripple.velZ);
        }
    }
#else
    if (m_SoftwareRenderer3D) {
        for (const auto& ripple : m_PendingRipples) {
            m_SoftwareRenderer3D->AddWaterRipple(
                Math::Vector3(ripple.x, ripple.y, ripple.z), ripple.strength, ripple.time,
                ripple.radius, ripple.amplitude);
        }
    }
#endif
    m_PendingRipples.clear();
}

int EditorView::GetPlayRippleCount() const noexcept {
    int count = static_cast<int>(m_PendingRipples.size());
    if (m_GPURenderer3D) {
        count = std::max(count, m_GPURenderer3D->GetWaterRippleCount(m_SkyTime));
    }
    if (m_SoftwareRenderer3D) {
        count = std::max(count, m_SoftwareRenderer3D->GetWaterRippleCount(m_SkyTime));
    }
    return count;
}

void EditorView::TriggerMenuOption(const std::string& option) {
    if (option == "Projeto") {
        m_ShowProjectHub = true;
        m_ShowHamburgerMenu = false;
    } else if (option == "Export") {
        m_ShowExportHub = true;
        m_ShowHamburgerMenu = false;
    } else if (option == "Reiniciar Editor") {
        m_ShowHamburgerMenu = false;
        m_SaveError.clear();
        if (IsModified()) {
            m_ShowRestartConfirmModal = true;
        } else {
            RestartEditor(false);
        }
    } else if (option == "Sair") {
        m_ShowHamburgerMenu = false;
        m_SaveError.clear();
        if (IsModified()) {
            m_ShowExitConfirmModal = true;
        } else {
            CloseProject(false);
        }
    }
}

// Scripts hierarquicos: o script de um node controla ele e todos
// os descendentes (filhos, netos...). Script no Cena3D/Scene3D
// controla todos os nodes abaixo dele. Pai antes dos filhos.
void EditorView::StartPlayScripts(
    const std::shared_ptr<Functions::SceneNode>& root) {
    StopPlayScripts();
    m_PlayScriptsStarted = true;
    if (!root) return;
    Functions::SnapshotTransforms(root, m_PlayScriptSnapshot);
    std::vector<std::shared_ptr<Functions::SceneNode>> scriptNodes;
    Functions::CollectScriptNodes(root, scriptNodes);
    for (const auto& node : scriptNodes) {
        std::string source;
        if (!m_Functions.LoadScriptFile(node->scriptPath, source)) {
            m_Functions.AddLog("[ERRO] Script nao encontrado: " +
                               node->scriptPath + " (node " + node->name + ")");
            continue;
        }
        PlayScript play;
        play.node = node;
        play.runtime = std::make_unique<Scripting::ShRuntime>();
        play.runtime->SetOutput([this](const std::string& line) {
            m_Functions.AddLog("[SCRIPT] " + line);
        });
        Functions::InstallNodeScriptBindings(*play.runtime, node);
        if (!play.runtime->Run(source, node->scriptPath)) {
            for (const auto& diag : play.runtime->Diagnostics().All())
                m_Functions.AddLog("[ERRO] " + node->scriptPath + ": " +
                                   diag.Message);
        }
        m_PlayScripts.push_back(std::move(play));
    }
    if (!m_PlayScripts.empty()) {
        m_Functions.AddLog("[INFO] Scripts no Play: " +
                           std::to_string(m_PlayScripts.size()) + ".");
    }
}

void EditorView::UpdatePlayScripts(float deltaTime) {
    for (auto& play : m_PlayScripts) {
        if (!play.runtime || play.updateFailed) continue;
        // World Streaming: script de objeto dormindo pausa junto
        // (sem resetar estado); script da cena/raiz sempre roda.
        if (play.node && !IsNodeStreamingActive(play.node->id)) continue;
        // atualizar(delta) ou update(delta), se o script definiu.
        const char* fn = play.runtime->HasGlobal("atualizar")
                             ? "atualizar"
                             : (play.runtime->HasGlobal("update")
                                    ? "update"
                                    : nullptr);
        if (!fn) continue;
        if (!play.runtime->CallGlobal(
                fn, {Scripting::Value(static_cast<double>(deltaTime))})) {
            play.updateFailed = true; // nao repetir o erro todo frame
            for (const auto& diag : play.runtime->Diagnostics().All())
                m_Functions.AddLog("[ERRO] " + play.node->scriptPath +
                                   " " + fn + ": " + diag.Message);
        }
    }
}

void EditorView::StopPlayScripts() {
    if (!m_PlayScriptSnapshot.empty())
        Functions::RestoreTransforms(m_PlayScriptSnapshot);
    m_PlayScriptSnapshot.clear();
    m_PlayScripts.clear();
    m_PlayScriptsStarted = false;
}

void EditorView::Update(float deltaTime) {
    m_FrameDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    // O relogio da cena (ceu, agua, ripples, gotas) anda em tempo
    // REAL, aqui, uma vez por frame da UI. Antes ele andava dentro
    // do RenderEngineScene3D, que roda a no maximo 30 Hz pelo
    // acumulador mobile, somando so o delta de UM frame da UI: num
    // celular de 120 Hz o tempo do shader andava a ~1/4 do real e
    // um ripple de 4,5 s durava ~18 s no relogio -- coroa virando
    // donut eterno, gotas voando por segundos e patch denso ligado
    // o tempo todo derrubando o FPS (video do Theo, 22/12/2026).
    m_SkyTime += m_FrameDeltaTime;
    m_SceneDeltaAccumulator += m_FrameDeltaTime;

    // Física 3D no Play: os corpos rígidos da cena caem, flutuam e
    // empurram a água; fora do Play nada é simulado e as posições
    // originais voltam (o que acontece no Play não é salvo na cena).
    if (IsPlaying()) {
        auto root = m_Functions.GetRootNode();
        // Scripts antes da fisica: a posicao que o script define e
        // de onde o corpo comeca. atualizar() depois da fisica e
        // da animacao, para o script ter a palavra final no frame.
        if (!m_PlayScriptsStarted) StartPlayScripts(root);
        if (!m_PlayPhysicsBuilt || m_PlayPhysicsRoot != root) BuildPlayPhysics();
        StepPlayPhysics(deltaTime);
        // Animacoes depois da fisica, senao o corpo sobrescreve a
        // posicao animada. No APK roda mesmo sem autoplay.
        Functions::UpdateAnimations(root, deltaTime, false, m_PlayerMode);
        UpdatePlayScripts(deltaTime);
    } else {
        if (m_PlayPhysicsBuilt) ClearPlayPhysics(true);
        if (m_PlayScriptsStarted) StopPlayScripts();
    }
}

void EditorView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    UpdateAndRender(io.DeltaTime > 0.0f ? io.DeltaTime : (1.0f / 60.0f));
}

void EditorView::UpdateViewportTexture(int width, int height) {
    if (width <= 0 || height <= 0) return;

    const bool is3D = (m_WorkspaceMode == WorkspaceMode::Mode3D);

    if (is3D) {
#if SHARP_EDITOR_HAS_GPU_3D
        // GPU path: GPURenderer3D manages its own FBO — no CPU framebuffer needed.
        if (!m_GPURenderer3D) {
            m_GPURenderer3D = std::make_unique<Renderer::GPURenderer3D>();
        }
        // Invalidate CPU-side objects so 2D still works after switching back.
        if (m_ViewportWidth != width || m_ViewportHeight != height) {
            m_ViewportWidth  = width;
            m_ViewportHeight = height;
        }
        return;
#else
        // Desktop uses the software renderer while the GPU backend is Android-only.
#endif
    }

    // CPU / 2D path (unchanged)
    if (!m_ViewportFramebuffer || m_ViewportWidth != width || m_ViewportHeight != height) {
        m_ViewportWidth = width;
        m_ViewportHeight = height;

        m_ViewportFramebuffer = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black
        );
        m_SoftwareRenderer2D  = std::make_unique<Renderer::SoftwareRenderer2D>(m_ViewportFramebuffer);
        m_ViewportDepthBuffer.reset();
        m_SoftwareRenderer3D.reset();

        std::vector<uint8_t> initialPixels(static_cast<size_t>(width * height * 4), 0);
        for (size_t i = 0; i < static_cast<size_t>(width * height); ++i) {
            initialPixels[i * 4 + 3] = 255;
        }
        m_ViewportTexture = std::make_shared<Renderer::Texture2D>(width, height, std::move(initialPixels));

        if (m_ViewportTextureID != 0) {
            ImGuiSoftwareRenderer::UnregisterTexture(m_ViewportTextureID);
        }
        m_ViewportTextureID = ImGuiSoftwareRenderer::RegisterTexture(m_ViewportTexture);
    }
}

void EditorView::RenderEngineScene2D(int width, int height) {
    if (!m_SoftwareRenderer2D || !m_ViewportFramebuffer || width <= 0 || height <= 0) return;

    // Viewport background: sharp dark grid theme
    m_SoftwareRenderer2D->Clear(Renderer::Color(0.07f, 0.09f, 0.12f, 1.0f));

    // Render 2D Engine Grid (Cartesian axes and grid lines)
    const int gridSize = 32;
    int centerX = width / 2;
    int centerY = height / 2;

    Renderer::Color gridSubtle(0.12f, 0.15f, 0.20f, 0.8f);
    for (int x = centerX % gridSize; x < width; x += gridSize) {
        m_SoftwareRenderer2D->DrawLine(x, 0, x, height, gridSubtle);
    }
    for (int y = centerY % gridSize; y < height; y += gridSize) {
        m_SoftwareRenderer2D->DrawLine(0, y, width, y, gridSubtle);
    }

    // Engine Axes (X: Red, Y: Green)
    m_SoftwareRenderer2D->DrawLine(0, centerY, width, centerY, Renderer::Color(0.85f, 0.25f, 0.25f, 0.9f));
    m_SoftwareRenderer2D->DrawLine(centerX, 0, centerX, height, Renderer::Color(0.25f, 0.85f, 0.35f, 0.9f));

    // Render Scene Nodes from Project (e.g. Sprite2D or custom colored nodes)
    auto root = m_Functions.GetRootNode();
    const bool hasSceneChildren = root && !root->children.empty();
    if (!hasSceneChildren) {
        // Empty scene placeholder: a cyan node so the viewport never looks broken.
        const Renderer::Color demoColor(0.145f, 0.388f, 0.922f, 0.9f);
        m_SoftwareRenderer2D->DrawQuad(Math::Vector2{static_cast<float>(centerX), static_cast<float>(centerY)},
                                       Math::Vector2{96.0f, 96.0f}, demoColor);
        m_SoftwareRenderer2D->DrawWireRect(centerX - 48, centerY - 48, 96, 96,
                                           Renderer::Color(1.0f, 1.0f, 1.0f, 0.7f));
    }
    if (root) {
        for (const auto& child : root->children) {
            float posX = static_cast<float>(centerX) + child->position[0];
            float posY = static_cast<float>(centerY) - child->position[1];
            float szX = 48.0f * (child->scale[0] > 0.0f ? child->scale[0] : 1.0f);
            float szY = 48.0f * (child->scale[1] > 0.0f ? child->scale[1] : 1.0f);

            Renderer::Color nodeColor(child->color[0], child->color[1], child->color[2], child->color[3]);
            // Invisible or untinted (default pure white modulation) nodes use the editor's cyan node color
            const bool untinted = child->color[0] >= 0.999f && child->color[1] >= 0.999f
                && child->color[2] >= 0.999f && child->color[3] >= 0.999f;
            if (nodeColor.a < 0.05f || untinted) {
                nodeColor = Renderer::Color(0.145f, 0.388f, 0.922f, 0.9f);
            }

            if (child->type == "Animacao") {
                // Desenho do Animation.svg no viewport 2D: curva de
                // movimento prata, 3 keyframes em losango azul e
                // play prata embaixo. So no editor.
                const Renderer::Color kf(0.15f, 0.39f, 0.92f, 1.0f);
                const Renderer::Color kfLight(0.37f, 0.65f, 0.98f, 1.0f);
                const Renderer::Color silver(0.92f, 0.94f, 0.97f, 1.0f);
                const int cx = static_cast<int32_t>(posX);
                const int cy = static_cast<int32_t>(posY);
                const int curve[6][2] = {{-28, 8}, {-16, 6}, {-8, -14},
                                         {4, -26}, {16, -16}, {28, -20}};
                for (int i = 0; i + 1 < 6; ++i)
                    m_SoftwareRenderer2D->DrawLine(cx + curve[i][0], cy + curve[i][1],
                                                  cx + curve[i + 1][0], cy + curve[i + 1][1],
                                                  silver);
                const int diamonds[3][2] = {{-24, 8}, {4, -26}, {22, -18}};
                for (int d = 0; d < 3; ++d) {
                    const int dx = cx + diamonds[d][0];
                    const int dy = cy + diamonds[d][1];
                    const int r = 10;
                    const Renderer::Color col = d == 2 ? kfLight : kf;
                    for (int t = -r; t <= r; ++t) {
                        const int w = r - (t < 0 ? -t : t);
                        m_SoftwareRenderer2D->DrawLine(dx - w, dy + t, dx + w, dy + t, col);
                    }
                    m_SoftwareRenderer2D->DrawLine(dx, dy - r, dx + r, dy, silver);
                    m_SoftwareRenderer2D->DrawLine(dx + r, dy, dx, dy + r, silver);
                    m_SoftwareRenderer2D->DrawLine(dx, dy + r, dx - r, dy, silver);
                    m_SoftwareRenderer2D->DrawLine(dx - r, dy, dx, dy - r, silver);
                }
                for (int t = -12; t <= 12; ++t) {
                    const int w = 20 - (t < 0 ? -t : t) * 20 / 12;
                    m_SoftwareRenderer2D->DrawLine(cx - 10, cy + 18 + t,
                                                  cx - 10 + w, cy + 18 + t, silver);
                }
                continue;
            }
            // DrawQuad takes the quad CENTER as position (keeps fill aligned with the wire outline)
            m_SoftwareRenderer2D->DrawQuad(
                Math::Vector2{posX, posY},
                Math::Vector2{szX, szY},
                nodeColor
            );
            m_SoftwareRenderer2D->DrawWireRect(
                static_cast<int32_t>(posX - szX * 0.5f),
                static_cast<int32_t>(posY - szY * 0.5f),
                static_cast<int32_t>(szX),
                static_cast<int32_t>(szY),
                Renderer::Color(1.0f, 1.0f, 1.0f, 0.7f)
            );
        }
    }

    // Copy rendered Framebuffer to Texture2D and upload it to the GPU for ImGui display
    PresentViewportToTexture(width, height);
}

Math::Vector3 EditorView::ComputeCameraForward() const {
    const float cosPitch = std::cos(m_CameraPitch);
    const float sinPitch = std::sin(m_CameraPitch);
    return Math::Vector3(cosPitch * std::sin(m_CameraYaw),
                         sinPitch,
                         cosPitch * std::cos(m_CameraYaw));
}

void EditorView::UpdateCamera(float deltaTime) {
    constexpr float rotationSpeed = 2.2f;
    constexpr float movementSpeed = 6.0f;
    constexpr float maxPitch = 1.55334306f;

    // IMPORTANT: the camera basis is right-handed with forward = (sin(yaw), 0, cos(yaw)).
    // Its screen-right vector is cross(forward, up) = (-cos(yaw), 0, sin(yaw)).
    // Both the look and the movement axes therefore use the negative yaw convention;
    // using +yaw here is what made the old joysticks feel horizontally inverted.
    m_CameraYaw -= m_RightStick.x * rotationSpeed * deltaTime;
    m_CameraPitch = std::clamp(
        m_CameraPitch + m_RightStick.y * rotationSpeed * deltaTime,
        -maxPitch,
        maxPitch
    );

    const float cosYaw = std::cos(m_CameraYaw);
    const float sinYaw = std::sin(m_CameraYaw);
    const float cosPitch = std::cos(m_CameraPitch);
    const float sinPitch = std::sin(m_CameraPitch);
    const Math::Vector3 forward(cosPitch * sinYaw, sinPitch, cosPitch * cosYaw);
    const Math::Vector3 right(-cosYaw, 0.0f, sinYaw);

    Math::Vector3 movement = right * m_LeftStick.x + forward * m_LeftStick.y;
    if (movement.LengthSquared() > 1.0f) {
        movement = movement.Normalized();
    }
    m_CameraPos += movement * (movementSpeed * deltaTime);

    // Optional desktop keyboard fallback (WASD / arrow keys).
    const bool keyLeft = Input::Input::IsKeyDown(Input::KeyCode::A) || Input::Input::IsKeyDown(Input::KeyCode::Left);
    const bool keyRight = Input::Input::IsKeyDown(Input::KeyCode::D) || Input::Input::IsKeyDown(Input::KeyCode::Right);
    const bool keyForward = Input::Input::IsKeyDown(Input::KeyCode::W) || Input::Input::IsKeyDown(Input::KeyCode::Up);
    const bool keyBack = Input::Input::IsKeyDown(Input::KeyCode::S) || Input::Input::IsKeyDown(Input::KeyCode::Down);
    const float keyboardX = (keyRight ? 1.0f : 0.0f) - (keyLeft ? 1.0f : 0.0f);
    const float keyboardY = (keyForward ? 1.0f : 0.0f) - (keyBack ? 1.0f : 0.0f);
    if (std::abs(keyboardX) > 0.0f || std::abs(keyboardY) > 0.0f) {
        Math::Vector3 keyboardMovement = right * keyboardX + forward * keyboardY;
        if (keyboardMovement.LengthSquared() > 1.0f) {
            keyboardMovement = keyboardMovement.Normalized();
        }
        m_CameraPos += keyboardMovement * (movementSpeed * deltaTime);
    }
}

bool EditorView::IsGizmoNode(const std::shared_ptr<Functions::SceneNode>& node) const {
    if (!node) return false;
    return node->type == "MeshInstance3D" || node->type == "Node3D" ||
           node->type == Functions::EditorTools::kWater3DType ||
           node->type == Functions::EditorTools::kSun3DType ||
           node->type == "Camera3D" || node->type == "Light3D" ||
           node->type == "Animacao";
}

Math::Matrix4x4 EditorView::GetSelectedNodeWorldMatrix() const {
    const auto root = m_Functions.GetRootNode();
    if (!root) return Math::Matrix4x4::Identity();
    const auto selected = root->FindById(m_Functions.GetSelectedNodeId());
    if (!selected) return Math::Matrix4x4::Identity();
    // Cadeia do nó até a raiz, composta de cima para baixo (o mesmo
    // cálculo que o desenho da cena usa).
    std::vector<std::shared_ptr<Functions::SceneNode>> chain;
    for (auto cur = selected; cur;) {
        chain.push_back(cur);
        cur = cur->parent.lock();
    }
    Math::Matrix4x4 world = Math::Matrix4x4::Identity();
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const auto& node = *it;
        const Math::Transform3D local(
            Math::Vector3(node->position[0], node->position[1], node->position[2]),
            Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                        node->rotation[1] * kDegToRad,
                                        node->rotation[2] * kDegToRad),
            Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
        world = world * local.GetWorldMatrix();
    }
    return world;
}

Math::Matrix4x4 EditorView::GetSelectedNodeParentWorldMatrix() const {
    const auto root = m_Functions.GetRootNode();
    if (!root) return Math::Matrix4x4::Identity();
    const auto selected = root->FindById(m_Functions.GetSelectedNodeId());
    if (!selected) return Math::Matrix4x4::Identity();
    // Mesma cadeia de GetSelectedNodeWorldMatrix, mas sem o próprio nó:
    // é o mundo do pai, que leva o transform local do filho para o mundo.
    std::vector<std::shared_ptr<Functions::SceneNode>> chain;
    for (auto cur = selected; cur;) {
        chain.push_back(cur);
        cur = cur->parent.lock();
    }
    Math::Matrix4x4 world = Math::Matrix4x4::Identity();
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        if (*it == selected) break;
        const auto& node = *it;
        const Math::Transform3D local(
            Math::Vector3(node->position[0], node->position[1], node->position[2]),
            Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                        node->rotation[1] * kDegToRad,
                                        node->rotation[2] * kDegToRad),
            Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
        world = world * local.GetWorldMatrix();
    }
    return world;
}

Math::Quaternion EditorView::GetSelectedNodeParentWorldRotation() const {
    const auto root = m_Functions.GetRootNode();
    if (!root) return Math::Quaternion::Identity();
    const auto selected = root->FindById(m_Functions.GetSelectedNodeId());
    if (!selected) return Math::Quaternion::Identity();
    std::vector<std::shared_ptr<Functions::SceneNode>> chain;
    for (auto cur = selected; cur;) {
        chain.push_back(cur);
        cur = cur->parent.lock();
    }
    Math::Quaternion parentRotation = Math::Quaternion::Identity();
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        if (*it == selected) break;
        const auto& node = *it;
        parentRotation = parentRotation *
            Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                        node->rotation[1] * kDegToRad,
                                        node->rotation[2] * kDegToRad);
    }
    return parentRotation.Normalized();
}

void EditorView::UpdateTransformGizmo(const ImVec2& viewportPos, const ImVec2& contentSize, float scale) {
    m_LastGizmoValid = false;
    m_LastGizmoHandleCount = 0;
    const auto root = m_Functions.GetRootNode();
    const auto selected = root ? root->FindById(m_Functions.GetSelectedNodeId()) : nullptr;
    if (!IsGizmoNode(selected) || IsPlaying() || m_WorkspaceMode != WorkspaceMode::Mode3D ||
        contentSize.x <= 4.0f || contentSize.y <= 4.0f) {
        m_GizmoDragging = false;
        m_GizmoDragAxis = -1;
        return;
    }

    // O node do sol nasce na origem (0,0,0), no meio da cena: na
    // primeira seleção ele vai para o lugar dele — direção do céu *
    // 10 m — para o gizmo aparecer onde o sol está de verdade.
    if (selected->type == Functions::EditorTools::kSun3DType) {
        const float posLength = Math::Vector3(selected->position[0], selected->position[1],
                                              selected->position[2]).Length();
        if (posLength < 0.1f) {
            if (auto skyNode = Functions::EditorTools::FindSky3DParent(selected)) {
                Functions::EditorTools::ApplySkyToSunNode(*selected, *skyNode);
            }
        }
    }

    // Câmera igual à da viewport 3D (mesmos parâmetros de RenderEngineScene3D).
    const Math::Vector3 forward = ComputeCameraForward();
    Camera3D camera;
    camera.position = m_CameraPos;
    camera.target = m_CameraPos + forward;
    camera.up = Math::Vector3{0.0f, 1.0f, 0.0f};
    camera.aspectRatio = contentSize.x / std::max(contentSize.y, 1.0f);
    camera.fov = 1.04719755f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 1500.0f;
    const Math::Matrix4x4 viewProjection = camera.GetViewProjectionMatrix();

    const Math::Matrix4x4 worldMatrix = GetSelectedNodeWorldMatrix();
    const Math::Vector3 center(worldMatrix(0, 3), worldMatrix(1, 3), worldMatrix(2, 3));
    const float distance = std::max(0.5f, (center - m_CameraPos).Length());
    // Tamanho do gizmo constante na tela, sem importar a distância.
    const float gizmoLength = std::clamp(distance * 0.28f, 0.4f, 4.0f);
    const float worldPerPixel =
        (2.0f * distance * std::tan(camera.fov * 0.5f)) / std::max(contentSize.y, 1.0f);
    const GizmoScreenPoint centerScreen =
        ProjectWorldToViewport(center, viewProjection, contentSize.x, contentSize.y);
    if (centerScreen.behind) {
        m_GizmoDragging = false;
        m_GizmoDragAxis = -1;
        return;
    }
    const ImVec2 centerPx(viewportPos.x + centerScreen.x, viewportPos.y + centerScreen.y);

    m_LastGizmoValid = true;
    m_LastGizmoCenterWorld = center;
    m_LastGizmoViewProjection = viewProjection;
    m_LastGizmoLength = gizmoLength;
    m_LastGizmoWorldPerPixel = worldPerPixel;
    m_LastGizmoCenter = centerPx;
    m_LastGizmoHandleCount = 3;
    for (int axis = 0; axis < 3; ++axis) {
        const Math::Vector3 tipWorld = center + GizmoAxisVector(axis) * gizmoLength;
        const GizmoScreenPoint tip = ProjectWorldToViewport(tipWorld, viewProjection,
                                                            contentSize.x, contentSize.y);
        m_LastGizmoTips[axis] = tip.behind
            ? ImVec2(0.0f, 0.0f)
            : ImVec2(viewportPos.x + tip.x, viewportPos.y + tip.y);
    }

    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos;
    const bool mouseInViewport =
        mouse.x >= viewportPos.x && mouse.x <= viewportPos.x + contentSize.x &&
        mouse.y >= viewportPos.y && mouse.y <= viewportPos.y + contentSize.y;
    // Raio de acerto da alça: grande no toque (dedo) e menor no desktop.
    const float hitRadius = (scale > 1.1f ? 30.0f : 18.0f) * scale;
    // Raio do ponteiro no mundo (para o arraste e o teste de acerto).
    const GizmoRay mouseRay = RayFromViewportPoint(
        mouse.x - viewportPos.x, mouse.y - viewportPos.y, viewProjection,
        contentSize.x, contentSize.y);

    const auto axisTipScreen = [&](int axis) {
        const Math::Vector3 tip = center + GizmoAxisVector(axis) * gizmoLength;
        return ProjectWorldToViewport(tip, viewProjection, contentSize.x, contentSize.y);
    };
    // Distância do ponteiro ao anel de rotação de um eixo, medida NO
    // MUNDO: o raio do ponteiro cruza o plano do anel e a distância é
    // |raio do ponto de cruzamento - raio do anel|. Anéis de lado (o
    // raio é quase paralelo ao plano) não são pegos — antes, a
    // distância era medida na tela e o anel de lado passava pelo mesmo
    // ponto que o anel de frente, então o empate era ganho pelo eixo
    // errado (agarrar o círculo visível girava o cubo em outro eixo).
    const auto ringDistanceWorld = [&](int axis) {
        const Math::Vector3 a = GizmoAxisVector(axis);
        float t = 0.0f;
        if (!IntersectRayPlane(mouseRay, center, a, t)) return 1e9f;
        const Math::Vector3 hit = mouseRay.origin + mouseRay.direction * t;
        return std::abs((hit - center).Length() - gizmoLength);
    };

    if (!m_GizmoDragging) {
        // Um widget ativo (botão da barra, campo do painel) ganhou o
        // clique: o gizmo não começa um arraste junto com ele.
        if (mouseInViewport && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
            !ImGui::IsAnyItemActive() &&
            !IsPointerOnJoystick(mouse, viewportPos, contentSize, scale)) {
            int bestAxis = -1;
            float bestDist = hitRadius;
            for (int axis = 0; axis < 3; ++axis) {
                float dist = 1e9f;
                if (m_3DTransformMode == 1) {
                    // Rotação: distância no mundo ao anel; o limiar é
                    // o raio de acerto convertido para metros.
                    dist = ringDistanceWorld(axis) / std::max(worldPerPixel, 1e-6f);
                } else {
                    const GizmoScreenPoint tip = axisTipScreen(axis);
                    if (!tip.behind) {
                        dist = DistancePointToSegment(
                            mouse.x - viewportPos.x, mouse.y - viewportPos.y,
                            centerScreen.x, centerScreen.y, tip.x, tip.y);
                        if (m_3DTransformMode == 2) {
                            // Escala: o quadradinho da ponta também vale.
                            const float dx = mouse.x - viewportPos.x - tip.x;
                            const float dy = mouse.y - viewportPos.y - tip.y;
                            dist = std::min(dist, std::sqrt(dx * dx + dy * dy));
                        }
                    }
                }
                if (dist < bestDist) {
                    bestDist = dist;
                    bestAxis = axis;
                }
            }
            if (bestAxis >= 0) {
                m_GizmoDragging = true;
                m_GizmoDragAxis = bestAxis;
                m_GizmoDragMode = m_3DTransformMode;
                m_GizmoDragStartMouse = mouse;
                m_GizmoDragStartPosition = Math::Vector3(selected->position[0],
                                                         selected->position[1],
                                                         selected->position[2]);
                m_GizmoDragStartRotation = Math::Vector3(selected->rotation[0],
                                                         selected->rotation[1],
                                                         selected->rotation[2]);
                m_GizmoDragStartScale = Math::Vector3(selected->scale[0],
                                                      selected->scale[1],
                                                      selected->scale[2]);
                m_GizmoDragStartCenterWorld = center;
                m_GizmoDragStartLength = gizmoLength;
                m_GizmoDragStartWorldPerPixel = worldPerPixel;
                m_GizmoDragParentRotation = GetSelectedNodeParentWorldRotation();
                m_GizmoDragParentWorldInverse = GetSelectedNodeParentWorldMatrix().Inversed();
                const Math::Vector3 axisVec = GizmoAxisVector(bestAxis);
                if (m_GizmoDragMode == 1) {
                    // Ângulo no plano do anel, no ponto onde o raio do
                    // ponteiro cruza o plano — não o ângulo do mouse
                    // ao redor do centro na tela (que invertia o giro
                    // e media o ângulo errado).
                    float t = 0.0f;
                    if (IntersectRayPlane(mouseRay, center, axisVec, t)) {
                        const Math::Vector3 hit = mouseRay.origin + mouseRay.direction * t;
                        m_GizmoDragStartAngle = RingAngle(hit, center, axisVec);
                    } else {
                        m_GizmoDragStartAngle = 0.0f;
                    }
                } else {
                    // Plano de arraste do eixo + posição do ponto
                    // agarrado ao longo do eixo, no início do arraste.
                    m_GizmoDragUsePlane = DragPlaneNormal(axisVec, forward, m_GizmoDragPlaneNormal);
                    if (m_GizmoDragUsePlane) {
                        float t = 0.0f;
                        m_GizmoDragStartAxisT = 0.0f;
                        if (IntersectRayPlane(mouseRay, center, m_GizmoDragPlaneNormal, t)) {
                            const Math::Vector3 hit = mouseRay.origin + mouseRay.direction * t;
                            m_GizmoDragStartAxisT = AxisParameter(hit, center, axisVec);
                        }
                    } else {
                        // Eixo apontando para a câmera: o plano
                        // degenera; o fallback é arrastar vertical na
                        // tela (para baixo = sentido positivo do eixo
                        // quando ele aponta para a câmera, igual ao
                        // caso em que a ponta aparece embaixo do centro).
                        m_GizmoDragFallbackSign =
                            Math::Vector3::Dot(axisVec, forward) < 0.0f ? 1.0f : -1.0f;
                    }
                }
            }
        }
        return;
    }

    // Arraste em andamento: soltar o botão termina; o transform do nó
    // sempre parte do estado inicial do arraste (sem acumular erro).
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        m_GizmoDragging = false;
        m_GizmoDragAxis = -1;
        return;
    }
    const int axis = m_GizmoDragAxis;
    const Math::Vector3 axisVec = GizmoAxisVector(axis);
    bool changed = false;
    if (m_GizmoDragMode == 0 || m_GizmoDragMode == 2) {
        // Mover / escalar: quantos metros o ponto agarrado andou ao
        // longo do eixo, medido no plano de arraste (a alça segue o
        // dedo; a projeção na tela errava por 1/sin do ângulo).
        float axisDelta = 0.0f;
        bool haveDelta = false;
        if (m_GizmoDragUsePlane) {
            float t = 0.0f;
            if (IntersectRayPlane(mouseRay, m_GizmoDragStartCenterWorld,
                                  m_GizmoDragPlaneNormal, t)) {
                const Math::Vector3 hit = mouseRay.origin + mouseRay.direction * t;
                axisDelta = AxisParameter(hit, m_GizmoDragStartCenterWorld, axisVec) -
                            m_GizmoDragStartAxisT;
                haveDelta = true;
            }
        } else {
            axisDelta = (mouse.y - m_GizmoDragStartMouse.y) *
                        m_GizmoDragStartWorldPerPixel *
                        m_GizmoDragFallbackSign;
            haveDelta = true;
        }
        if (haveDelta) {
            if (m_GizmoDragMode == 0) {
                const Math::Vector3 deltaWorld = axisVec * axisDelta;
                // Pai rotacionado E escalado: a inversa da matriz de
                // mundo do pai leva o delta para o espaço local.
                const Math::Vector3 localDelta =
                    m_GizmoDragParentWorldInverse.MultiplyDirection(deltaWorld);
                selected->position[0] = m_GizmoDragStartPosition.x + localDelta.x;
                selected->position[1] = m_GizmoDragStartPosition.y + localDelta.y;
                selected->position[2] = m_GizmoDragStartPosition.z + localDelta.z;
                changed = true;
            } else {
                const float factor = std::clamp(1.0f + axisDelta / m_GizmoDragStartLength, 0.05f, 20.0f);
                // Eixo local dominante (o pai pode estar rotacionado).
                const Math::Vector3 localDir =
                    m_GizmoDragParentRotation.Inversed() * axisVec;
                int localAxis = 0;
                float best = std::abs(localDir.x);
                if (std::abs(localDir.y) > best) { localAxis = 1; best = std::abs(localDir.y); }
                if (std::abs(localDir.z) > best) { localAxis = 2; }
                const float start = localAxis == 0 ? m_GizmoDragStartScale.x
                                  : localAxis == 1 ? m_GizmoDragStartScale.y
                                                   : m_GizmoDragStartScale.z;
                const float value = std::max(0.01f, start * factor);
                if (localAxis == 0) selected->scale[0] = value;
                else if (localAxis == 1) selected->scale[1] = value;
                else selected->scale[2] = value;
                changed = true;
            }
        }
    } else if (m_GizmoDragMode == 1) {
        // Rotacionar: ângulo do ponto onde o raio do ponteiro cruza o
        // plano do anel, medido no plano do anel. O anel gira junto
        // com o dedo, no sentido certo e no eixo certo.
        float t = 0.0f;
        if (IntersectRayPlane(mouseRay, m_GizmoDragStartCenterWorld, axisVec, t)) {
            const Math::Vector3 hit = mouseRay.origin + mouseRay.direction * t;
            const float angleNow = RingAngle(hit, m_GizmoDragStartCenterWorld, axisVec);
            float delta = angleNow - m_GizmoDragStartAngle;
            constexpr float kPi = 3.14159265358979323846f;
            while (delta > kPi) delta -= 2.0f * kPi;
            while (delta < -kPi) delta += 2.0f * kPi;
            const Math::Quaternion startLocal = Math::Quaternion::FromEuler(
                m_GizmoDragStartRotation.x * kDegToRad,
                m_GizmoDragStartRotation.y * kDegToRad,
                m_GizmoDragStartRotation.z * kDegToRad);
            const Math::Quaternion worldRotation = m_GizmoDragParentRotation * startLocal;
            const Math::Quaternion rotated =
                Math::Quaternion::FromAxisAngle(axisVec, delta) * worldRotation;
            const Math::Quaternion localRotation =
                m_GizmoDragParentRotation.Inversed() * rotated;
            const Math::Vector3 euler = EulerDegreesFromQuaternion(localRotation);
            selected->rotation[0] = euler.x;
            selected->rotation[1] = euler.y;
            selected->rotation[2] = euler.z;
            changed = true;
        }
        // Sem interseção (raio quase paralelo ao plano do anel): não
        // mexe — o ângulo anterior fica valendo até o raio voltar a
        // cruzar o plano.
    }
    if (changed) {
        SetModified(true);
        SyncSunNodeAfterTransform(selected, m_GizmoDragMode);
        // O desenho do gizmo usa o snapshot tirado no começo desta
        // função (antes do arraste mexer no nó): sem atualizar aqui, o
        // gizmo desenhava um frame atrás do objeto. Recalcula centro e
        // pontas já com a posição nova, no mesmo frame.
        const Math::Matrix4x4 newWorld = GetSelectedNodeWorldMatrix();
        const Math::Vector3 newCenter(newWorld(0, 3), newWorld(1, 3), newWorld(2, 3));
        const GizmoScreenPoint newScreen = ProjectWorldToViewport(
            newCenter, viewProjection, contentSize.x, contentSize.y);
        if (!newScreen.behind) {
            m_LastGizmoCenterWorld = newCenter;
            m_LastGizmoCenter = ImVec2(viewportPos.x + newScreen.x,
                                       viewportPos.y + newScreen.y);
            for (int a = 0; a < 3; ++a) {
                const Math::Vector3 tipWorld =
                    newCenter + GizmoAxisVector(a) * m_LastGizmoLength;
                const GizmoScreenPoint tip = ProjectWorldToViewport(
                    tipWorld, viewProjection, contentSize.x, contentSize.y);
                m_LastGizmoTips[a] = tip.behind
                    ? ImVec2(0.0f, 0.0f)
                    : ImVec2(viewportPos.x + tip.x, viewportPos.y + tip.y);
            }
        }
    }
}

// O gizmo mexeu no node do sol: a direção do sol no céu acompanha o
// que foi arrastado (posição ou rotação), a escala vira o tamanho do
// disco, e o node volta a concordar com o céu (posição na esfera de
// 10 m, rotação de frente para a cena, escala uniforme).
void EditorView::SyncSunNodeAfterTransform(
    const std::shared_ptr<Functions::SceneNode>& node, int transformMode) {
    if (!node || node->type != Functions::EditorTools::kSun3DType) return;
    auto skyNode = Functions::EditorTools::FindSky3DParent(node);
    if (!skyNode) return;
    if (transformMode == 0) {
        Functions::EditorTools::ApplySunNodePositionToSky(*node, *skyNode);
    } else if (transformMode == 1) {
        Functions::EditorTools::ApplySunNodeRotationToSky(*node, *skyNode);
    } else if (transformMode == 2) {
        Functions::EditorTools::ApplySunNodeScaleToSky(*node, *skyNode);
    }
    Functions::EditorTools::ApplySkyToSunNode(*node, *skyNode);
}

void EditorView::DrawTransformGizmo(ImDrawList* drawList, const ImVec2& viewportPos,
                                    const ImVec2& contentSize, float scale) {
    if (!drawList || !m_LastGizmoValid) return;
    const ImVec2 center = m_LastGizmoCenter;
    const float lineWidth = std::max(2.0f, 3.0f * scale);
    const float tipSize = 11.0f * scale;
    // Desenha primeiro o eixo mais longe da câmera, para o mais perto
    // ficar por cima.
    const Math::Vector3 forward = ComputeCameraForward();
    int order[3] = {0, 1, 2};
    std::sort(order, order + 3, [&](int a, int b) {
        return GizmoAxisVector(a).Dot(forward) < GizmoAxisVector(b).Dot(forward);
    });
    for (int oi = 0; oi < 3; ++oi) {
        const int axis = order[oi];
        const bool active = m_GizmoDragging && m_GizmoDragAxis == axis &&
                            m_GizmoDragMode == m_3DTransformMode;
        const ImU32 col = GizmoAxisColor(axis, active ? 255 : 230);
        const float width = active ? lineWidth * 1.8f : lineWidth;
        if (m_3DTransformMode == 1) {
            // Anel no plano perpendicular ao eixo.
            const Math::Vector3 a = GizmoAxisVector(axis);
            const Math::Vector3 ref = std::abs(a.y) < 0.9f ? Math::Vector3(0.0f, 1.0f, 0.0f)
                                                           : Math::Vector3(1.0f, 0.0f, 0.0f);
            const Math::Vector3 u = a.Cross(ref).Normalized();
            const Math::Vector3 v = a.Cross(u).Normalized();
            constexpr int kSegments = 48;
            constexpr float kTwoPi = 6.28318530717958647692f;
            ImVec2 prev{0.0f, 0.0f};
            bool havePrev = false;
            for (int i = 0; i <= kSegments; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kSegments) * kTwoPi;
                const Math::Vector3 p = m_LastGizmoCenterWorld +
                    (u * std::cos(t) + v * std::sin(t)) * m_LastGizmoLength;
                const GizmoScreenPoint sp = ProjectWorldToViewport(
                    p, m_LastGizmoViewProjection, contentSize.x, contentSize.y);
                if (sp.behind) {
                    havePrev = false;
                    continue;
                }
                const ImVec2 cur(viewportPos.x + sp.x, viewportPos.y + sp.y);
                if (havePrev) drawList->AddLine(prev, cur, col, width);
                prev = cur;
                havePrev = true;
            }
            continue;
        }
        const Math::Vector3 tipWorld = m_LastGizmoCenterWorld + GizmoAxisVector(axis) * m_LastGizmoLength;
        const GizmoScreenPoint tip = ProjectWorldToViewport(
            tipWorld, m_LastGizmoViewProjection, contentSize.x, contentSize.y);
        if (tip.behind) continue;
        const ImVec2 tipPx(viewportPos.x + tip.x, viewportPos.y + tip.y);
        drawList->AddLine(center, tipPx, col, width);
        const float dx = tipPx.x - center.x;
        const float dy = tipPx.y - center.y;
        const float length = std::sqrt(dx * dx + dy * dy);
        if (length < 1e-3f) continue;
        const float ux = dx / length;
        const float uy = dy / length;
        const float px = -uy;
        const float py = ux;
        if (m_3DTransformMode == 0) {
            // Seta na ponta (triângulo).
            const ImVec2 b1(tipPx.x - ux * tipSize + px * tipSize * 0.45f,
                            tipPx.y - uy * tipSize + py * tipSize * 0.45f);
            const ImVec2 b2(tipPx.x - ux * tipSize - px * tipSize * 0.45f,
                            tipPx.y - uy * tipSize - py * tipSize * 0.45f);
            drawList->AddTriangleFilled(tipPx, b1, b2, col);
        } else {
            // Escala: quadradinho na ponta.
            const float s = tipSize * 0.5f;
            drawList->AddRectFilled(ImVec2(tipPx.x - s, tipPx.y - s),
                                    ImVec2(tipPx.x + s, tipPx.y + s), col, 2.0f * scale);
        }
    }
    // Centro do gizmo: quadradinho branco.
    const float cs = 4.0f * scale;
    drawList->AddRectFilled(ImVec2(center.x - cs, center.y - cs),
                            ImVec2(center.x + cs, center.y + cs),
                            IM_COL32(255, 255, 255, 240), 2.0f * scale);
}

void EditorView::UpdateVirtualJoysticks(const ImVec2& viewportPos,
                                        const ImVec2& contentSize,
                                        float scale,
                                        bool enabled) {
    if (!enabled) {
        m_LeftStick = Math::Vector2(0.0f, 0.0f);
        m_RightStick = Math::Vector2(0.0f, 0.0f);
        m_LeftTouchId = -1;
        m_RightTouchId = -1;
        return;
    }

    if (m_JoystickOverride) {
        ApplyJoystickDeadzone(m_LeftStick);
        ApplyJoystickDeadzone(m_RightStick);
        return;
    }

    const float joystickOuterRadius = 65.0f * scale;
    const float joystickKnobRadius = 28.0f * scale;
    const float joystickMargin = 16.0f * scale;
    const float joystickCenterY = viewportPos.y + contentSize.y - joystickMargin - joystickOuterRadius;
    const ImVec2 leftJoystickCenter(viewportPos.x + joystickMargin + joystickOuterRadius, joystickCenterY);
    const ImVec2 rightJoystickCenter(viewportPos.x + contentSize.x - joystickMargin - joystickOuterRadius, joystickCenterY);

    Math::Vector2 leftValue(0.0f, 0.0f);
    Math::Vector2 rightValue(0.0f, 0.0f);
    bool leftSeen = false;
    bool rightSeen = false;

    // A finger only grabs a joystick when it STARTS on top of that joystick
    // (inside its ring plus a small margin). Touches that begin anywhere else
    // (toolbar buttons, side panels, the rest of the viewport) are ignored.
    // Once grabbed, the finger keeps controlling the joystick even if it slides
    // off the ring or out of the viewport, until it is lifted.
    const float grabRadius = joystickOuterRadius * 1.35f;
    auto insideStick = [&](const ImVec2& p, const ImVec2& c) {
        const float dx = p.x - c.x;
        const float dy = p.y - c.y;
        return dx * dx + dy * dy <= grabRadius * grabRadius;
    };

    // Remember which fingers were already down last frame, so a finger is
    // only allowed to grab a joystick on the first frame it appears.
    static std::vector<int> s_PrevTouchIds;
    std::vector<int> currentTouchIds;

    const size_t touchCount = Input::Input::GetTouchCount();
    for (size_t i = 0; i < touchCount; ++i) {
        const Input::TouchPoint& touch = Input::Input::GetTouch(i);
        if (touch.phase == Input::TouchPhase::Ended || touch.phase == Input::TouchPhase::Canceled) {
            continue;
        }
        const ImVec2 pointer(touch.position.x, touch.position.y);
        currentTouchIds.push_back(static_cast<int>(touch.id));
        const bool isNewTouch = touch.phase == Input::TouchPhase::Began ||
            std::find(s_PrevTouchIds.begin(), s_PrevTouchIds.end(), static_cast<int>(touch.id)) == s_PrevTouchIds.end();

        bool isLeft = (touch.id == m_LeftTouchId);
        bool isRight = (touch.id == m_RightTouchId);
        if (!isLeft && !isRight && isNewTouch) {
            if (m_LeftTouchId < 0 && insideStick(pointer, leftJoystickCenter)) {
                m_LeftTouchId = touch.id;
                isLeft = true;
            } else if (m_RightTouchId < 0 && insideStick(pointer, rightJoystickCenter)) {
                m_RightTouchId = touch.id;
                isRight = true;
            }
        }

        if (isLeft) {
            SetJoystickFromPointer(leftJoystickCenter, joystickOuterRadius, joystickKnobRadius,
                                   leftValue, pointer);
            leftSeen = true;
        } else if (isRight) {
            SetJoystickFromPointer(rightJoystickCenter, joystickOuterRadius, joystickKnobRadius,
                                   rightValue, pointer);
            rightSeen = true;
        }
    }
    s_PrevTouchIds = std::move(currentTouchIds);
    if (!leftSeen) m_LeftTouchId = -1;
    if (!rightSeen) m_RightTouchId = -1;

    // Desktop / single-pointer fallback. Same rule: the press must start on a
    // joystick, and the drag keeps working until the button is released.
    static int s_MouseStick = 0; // 0 = none, 1 = left, 2 = right
    if (touchCount == 0) {
        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 pointer = io.MousePos;
        if (!io.MouseDown[0]) {
            s_MouseStick = 0;
        } else if (s_MouseStick == 0 && io.MouseClicked[0]) {
            if (insideStick(pointer, leftJoystickCenter)) s_MouseStick = 1;
            else if (insideStick(pointer, rightJoystickCenter)) s_MouseStick = 2;
        }
        if (s_MouseStick == 1) {
            SetJoystickFromPointer(leftJoystickCenter, joystickOuterRadius, joystickKnobRadius,
                                   leftValue, pointer);
        } else if (s_MouseStick == 2) {
            SetJoystickFromPointer(rightJoystickCenter, joystickOuterRadius, joystickKnobRadius,
                                   rightValue, pointer);
        }
    } else {
        s_MouseStick = 0;
    }

    ApplyJoystickDeadzone(leftValue);
    ApplyJoystickDeadzone(rightValue);
    m_LeftStick = leftValue;
    m_RightStick = rightValue;
}

void EditorView::EnsureEditorMeshes() {
    // Textura do SVG da lâmpada (ícone 3D do Light3D no viewport).
    // Sem ela, a luz continua iluminando — só o ícone não aparece.
    if (!m_LightBulbTexture) {
        m_LightBulbTexture = LoadSvgTexture(
            "Functions/Editor/Tools/images nodes/3D/Light.svg");
    }
    if (m_EditorMeshesInitialized) {
        return;
    }
    m_GroundMesh = Geometry::Mesh3D::CreateCheckerboard(
        1600.0f, 1600.0f, 80, 80,
        Renderer::Color(0.20f, 0.31f, 0.16f, 1.0f),
        Renderer::Color(0.14f, 0.24f, 0.12f, 1.0f)
    );
    m_CubeMesh = Geometry::Mesh3D::CreateCube(1.0f);
    m_SphereMesh = Geometry::Mesh3D::CreateSphere(0.55f, 28, 18);
    m_CylinderMesh = Geometry::Mesh3D::CreateCylinder(0.45f, 1.2f, 28);
    m_ConeMesh = Geometry::Mesh3D::CreateCone(0.55f, 1.1f, 28);
    m_TorusMesh = Geometry::Mesh3D::CreateTorus(0.55f, 0.18f, 36, 18);
    m_ShadowDiscMesh = Geometry::Mesh3D::CreateDisc(1.0f, 28);
    m_EditorMeshesInitialized = true;
}

void EditorView::RenderEngineScene3D(int width, int height) {
    if (width <= 0 || height <= 0) return;

    const float sceneDelta = m_SceneDeltaAccumulator;
    m_SceneDeltaAccumulator = 0.0f;
#if SHARP_EDITOR_HAS_GPU_3D
    // Android GPUs work much faster with an internally scaled viewport while
    // the final framebuffer is stretched to the editor panel.
    // Resolucao dinamica: frame pesado (agua tela cheia) baixa a
    // resolucao interna em vez de travar em ~19 FPS.
    // Intervalo REAL entre renders da cena (nao o delta da UI, que
    // num celular de 120 Hz e ~8 ms mesmo com a GPU saturada e o
    // viewport a 12 FPS -- a escala dinamica nunca disparava).
    const float kMobileRenderScale = sceneDelta > 0.055f ? 0.50f
                                   : sceneDelta > 0.040f ? 0.55f
                                   : sceneDelta > 0.025f ? 0.62f : 0.72f;
    constexpr int kMobileMaxDimension = 720;
    const float dimensionScale = std::min(
        kMobileRenderScale,
        static_cast<float>(kMobileMaxDimension) /
            static_cast<float>(std::max(width, height))
    );
    width = std::max(1, static_cast<int>(width * dimensionScale));
    height = std::max(1, static_cast<int>(height * dimensionScale));
#endif

    EnsureEditorMeshes();

    // Camera anda pelo tempo real desde o ultimo render; o relogio
    // da cena (m_SkyTime) ja avancou no Update, em tempo real.
    UpdateCamera(sceneDelta);

    Renderer::SkySettings sky = m_Functions.GetSky3DSettings();
    sky.time = m_SkyTime;

#if SHARP_EDITOR_HAS_GPU_3D
    Renderer::GPURenderer3D* renderer = m_GPURenderer3D.get();
    if (!renderer) return;
    if (!renderer->Begin(width, height)) return;
#else
    if (!m_ViewportDepthBuffer ||
        m_ViewportDepthBuffer->GetWidth() != width ||
        m_ViewportDepthBuffer->GetHeight() != height) {
        m_ViewportDepthBuffer = std::make_shared<Renderer::DepthBuffer>(width, height);
    }
    if (!m_SoftwareRenderer3D) {
        m_SoftwareRenderer3D =
            std::make_unique<Renderer::SoftwareRenderer3D>(m_ViewportFramebuffer, m_ViewportDepthBuffer);
    }
    Renderer::SoftwareRenderer3D* renderer = m_SoftwareRenderer3D.get();
    if (!renderer) return;
#endif

    if (auto skyNode = m_Functions.GetSky3DNode(); skyNode && !skyNode->skyEnabled) {
        renderer->ClearSky();
    } else {
        renderer->SetSky(sky);
    }
#if SHARP_EDITOR_HAS_GPU_3D
    // Anima a rotacao lenta dos raios solares no ceu da GPU.
    renderer->SetTime(m_SkyTime);
#endif
    renderer->SetLightDirection(-sky.sunDirection);
    renderer->SetShadowStrength(sky.shadowStrength);
    // Cor da luz: base quente do sol tingida pela cor escolhida no nó
    // do sol (sky.sunColor vem do Sky3D). Sem sol visível, cai para a
    // cor do horizonte, como antes.
    Renderer::Color sunColor(sky.horizonColor.r, sky.horizonColor.g,
                             sky.horizonColor.b, 1.0f);
    if (const auto skyNode = m_Functions.GetSky3DNode()) {
        for (const auto& child : skyNode->children) {
            if (child && child->type == Functions::EditorTools::kSun3DType && child->visible) {
                sunColor = Renderer::Color(sky.sunColor.r,
                                           sky.sunColor.g * 0.92f,
                                           sky.sunColor.b * 0.78f, 1.0f);
                break;
            }
        }
    }
    const float sunIntensity = std::clamp(sky.sunIntensity / 5.0f, 0.0f, 2.0f);
    sunColor.r *= sunIntensity;
    sunColor.g *= sunIntensity;
    sunColor.b *= sunIntensity;
    renderer->SetLightColor(sunColor);
    renderer->SetAmbientIntensity(0.32f);
    renderer->SetDiffuseStrength(0.88f);
    renderer->SetSpecularStrength(0.35f);
    renderer->SetShininess(56.0f);
    renderer->SetToneMappingEnabled(true);
    renderer->SetExposure(1.0f);
    renderer->SetGammaCorrectionEnabled(true);
    renderer->SetGamma(2.2f);
    Renderer::FogSettings fog;
    fog.enabled = false;   // fog disabled for editor viewport
    fog.color = sky.horizonColor;
    fog.density = 0.0042f;
    fog.start = 30.0f;
    fog.end = 520.0f;
    renderer->SetFog(fog);

    const Math::Vector3 forward = ComputeCameraForward();
    Camera3D camera;
    camera.position = m_CameraPos;
    camera.target = m_CameraPos + forward;
    camera.up = Math::Vector3{0.0f, 1.0f, 0.0f};
    camera.aspectRatio = static_cast<float>(width) / static_cast<float>(std::max(height, 1));
    camera.fov = 1.04719755f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 1500.0f;

    renderer->Clear(Renderer::Color(0.07f, 0.09f, 0.12f, 1.0f));
    renderer->DrawSky(camera);

    Renderer::Color gridColor = sky.groundColor;
    const float gridLuminance =
        0.2126f * gridColor.r + 0.7152f * gridColor.g + 0.0722f * gridColor.b;
    if (!std::isfinite(gridLuminance) || !std::isfinite(gridColor.a) ||
        gridLuminance < 0.18f || gridLuminance > 0.82f || gridColor.a < 0.15f) {
        gridColor = Renderer::Color(0.36f, 0.43f, 0.52f, 0.55f);
    }
    if (m_Show3DGrid && !m_PlayerMode) {
        // Grade discreta: com alfa cheio ela atravessava a agua
        // transparente e parecia parte da cena.
        gridColor.a *= 0.35f;
        renderer->DrawGrid(camera, 1.0f, gridColor);
    }

    // Scene nodes authored in the project.
    auto root = m_Functions.GetRootNode();

    // ── Luzes Light3D (pré-passo) ─────────────────────────────
    // Coleta as luzes com o transform do mundo antes de desenhar
    // qualquer mesh, para a luz valer já neste quadro — nos dois
    // renderers. O mesmo passeio serve para o ícone/cone do editor.
    struct CollectedLight3D {
        std::shared_ptr<Functions::SceneNode> node;
        Math::Vector3 position{0.0f, 0.0f, 0.0f};
        Math::Vector3 direction{0.0f, -1.0f, 0.0f};
        Math::Vector3 scale{1.0f, 1.0f, 1.0f};
    };
    std::vector<CollectedLight3D> lightNodes;
    auto& pointLights = m_ScratchPointLights;
    pointLights.clear();
    if (root) {
        std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                           const Math::Matrix4x4&, const Math::Quaternion&)> collectLights;
        collectLights = [&](const std::shared_ptr<Functions::SceneNode>& node,
                            const Math::Matrix4x4& parentMatrix,
                            const Math::Quaternion& parentRotation) {
            if (!node || !node->visible) return;
            Math::Matrix4x4 worldMatrix = parentMatrix;
            Math::Quaternion worldRotation = parentRotation;
            if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
                node->type == Functions::EditorTools::kWater3DType ||
                node->type == "Light3D" || node->type == "Camera3D" ||
                node->type == Functions::EditorTools::kSun3DType) {
                const Math::Transform3D local(
                    Math::Vector3(node->position[0], node->position[1], node->position[2]),
                    Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                                node->rotation[1] * kDegToRad,
                                                node->rotation[2] * kDegToRad),
                    Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
                worldMatrix = parentMatrix * local.GetWorldMatrix();
                worldRotation = (parentRotation *
                    Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                                node->rotation[1] * kDegToRad,
                                                node->rotation[2] * kDegToRad)).Normalized();
            }
            if (node->type == "Light3D") {
                CollectedLight3D collected;
                collected.node = node;
                collected.position = worldMatrix.MultiplyPoint(Math::Vector3::Zero);
                collected.direction = (worldRotation * Math::Vector3(0.0f, -1.0f, 0.0f)).Normalized();
                collected.scale = Math::Vector3(
                    Math::Vector3(worldMatrix(0, 0), worldMatrix(1, 0), worldMatrix(2, 0)).Length(),
                    Math::Vector3(worldMatrix(0, 1), worldMatrix(1, 1), worldMatrix(2, 1)).Length(),
                    Math::Vector3(worldMatrix(0, 2), worldMatrix(1, 2), worldMatrix(2, 2)).Length());
                lightNodes.push_back(collected);
                Renderer::PointLight3D pointLight;
                pointLight.position = collected.position;
                pointLight.color = Math::Vector3(node->lightColor[0], node->lightColor[1],
                                                 node->lightColor[2]);
                pointLight.intensity = node->lightIntensity;
                pointLight.range = std::max(node->lightRange, 0.5f);
                pointLight.direction = collected.direction;
                pointLight.cosConeAngle = node->lightType == 1
                    ? std::cos(std::clamp(node->lightConeAngle, 5.0f, 90.0f) * kDegToRad)
                    : Renderer::kPointLightNoCone;
                pointLights.push_back(pointLight);
            }
            for (const auto& child : node->children) {
                collectLights(child, worldMatrix, worldRotation);
            }
        };
        for (const auto& child : root->children) {
            collectLights(child, Math::Matrix4x4::Identity(), Math::Quaternion::Identity());
        }
    }
    renderer->SetPointLights(pointLights);

    auto& shadowCasters = m_ScratchShadowCasters;
    shadowCasters.clear();
    if (root) {
        std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                           const Math::Matrix4x4&)> collectShadowCasters;
        collectShadowCasters = [&](const std::shared_ptr<Functions::SceneNode>& node,
                                   const Math::Matrix4x4& parentMatrix) {
            if (!node || !node->visible) return;
            Math::Matrix4x4 modelMatrix = parentMatrix;
            if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
                node->type == Functions::EditorTools::kWater3DType ||
                node->type == "Light3D") {
                const Math::Transform3D transform(
                    Math::Vector3(node->position[0], node->position[1], node->position[2]),
                    Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                                node->rotation[1] * kDegToRad,
                                                node->rotation[2] * kDegToRad),
                    Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
                modelMatrix = parentMatrix * transform.GetWorldMatrix();
            }

            const bool regionActive = IsNodeStreamingActive(node->id);
            if (node->type == "MeshInstance3D" && regionActive &&
                node->meshPartIndex != Functions::kMeshPartGroupOnly) {
                const Geometry::Mesh3D* mesh = &m_CubeMesh;
                if (!node->meshPath.empty()) {
                    const auto cached = m_MeshCache.find(node->meshPath);
                    if (cached != m_MeshCache.end() && cached->second) {
                        mesh = &cached->second->mesh;
                    }
                }

                Renderer::ShadowCaster3D caster;
                caster.mesh = mesh;
                caster.modelMatrix = modelMatrix;
                if (node->meshPartIndex >= 0 &&
                    node->meshPartIndex < static_cast<int>(mesh->parts.size())) {
                    const auto& part =
                        mesh->parts[static_cast<size_t>(node->meshPartIndex)];
                    caster.indexStart = part.indexStart;
                    caster.indexCount = part.indexCount;
                }
                shadowCasters.push_back(caster);
            }
            for (const auto& child : node->children) {
                collectShadowCasters(child, modelMatrix);
            }
        };
        for (const auto& child : root->children) {
            collectShadowCasters(child, Math::Matrix4x4::Identity());
        }
    }
    renderer->RenderShadowMaps(shadowCasters, camera);

    auto& waterNodes = m_ScratchWaterNodes;
    waterNodes.clear();
    // Nodes sem geometria propria (Node3D/Camera3D) ganham marcador
    // no editor para existirem de verdade na viewport; no Play/jogo
    // exportado nao aparecem (sao agrupamento/ponto de vista).
    auto& markerNodes = m_ScratchMarkerNodes;
    markerNodes.clear();
    if (root) {
        // Pre-coleta as aguas (plano do reflexo planar) antes de
        // desenhar: o passe espelhado precisa do Y da superficie.
        std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                           const Math::Matrix4x4&)> collectWaterNodes;
        collectWaterNodes = [&](const std::shared_ptr<Functions::SceneNode>& node,
                                const Math::Matrix4x4& parentMatrix) {
            if (!node || !node->visible) return;
            Math::Matrix4x4 modelMatrix = parentMatrix;
            if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
                node->type == Functions::EditorTools::kWater3DType ||
                node->type == "Light3D" || node->type == "Camera3D" ||
                node->type == "Animacao") {
                const Math::Transform3D nodeTransform(
                    Math::Vector3(node->position[0], node->position[1], node->position[2]),
                    Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                                node->rotation[1] * kDegToRad,
                                                node->rotation[2] * kDegToRad),
                    Math::Vector3(node->scale[0], node->scale[1], node->scale[2]));
                modelMatrix = parentMatrix * nodeTransform.GetWorldMatrix();
                if (node->type == Functions::EditorTools::kWater3DType) {
                    waterNodes.emplace_back(node, modelMatrix);
                }
            }
            for (const auto& child : node->children) {
                collectWaterNodes(child, modelMatrix);
            }
        };
        collectWaterNodes(root, Math::Matrix4x4::Identity());

        // O transform do pai compõe com o do filho: mover o nó raiz
        // de um modelo ("Objeto 3D") move o modelo inteiro, e cada
        // filho desenha a sua parte no lugar certo.
        std::function<void(const std::shared_ptr<Functions::SceneNode>&,
                           const Math::Matrix4x4&, const Camera3D&, bool)> drawSceneNode;
        drawSceneNode = [&](const std::shared_ptr<Functions::SceneNode>& node,
                            const Math::Matrix4x4& parentMatrix,
                            const Camera3D& drawCamera,
                            bool reflectionPass) {
            if (!node || !node->visible) return;
            Math::Matrix4x4 modelMatrix = parentMatrix;
            // Água e luz também compõem o transform do pai: mover o pai
            // move a água/luz junto, e a escala do node da água passa a
            // valer no tamanho desenhado (antes era ignorada).
            if (node->type == "MeshInstance3D" || node->type == "Node3D" ||
                node->type == Functions::EditorTools::kWater3DType ||
                node->type == "Light3D" || node->type == "Camera3D" ||
                node->type == "Animacao") {
                const Math::Transform3D nodeTransform(
                    Math::Vector3(node->position[0], node->position[1], node->position[2]),
                    // Inspector rotation is edited in degrees; the quaternion expects radians.
                    Math::Quaternion::FromEuler(node->rotation[0] * kDegToRad,
                                                node->rotation[1] * kDegToRad,
                                                node->rotation[2] * kDegToRad),
                    Math::Vector3(node->scale[0], node->scale[1], node->scale[2])
                );
                modelMatrix = parentMatrix * nodeTransform.GetWorldMatrix();
                if (!reflectionPass &&
                    (node->type == "Node3D" || node->type == "Camera3D" ||
                     node->type == "Animacao")) {
                    markerNodes.emplace_back(node, modelMatrix);
                }
                const bool regionActive = IsNodeStreamingActive(node->id);
                if (node->type == "MeshInstance3D" && regionActive &&
                    (node->meshPartIndex != Functions::kMeshPartGroupOnly ||
                     node->children.empty())) {
                    Renderer::Material3D nodeMaterial;
                    nodeMaterial.albedo = Renderer::Color(node->color[0], node->color[1],
                                                          node->color[2], node->color[3]);
                    nodeMaterial.roughness = 0.55f;
                    nodeMaterial.specular = 0.35f;

                    // ── Escolhe mesh: .obj do disco ou cubo padrão ──────────────
                    const Geometry::Mesh3D* meshToUse = &m_CubeMesh;
                    const Loaders::OBJResult* objResult = nullptr;
                    if (!node->meshPath.empty()) {
                        auto it = m_MeshCache.find(node->meshPath);
                        if (it != m_MeshCache.end()) {
                            objResult = it->second.get();
                            meshToUse = &objResult->mesh;
                            m_MeshLastUseFrame[node->meshPath] = m_EditorFrame;
                        }
                    }
                    // Parte do modelo (filho de um "Objeto 3D"): desenha
                    // só o trecho dela; o raiz (-1) desenha o mesh todo.
                    // Parte inválida (arquivo mudou depois de salvo)
                    // cai no mesh inteiro, para o modelo não sumir.
                    size_t drawStart = 0;
                    size_t drawCount = meshToUse->indices.size();
                    if (node->meshPartIndex >= 0 &&
                        node->meshPartIndex < static_cast<int>(meshToUse->parts.size())) {
                        const auto& part = meshToUse->parts[static_cast<size_t>(node->meshPartIndex)];
                        drawStart = part.indexStart;
                        drawCount = part.indexCount;
                    }
                    if (objResult && !objResult->materialRanges.empty()) {
                        const size_t drawEnd = drawStart + drawCount;
                        for (const auto& range : objResult->materialRanges) {
                            const size_t start = std::max(drawStart, range.indexStart);
                            const size_t end = std::min(
                                drawEnd, range.indexStart + range.indexCount);
                            if (start >= end) continue;
                            Renderer::Material3D material = nodeMaterial;
                            if (range.materialIndex >= 0 &&
                                range.materialIndex <
                                    static_cast<int>(objResult->materials.size())) {
                                material = CreateOBJRenderMaterial(
                                    objResult->materials[
                                        static_cast<size_t>(range.materialIndex)],
                                    nodeMaterial.albedo, nodeMaterial.specular);
                            }
                            renderer->DrawMeshPart(*meshToUse, modelMatrix, drawCamera,
                                                   material, start, end - start);
                        }
                    } else if (node->meshPartIndex >= 0 &&
                               node->meshPartIndex <
                                   static_cast<int>(meshToUse->parts.size())) {
                        renderer->DrawMeshPart(*meshToUse, modelMatrix, drawCamera, nodeMaterial,
                                               drawStart, drawCount);
                    } else {
                        renderer->DrawMesh(*meshToUse, modelMatrix, drawCamera, nodeMaterial);
                    }
                }
            }
            for (const auto& child : node->children) {
                drawSceneNode(child, modelMatrix, drawCamera, reflectionPass);
            }
        };
#if SHARP_EDITOR_HAS_GPU_3D
        // Reflexo planar: cena espelhada no plano da agua mais
        // proxima, textura pequena. So meshes (sem ceu/grade/
        // marcadores); o shader da agua distorce com as ondas.
        if (!waterNodes.empty()) {
            float planeY = waterNodes.front().second
                .MultiplyPoint(Math::Vector3::Zero).y;
            float bestDist = 1e30f;
            for (const auto& [water, waterMatrix] : waterNodes) {
        // Escala absurda (8000 x 331 com tamanho 20 x 20) virava um
        // oceano de 160 km: fragmento em tela cheia, horizonte
        // chapado e fisica sobre agua em todo lugar. Normaliza:
        // dobra a escala no tamanho (teto 600 m) e volta escala 1.
        if (std::abs(water->scale[0]) > 25.0f || std::abs(water->scale[2]) > 25.0f) {
            water->waterWidth = std::clamp(water->waterWidth * std::abs(water->scale[0]), 0.1f, 600.0f);
            water->waterLength = std::clamp(water->waterLength * std::abs(water->scale[2]), 0.1f, 600.0f);
            water->scale[0] = 1.0f;
            water->scale[2] = 1.0f;
        }
                const Math::Vector3 wp =
                    waterMatrix.MultiplyPoint(Math::Vector3::Zero);
                const float dx = wp.x - camera.position.x;
                const float dz = wp.z - camera.position.z;
                const float dist = dx * dx + dz * dz;
                if (dist < bestDist) { bestDist = dist; planeY = wp.y; }
            }
            Camera3D reflectionCamera;
            if (renderer->BeginPlanarReflection(planeY, camera,
                                                reflectionCamera,
                                                m_FrameDeltaTime)) {
                drawSceneNode(root, Math::Matrix4x4::Identity(),
                              reflectionCamera, true);
                renderer->EndPlanarReflection();
            }
        }
#endif
        drawSceneNode(root, Math::Matrix4x4::Identity(), camera, false);
    }
    // Impactos da física no Play viram ripple na água desenhada agora.
    DrainPendingRipples();
    for (const auto& [water, waterMatrix] : waterNodes) {
        // Tamanho efetivo: largura/comprimento do inspetor VEZES a
        // escala do node no mundo (antes a escala era ignorada — o
        // gizmo e os campos de escala não faziam nada na água — e a
        // posição do pai também era ignorada no desenho).
        const Math::Vector3 waterPos = waterMatrix.MultiplyPoint(Math::Vector3::Zero);
        const float worldScaleX = Math::Vector3(waterMatrix(0, 0), waterMatrix(1, 0),
                                                waterMatrix(2, 0)).Length();
        const float worldScaleZ = Math::Vector3(waterMatrix(0, 2), waterMatrix(1, 2),
                                                waterMatrix(2, 2)).Length();
        float effectiveWidth = water->waterWidth;
        float effectiveLength = water->waterLength;
        Functions::EditorTools::WaterEffectiveSize(water->waterWidth, water->waterLength,
                                                   worldScaleX, worldScaleZ,
                                                   effectiveWidth, effectiveLength);
        if (m_GPURenderer3D) {
            // Escala Y = profundidade do bloco (1.0 = 2 m).
            m_GPURenderer3D->SetWaterEffects(water->waterFxQuality, water->waterRays,
                                             water->waterCaustics);
            m_GPURenderer3D->SetWaterDepth(2.0f * std::max(Math::Vector3(
                waterMatrix(0, 1), waterMatrix(1, 1), waterMatrix(2, 1)).Length(), 0.05f));
        }
#if SHARP_EDITOR_HAS_GPU_3D
        renderer->DrawWater(
            waterPos, effectiveWidth, effectiveLength,
            Renderer::Color(water->waterShallowColor[0], water->waterShallowColor[1],
                            water->waterShallowColor[2], water->waterShallowColor[3]),
            // Antes a cor profunda era ignorada: passava o raso * 0.45,
            // entao a cor profunda escolhida no inspetor nao tinha efeito.
            Renderer::Color(water->waterDeepColor[0], water->waterDeepColor[1],
                            water->waterDeepColor[2], water->waterDeepColor[3]),
            water->waterWaveSpeed, water->waterWaveHeight,
            water->waterWaveScale, water->waterChoppiness,
            water->waterSpecularIntensity,
            Math::Vector3(water->waterFlow[0], water->waterFlow[1], water->waterFlow[2]),
            water->waterFoamIntensity, m_SkyTime, camera);
#else
        renderer->DrawWater(
            waterPos, effectiveWidth, effectiveLength,
            Renderer::Color(water->waterShallowColor[0], water->waterShallowColor[1],
                            water->waterShallowColor[2], water->waterShallowColor[3]),
            Renderer::Color(water->waterDeepColor[0], water->waterDeepColor[1],
                            water->waterDeepColor[2], water->waterDeepColor[3]),
            water->waterWaveSpeed, water->waterWaveHeight,
            water->waterWaveScale, water->waterChoppiness,
            water->waterSpecularIntensity,
            Math::Vector3(water->waterFlow[0], water->waterFlow[1], water->waterFlow[2]),
            water->waterFoamIntensity, m_SkyTime, camera);
#endif
    }

    // ── Marcadores Node3D/Camera3D (só no editor) ────────────────
    if (!IsPlaying() && !m_PlayerMode) {
        for (const auto& [marker, markerMatrix] : markerNodes) {
            const Math::Vector3 origin = markerMatrix.MultiplyPoint(Math::Vector3::Zero);
            const Math::Vector3 axisX = markerMatrix.MultiplyPoint(Math::Vector3(0.6f, 0.0f, 0.0f));
            const Math::Vector3 axisY = markerMatrix.MultiplyPoint(Math::Vector3(0.0f, 0.6f, 0.0f));
            const Math::Vector3 axisZ = markerMatrix.MultiplyPoint(Math::Vector3(0.0f, 0.0f, 0.6f));
            renderer->DrawLine3D(origin, axisX, camera, Renderer::Color(0.95f, 0.25f, 0.25f, 1.0f));
            renderer->DrawLine3D(origin, axisY, camera, Renderer::Color(0.25f, 0.9f, 0.35f, 1.0f));
            renderer->DrawLine3D(origin, axisZ, camera, Renderer::Color(0.3f, 0.5f, 1.0f, 1.0f));
            if (marker->type == "Animacao") {
                // Desenho do Animation.svg no viewport 3D: curva de
                // movimento prata, 3 keyframes em losango azul e
                // play prata embaixo (so editor).
                const Renderer::Color kfColor(0.15f, 0.39f, 0.92f, 1.0f);
                const Renderer::Color kfLight(0.37f, 0.65f, 0.98f, 1.0f);
                const Renderer::Color silver(0.92f, 0.94f, 0.97f, 1.0f);
                const auto mp = [&](float x, float y) {
                    return markerMatrix.MultiplyPoint(Math::Vector3(x, y, 0.0f));
                };
                const float curve[6][2] = {{-0.55f, 0.05f}, {-0.32f, 0.08f},
                                           {-0.14f, 0.34f}, {0.06f, 0.52f},
                                           {0.30f, 0.36f}, {0.55f, 0.42f}};
                for (int i = 0; i + 1 < 6; ++i)
                    renderer->DrawLine3D(mp(curve[i][0], curve[i][1]),
                                         mp(curve[i + 1][0], curve[i + 1][1]),
                                         camera, silver);
                const float diamonds[3][2] = {{-0.45f, 0.05f}, {0.06f, 0.52f},
                                              {0.42f, 0.40f}};
                for (int d = 0; d < 3; ++d) {
                    const float dx = diamonds[d][0];
                    const float dy = diamonds[d][1];
                    const float r = 0.18f;
                    const Renderer::Color col = d == 2 ? kfLight : kfColor;
                    renderer->DrawLine3D(mp(dx, dy + r), mp(dx + r, dy), camera, col);
                    renderer->DrawLine3D(mp(dx + r, dy), mp(dx, dy - r), camera, col);
                    renderer->DrawLine3D(mp(dx, dy - r), mp(dx - r, dy), camera, col);
                    renderer->DrawLine3D(mp(dx - r, dy), mp(dx, dy + r), camera, col);
                    renderer->DrawLine3D(mp(dx - r, dy), mp(dx + r, dy), camera, col);
                    renderer->DrawLine3D(mp(dx, dy - r), mp(dx, dy + r), camera, col);
                }
                renderer->DrawLine3D(mp(-0.18f, -0.12f), mp(-0.18f, -0.48f), camera, silver);
                renderer->DrawLine3D(mp(-0.18f, -0.48f), mp(0.22f, -0.30f), camera, silver);
                renderer->DrawLine3D(mp(0.22f, -0.30f), mp(-0.18f, -0.12f), camera, silver);
            }
            if (marker->type == "Camera3D") {
                // Corpo da camera + cone de visao (frente = -Z local).
                Renderer::Material3D camMaterial;
                camMaterial.albedo = Renderer::Color(0.85f, 0.88f, 0.95f, 1.0f);
                camMaterial.emissive = 0.35f;
                const Math::Matrix4x4 camBody = markerMatrix *
                    Math::Transform3D(Math::Vector3::Zero, Math::Quaternion::Identity(),
                                      Math::Vector3(0.45f, 0.32f, 0.6f)).GetWorldMatrix();
                renderer->DrawMesh(m_CubeMesh, camBody, camera, camMaterial);
                const Math::Vector3 apex = markerMatrix.MultiplyPoint(Math::Vector3(0.0f, 0.0f, -0.3f));
                const float coneDist = 2.2f;
                const float coneHalfW = 1.1f;
                const float coneHalfH = 0.65f;
                const Math::Vector3 corners[4] = {
                    markerMatrix.MultiplyPoint(Math::Vector3(-coneHalfW, -coneHalfH, -coneDist)),
                    markerMatrix.MultiplyPoint(Math::Vector3(coneHalfW, -coneHalfH, -coneDist)),
                    markerMatrix.MultiplyPoint(Math::Vector3(coneHalfW, coneHalfH, -coneDist)),
                    markerMatrix.MultiplyPoint(Math::Vector3(-coneHalfW, coneHalfH, -coneDist)),
                };
                const Renderer::Color coneColor(0.37f, 0.65f, 0.98f, 1.0f);
                for (int i = 0; i < 4; ++i) {
                    renderer->DrawLine3D(apex, corners[i], camera, coneColor);
                    renderer->DrawLine3D(corners[i], corners[(i + 1) % 4], camera, coneColor);
                }
            }
        }
    }

    // ── Visuais do Light3D (só no editor, não no Play) ───────────
    // A lâmpada aparece como a imagem dela em 3D (billboard com o SVG,
    // igual dos dois lados), com uma esferinha luminosa na ponta de
    // vidro; no spot, um cone translúcido mostra para onde a luz vai.
    // A luz em si já ilumina os meshes (SetPointLights, acima) — no
    // editor e no Play.
    if (!IsPlaying()) {
        for (const auto& light : lightNodes) {
            const auto& node = light.node;
            if (!node) continue;
            const float uniformScale = std::max(
                (light.scale.x + light.scale.y + light.scale.z) / 3.0f, 0.05f);
            const Renderer::Color lightColor(node->lightColor[0], node->lightColor[1],
                                             node->lightColor[2], 1.0f);
            if (m_LightBulbTexture && m_LightBulbTexture->IsValid()) {
                renderer->DrawBillboard(*m_LightBulbTexture, light.position,
                                        0.9f * uniformScale, camera);
            }
            // Bulbo luminoso na ponta da lâmpada.
            {
                Renderer::Material3D bulbMaterial;
                bulbMaterial.albedo = lightColor;
                bulbMaterial.emissive = 1.0f;
                bulbMaterial.roughness = 0.4f;
                bulbMaterial.specular = 0.0f;
                const float bulbRadius = 0.12f * uniformScale;
                const Math::Transform3D bulbTransform(
                    light.position, Math::Quaternion::Identity(),
                    Math::Vector3(bulbRadius / 0.55f, bulbRadius / 0.55f, bulbRadius / 0.55f));
                renderer->DrawMesh(m_SphereMesh, bulbTransform.GetWorldMatrix(), camera,
                                   bulbMaterial);
            }
            // Cone de luz do spot: ápice na lâmpada, base a `range`
            // metros na direção da luz, raio = tan(ângulo) * alcance.
            if (node->lightType == 1) {
                const float range = std::max(node->lightRange, 0.5f);
                const float coneRadius = std::tan(
                    std::clamp(node->lightConeAngle, 5.0f, 90.0f) * kDegToRad) * range;
                const Math::Vector3 coneY = light.direction * -1.0f;
                Math::Vector3 coneX = Math::Vector3::Cross(Math::Vector3::Up, coneY);
                if (coneX.LengthSquared() < 1e-6f) coneX = Math::Vector3(1.0f, 0.0f, 0.0f);
                coneX = coneX.Normalized();
                const Math::Vector3 coneZ = Math::Vector3::Cross(coneX, coneY).Normalized();
                const Math::Vector3 coneCenter = light.position + light.direction * (range * 0.5f);
                const float radiusScale = std::max(coneRadius / 0.55f, 0.01f);
                const float heightScale = std::max(range / 1.1f, 0.01f);
                Math::Matrix4x4 coneMatrix = Math::Matrix4x4::Identity();
                coneMatrix(0, 0) = coneX.x * radiusScale; coneMatrix(1, 0) = coneX.y * radiusScale; coneMatrix(2, 0) = coneX.z * radiusScale;
                coneMatrix(0, 1) = coneY.x * heightScale; coneMatrix(1, 1) = coneY.y * heightScale; coneMatrix(2, 1) = coneY.z * heightScale;
                coneMatrix(0, 2) = coneZ.x * radiusScale; coneMatrix(1, 2) = coneZ.y * radiusScale; coneMatrix(2, 2) = coneZ.z * radiusScale;
                coneMatrix(0, 3) = coneCenter.x; coneMatrix(1, 3) = coneCenter.y; coneMatrix(2, 3) = coneCenter.z;
                Renderer::Material3D coneMaterial;
                coneMaterial.albedo = Renderer::Color(lightColor.r, lightColor.g, lightColor.b, 0.10f);
                coneMaterial.emissive = 0.6f;
                coneMaterial.roughness = 1.0f;
                coneMaterial.specular = 0.0f;
                renderer->DrawMesh(m_ConeMesh, coneMatrix, camera, coneMaterial);
            }
        }
    }
    // Finalise GPU frame — unbinds FBO, restores ImGui GL state.
#if SHARP_EDITOR_HAS_GPU_3D
    renderer->End();
#else
    PresentViewportToTexture(width, height);
#endif
}

void EditorView::PresentViewportToTexture(int width, int height) {
    if (!m_ViewportTexture || !m_ViewportFramebuffer || width <= 0 || height <= 0) return;

    const uint8_t* srcData = m_ViewportFramebuffer->GetData();
    uint8_t* dstData = m_ViewportTexture->GetData();
    if (srcData && dstData) {
        const size_t frameBytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
        const size_t copyBytes = std::min(frameBytes, m_ViewportTexture->GetByteSize());
        std::memcpy(dstData, srcData, copyBytes);
    }

    // Push the CPU-rendered image to the GPU texture used by ImGui (glTexSubImage2D on Android)
    ImGuiSoftwareRenderer::UpdateTexture(m_ViewportTextureID, m_ViewportTexture);
}

void EditorView::UpdateAndRender(float deltaTime) {
    Update(deltaTime);

    // Fechar a prévia pedido fora do frame (botão Voltar do Android):
    // CloseMeshPreview mexe em texturas do ImGui, então só roda aqui,
    // dentro do frame.
    if (m_CloseMeshPreviewRequested) {
        m_CloseMeshPreviewRequested = false;
        CloseMeshPreview();
    }
    ProcessWorldStreaming();

    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    // Interface-size obedience: panel sizes the user dragged are stored in
    // absolute pixels, so rescale them whenever the configured scale
    // changes, otherwise hubs would keep the old size while everything
    // else grows/shrinks.
    static float s_LastEditorScale = 0.0f;
    if (s_LastEditorScale > 0.0f && std::abs(scale - s_LastEditorScale) > 0.001f) {
        float ratio = scale / s_LastEditorScale;
        if (m_LeftHubCustomWidth > 0.0f) m_LeftHubCustomWidth *= ratio;
        if (m_LeftHubCustomHeight > 0.0f) m_LeftHubCustomHeight *= ratio;
        if (m_RightHubCustomWidth > 0.0f) m_RightHubCustomWidth *= ratio;
        if (m_RightHubCustomHeight > 0.0f) m_RightHubCustomHeight *= ratio;
        if (m_BottomHubHeight > 0.0f) m_BottomHubHeight *= ratio;
        if (m_MobilePanelSize.x > 0.0f) m_MobilePanelSize.x *= ratio;
        if (m_MobilePanelSize.y > 0.0f) m_MobilePanelSize.y *= ratio;
    }
    s_LastEditorScale = scale;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus;

    // Sharp identity, brightened for night use: dark blue-black panels,
    // clear silver borders/separators and eye blue accents (not a white theme).
    // Pushed once here so top bar, hubs, viewport chrome, tabs and every
    // modal inherit it; local pushes only override accents.
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.043f, 0.055f, 0.075f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.075f, 0.090f, 0.122f, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.380f, 0.451f, 0.561f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.729f, 0.784f, 0.863f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.180f, 0.220f, 0.298f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.102f, 0.180f, 0.341f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.102f, 0.180f, 0.341f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.180f, 0.220f, 0.298f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.102f, 0.180f, 0.341f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.129f, 0.200f, 0.361f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.090f, 0.110f, 0.153f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.129f, 0.200f, 0.361f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabActive, ImVec4(0.102f, 0.180f, 0.341f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.380f, 0.451f, 0.561f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0.380f, 0.451f, 0.561f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ResizeGrip, ImVec4(0.145f, 0.388f, 0.922f, 0.35f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 16.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 6.0f * scale));

    if (m_PlayerMode) ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("SharpEngineEditorView", nullptr, windowFlags);

    if (m_PlayerMode) {
        // Exported game: only the game viewport, fullscreen. Force the
        // playing state every frame so nothing can leave the game
        // stopped on a static/default frame.
        if (!IsPlaying())
            m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
        RenderCentralViewport(ImVec2(0, 0), io.DisplaySize, scale);
        ImGui::End();
        ImGui::PopStyleVar(6);
        ImGui::PopStyleColor(28);
        return;
    }

    // 1. Render Top Bar: Hamburger, workspace buttons, and play controls.
    float topBarH = 0.0f;
    RenderTopBar(scale, topBarH);
    float sceneTabsH = 0.0f;
    RenderSceneTabs(scale, sceneTabsH);

    // 2. Compute non-touching layout for Left Hub, Right Hub, Central Viewport, and Bottom Bar
    // Margins ensure no elements touch the top bar or screen edges
    const bool mobileLayout = io.DisplaySize.x / scale < 720.0f;
    const float marginX = 8.0f * scale;
    const float marginY = 8.0f * scale;
    const float gap = 8.0f * scale;

    float availableTopY = 6.0f * scale + topBarH + sceneTabsH + marginY * 2.0f;
    float availableBottomY = io.DisplaySize.y - marginY;
    float contentH = std::max(60.0f * scale, availableBottomY - availableTopY);

    // Left and Right Hubs span between below Top Bar (plus margin) and above screen bottom (plus margin)
    // Compact side panels keep most of the width available to the scene.
    // Touch-friendly side panels: node tree 22% (min 180px), inspector 24% (min 200px, max 32%).
    float minHubW = 180.0f * scale;
    float minInspectorW = 200.0f * scale;
    float maxInspectorW = std::max(minInspectorW, io.DisplaySize.x * 0.32f);
    float maxHubW = std::max(minHubW, io.DisplaySize.x * 0.32f);
    float defaultHubW = std::min(std::max(io.DisplaySize.x * 0.22f, minHubW), maxHubW);
    float defaultInspectorW = std::min(std::max(io.DisplaySize.x * 0.24f, minInspectorW), maxInspectorW);
    float minHubH = 100.0f * scale;
    float maxHubH = contentH;

    float leftHubW = mobileLayout ? 0.0f
        : ((m_LeftHubCustomWidth > 0.0f) ? std::clamp(m_LeftHubCustomWidth, minHubW, maxHubW) : defaultHubW);
    float leftHubH = mobileLayout ? 0.0f
        : ((m_LeftHubCustomHeight > 0.0f) ? std::clamp(m_LeftHubCustomHeight, minHubH, maxHubH) : contentH);

    float rightHubW = mobileLayout ? 0.0f
        : ((m_RightHubCustomWidth > 0.0f) ? std::clamp(m_RightHubCustomWidth, minInspectorW, maxInspectorW)
                                          : defaultInspectorW);
    float rightHubH = mobileLayout ? 0.0f
        : ((m_RightHubCustomHeight > 0.0f) ? std::clamp(m_RightHubCustomHeight, minHubH, maxHubH) : contentH);

    // Left Hub: Pos (marginX, availableTopY) - fixed in place, expands to the right and down
    m_LeftHubPos = ImVec2(marginX, availableTopY);
    m_LeftHubSize = ImVec2(leftHubW, leftHubH);

    // Right Hub: Pos (io.DisplaySize.x - marginX - rightHubW, availableTopY) - right edge fixed in place, expands to the left and down
    m_RightHubPos = ImVec2(io.DisplaySize.x - marginX - rightHubW, availableTopY);
    m_RightHubSize = ImVec2(rightHubW, rightHubH);

    // Center area between Left Hub and Right Hub
    float centerStartX = mobileLayout ? marginX : m_LeftHubPos.x + m_LeftHubSize.x + gap;
    float centerEndX = mobileLayout ? io.DisplaySize.x - marginX : m_RightHubPos.x - gap;
    float centerW = std::max(1.0f, centerEndX - centerStartX);

    // Bottom Bar height: smaller than Top Bar (around 60% of top bar height)
    float bottomBarH = mobileLayout
        ? std::max(56.0f * scale, topBarH * 0.92f)
        : std::max(32.0f * scale, topBarH * 0.60f);

    // Check if bottom attached hub is open
    bool hasBottomHub = (m_ActiveBottomTab != BottomBarTab::None);
    float defaultBottomHubH = std::clamp(contentH * 0.35f, 90.0f * scale, 260.0f * scale);
    float minBottomHubH = 60.0f * scale;
    float maxBottomHubH = std::max(minBottomHubH, contentH - bottomBarH - 60.0f * scale);

    float activeBottomHubH = 0.0f;
    if (hasBottomHub) {
        if (m_BottomHubHeight <= 0.0f) {
            m_BottomHubHeight = defaultBottomHubH;
        }
        m_BottomHubHeight = std::clamp(m_BottomHubHeight, minBottomHubH, maxBottomHubH);
        activeBottomHubH = m_BottomHubHeight;
    }

    // Bottom Bar position: sits at the bottom of available content
    m_BottomBarPos = ImVec2(centerStartX, availableBottomY - bottomBarH);
    m_BottomBarSize = ImVec2(centerW, bottomBarH);

    // If bottom hub is open, it sits directly glued above the bottom bar
    if (hasBottomHub) {
        m_BottomHubPos = ImVec2(centerStartX, m_BottomBarPos.y - activeBottomHubH);
        m_BottomHubSize = ImVec2(centerW, activeBottomHubH);
    } else {
        m_BottomHubPos = ImVec2(centerStartX, m_BottomBarPos.y);
        m_BottomHubSize = ImVec2(centerW, 0.0f);
    }

    // Central Viewport: fills from availableTopY down to the top of the Bottom Hub (or Bottom Bar if closed)
    float viewportBottomY = hasBottomHub ? m_BottomHubPos.y - gap : m_BottomBarPos.y - gap;
    float viewportH = std::max(40.0f * scale, viewportBottomY - availableTopY);

    m_CentralViewportPos = ImVec2(centerStartX, availableTopY);
    m_CentralViewportSize = ImVec2(centerW, viewportH);

    // Render Left Hub, Central Viewport, Bottom Hub (if open), Bottom Bar, and Right Hub
    if (!mobileLayout) {
        RenderLeftHub(m_LeftHubPos, m_LeftHubSize, scale);
        RenderRightHub(m_RightHubPos, m_RightHubSize, scale);
    }
    RenderCentralViewport(m_CentralViewportPos, m_CentralViewportSize, scale);
    if (hasBottomHub) {
        RenderBottomHub(m_BottomHubPos, m_BottomHubSize, scale);
    }
    RenderBottomBar(m_BottomBarPos, m_BottomBarSize, scale);
    if (mobileLayout && m_MobilePanel != EditorMobilePanel::None) {
        RenderMobilePanel(scale, availableTopY, availableBottomY - bottomBarH);
    }

    // 3. Render Floating Hubs and Modals
    RenderHamburgerMenuModal(scale);
    RenderProjectHub(scale);
    RenderExportHub(scale);
    RenderRestartConfirmModal(scale);
    RenderExitConfirmModal(scale);
    RenderSelectMainSceneModal(scale);
    RenderSceneCreationHub(scale);
    RenderSceneTabActionsModal(scale);
    RenderSceneRenameModal(scale);
    RenderScriptCreationModal(scale);
    // Pré-visualização de modelo 3D: modal de nível superior, desenhado
    // por último (acima de todo o resto), junto com os outros modais —
    // e NÃO dentro do RenderBottomHub.
    if (m_ShowMeshPreview) {
        RenderMeshPreviewModal(scale);
    }

    ImGui::End();

    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor(28);
}

void EditorView::RenderMobilePanel(float scale, float top, float bottom) {
    const ImGuiIO& io = ImGui::GetIO();
    const float margin = 8.0f * scale;
    const float availableWidth = std::max(1.0f, io.DisplaySize.x - margin * 2.0f);
    const float availableHeight = std::max(1.0f, bottom - top);
    const float minWidth = std::min(240.0f * scale, availableWidth);
    const float minHeight = std::min(180.0f * scale, availableHeight);

    if (!m_MobilePanelLayoutInitialized) {
        m_MobilePanelSize = ImVec2(availableWidth * 0.78f, availableHeight * 0.60f);
        m_MobilePanelPos = ImVec2(
            margin + (availableWidth - m_MobilePanelSize.x) * 0.5f,
            top + (availableHeight - m_MobilePanelSize.y) * 0.5f);
        m_MobilePanelLayoutInitialized = true;
    }

    m_MobilePanelSize.x = std::clamp(m_MobilePanelSize.x, minWidth, availableWidth);
    m_MobilePanelSize.y = std::clamp(m_MobilePanelSize.y, minHeight, availableHeight);
    m_MobilePanelPos.x = std::clamp(m_MobilePanelPos.x, margin,
                                    margin + availableWidth - m_MobilePanelSize.x);
    m_MobilePanelPos.y = std::clamp(m_MobilePanelPos.y, top,
                                    top + availableHeight - m_MobilePanelSize.y);
    const ImVec2 panelPos = m_MobilePanelPos;
    const float panelWidth = m_MobilePanelSize.x;
    const float panelHeight = m_MobilePanelSize.y;

    ImGui::GetForegroundDrawList()->AddRectFilled(
        ImVec2(0.0f, top), ImVec2(io.DisplaySize.x, bottom), IM_COL32(0, 0, 0, 170));
    ImGui::SetNextWindowPos(panelPos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelWidth, panelHeight), ImGuiCond_Always);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));

    if (ImGui::Begin("##MobileEditorPanel", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const ImVec2 headerPos = ImGui::GetCursorScreenPos();
        const float headerHeight = std::max(34.0f * scale, ImGui::GetFrameHeight());
        const float closeWidth = 76.0f * scale;
        const float resizeHandleSize = std::min(30.0f * scale,
                                                std::min(panelWidth, panelHeight));
        const float dragWidth = std::max(
            1.0f, panelWidth - closeWidth - resizeHandleSize - 36.0f * scale);
        ImGui::SetCursorScreenPos(headerPos);
        ImGui::InvisibleButton("##MobilePanelDrag", ImVec2(dragWidth, headerHeight));
        if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
            m_MobilePanelPos.x += io.MouseDelta.x;
            m_MobilePanelPos.y += io.MouseDelta.y;
            m_MobilePanelPos.x = std::clamp(m_MobilePanelPos.x, margin,
                                            margin + availableWidth - panelWidth);
            m_MobilePanelPos.y = std::clamp(m_MobilePanelPos.y, top,
                                            top + availableHeight - panelHeight);
        }

        const ImVec2 resizeHandlePos(
            panelPos.x + panelWidth - closeWidth - 16.0f * scale - resizeHandleSize,
            headerPos.y);
        ImGui::SetCursorScreenPos(resizeHandlePos);
        ImGui::InvisibleButton("##MobilePanelResize", ImVec2(resizeHandleSize, headerHeight));
        if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
            m_MobilePanelSize.x = std::clamp(panelWidth + io.MouseDelta.x, minWidth, availableWidth);
            m_MobilePanelSize.y = std::clamp(panelHeight + io.MouseDelta.y, minHeight, availableHeight);
        }

        ImGui::SetCursorScreenPos(headerPos);
        const char* title = m_MobilePanel == EditorMobilePanel::Scene
            ? "Árvore da cena" : "Inspetor";
        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "%s", title);
        ImGui::SameLine();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), panelWidth - 92.0f * scale));
        if (ImGui::Button("Fechar", ImVec2(closeWidth, 0.0f))) {
            m_MobilePanel = EditorMobilePanel::None;
        }
        ImGui::Separator();

        const ImVec2 contentPos = ImGui::GetCursorScreenPos();
        const ImVec2 contentSize = ImGui::GetContentRegionAvail();
        const ImVec2 safeSize(std::max(1.0f, contentSize.x), std::max(1.0f, contentSize.y));
        if (m_MobilePanel == EditorMobilePanel::Scene) {
            RenderLeftHub(contentPos, safeSize, scale, false);
        } else if (m_MobilePanel == EditorMobilePanel::Inspector) {
            RenderRightHub(contentPos, safeSize, scale, false);
        }

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImVec2 grip(resizeHandlePos.x + resizeHandleSize * 0.5f,
                          resizeHandlePos.y + headerHeight * 0.5f);
        const ImU32 gripColor = IM_COL32(37, 99, 235, 220);
        drawList->AddLine(ImVec2(grip.x - 8.0f * scale, grip.y + 6.0f * scale),
                          ImVec2(grip.x + 8.0f * scale, grip.y - 6.0f * scale),
                          gripColor, 2.0f * scale);
        drawList->AddLine(ImVec2(grip.x - 8.0f * scale, grip.y + 1.0f * scale),
                          ImVec2(grip.x + 3.0f * scale, grip.y - 7.0f * scale),
                          gripColor, 2.0f * scale);
    }
    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::OpenSceneInEditor(const std::string& scenePath) {
    if (!m_Functions.LoadScene(scenePath)) return;

    m_ScrollToActiveScene = true;
    const auto root = m_Functions.GetRootNode();
    const bool is3D = root &&
        (root->type == Sharp::Functions::EditorTools::kCena3DType ||
         root->type == Sharp::Functions::EditorTools::kScene3DType);
    SetWorkspaceMode(is3D ? WorkspaceMode::Mode3D : WorkspaceMode::Mode2D);
}

void EditorView::RenderSceneTabs(float scale, float& outTabsH) {
    const float tabsH = std::max(40.0f * scale, ImGui::GetFrameHeight() * 1.6f);
    outTabsH = tabsH;
    const float tabsW = ImGui::GetContentRegionAvail().x;
    const auto scenes = m_Functions.GetAvailableScenes();
    const std::string currentScene = NormalizeScenePath(m_Functions.GetCurrentScenePath());

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.110f, 0.153f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::SetNextWindowContentSize(ImVec2(0.0f, 0.0f));
    if (ImGui::BeginChild("##SceneTabs", ImVec2(tabsW, tabsH), true,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        for (size_t i = 0; i < scenes.size(); ++i) {
            const std::string& scenePath = scenes[i];
            const size_t slash = scenePath.find_last_of('/');
            std::string label = slash == std::string::npos ? scenePath : scenePath.substr(slash + 1);
            if (label.size() > 5 && label.compare(label.size() - 5, 5, ".shcn") == 0) {
                label.resize(label.size() - 5);
            }
            if (scenePath == currentScene && (m_Functions.IsCurrentSceneUnsaved() || m_IsModified)) {
                label += " *";
            }

            ImGui::PushID(scenePath.c_str());
            const bool active = scenePath == currentScene;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
            }
            const float tabW = std::clamp(ImGui::CalcTextSize(label.c_str()).x + 28.0f * scale,
                                          92.0f * scale, 190.0f * scale);
            const bool clicked = ImGui::Button(
                label.c_str(), ImVec2(tabW, tabsH - 16.0f * scale));
            if (clicked && !active) {
                OpenSceneInEditor(scenePath);
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                m_SceneTabActionPath = scenePath;
                m_ShowSceneTabActionsModal = true;
                m_OpenSceneTabActionsModalRequested = true;
            }
            if (ImGui::IsItemHovered() &&
                ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                if (m_PressedSceneTabPath != scenePath) {
                    m_PressedSceneTabPath = scenePath;
                    m_SceneTabPressDuration = 0.0f;
                }
                m_SceneTabPressDuration += ImGui::GetIO().DeltaTime;
                if (m_SceneTabPressDuration >= 0.55f) {
                    m_SceneTabActionPath = scenePath;
                    m_ShowSceneTabActionsModal = true;
                    m_OpenSceneTabActionsModalRequested = true;
                    m_PressedSceneTabPath.clear();
                    m_SceneTabPressDuration = 0.0f;
                }
            } else if (m_PressedSceneTabPath == scenePath) {
                m_PressedSceneTabPath.clear();
                m_SceneTabPressDuration = 0.0f;
            }
            if (active && m_ScrollToActiveScene) {
                ImGui::SetScrollHereX();
                m_ScrollToActiveScene = false;
            }
            if (active) ImGui::PopStyleColor(2);
            ImGui::PopID();
            ImGui::SameLine(0.0f, 4.0f * scale);
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        if (ImGui::Button("+##CreateSceneTab", ImVec2(tabsH - 16.0f * scale, tabsH - 16.0f * scale))) {
            m_SceneCreateError.clear();
            m_ShowSceneCreationHub = true;
            m_OpenSceneCreationHubRequested = true;
        }
        ImGui::PopStyleColor(2);
        ImGui::SameLine();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
}

void EditorView::RenderSceneCreationHub(float scale) {
    constexpr const char* popupId = "Criar Cena";
    if (m_OpenSceneCreationHubRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenSceneCreationHubRequested = false;
    }

    if (!ImGui::BeginPopupModal(popupId, &m_ShowSceneCreationHub,
                                ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Nova cena");
    ImGui::Separator();
    ImGui::TextUnformatted("Nome da cena");
    ImGui::SetNextItemWidth(300.0f * scale);
    ImGui::InputText("##NewSceneName", m_NewSceneName, sizeof(m_NewSceneName));

    ImGui::TextUnformatted("Tipo");
    if (ImGui::RadioButton("2D", !m_NewSceneIs3D)) m_NewSceneIs3D = false;
    ImGui::SameLine();
    if (ImGui::RadioButton("3D", m_NewSceneIs3D)) m_NewSceneIs3D = true;

    if (!m_SceneCreateError.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s", m_SceneCreateError.c_str());
    }

    if (ImGui::Button("Criar", ImVec2(110.0f * scale, 0.0f))) {
        std::string name(m_NewSceneName);
        const size_t first = name.find_first_not_of(" \t\r\n");
        const size_t last = name.find_last_not_of(" \t\r\n");
        if (first == std::string::npos) {
            m_SceneCreateError = "Informe um nome para a cena.";
        } else {
            name = name.substr(first, last - first + 1);
            const bool invalidName = std::any_of(name.begin(), name.end(), [](unsigned char ch) {
                return ch < 32 || ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
                       ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|';
            });
            if (invalidName) {
                m_SceneCreateError = "Use apenas um nome de arquivo, sem barras ou caracteres inválidos.";
            } else {
                if (name.size() < 5 || name.compare(name.size() - 5, 5, ".shcn") != 0) {
                    name += ".shcn";
                }
                const std::string scenePath = "Scenes/" + name;
                const auto scenes = m_Functions.GetAvailableScenes();
                if (std::find(scenes.begin(), scenes.end(), scenePath) != scenes.end()) {
                    m_SceneCreateError = "Já existe uma cena com esse nome.";
                } else {
                    if (m_NewSceneIs3D) {
                        m_Functions.CreateNewScene3D(name);
                        SetWorkspaceMode(WorkspaceMode::Mode3D);
                    } else {
                        m_Functions.CreateNewScene2D(name);
                        SetWorkspaceMode(WorkspaceMode::Mode2D);
                    }
                    SetModified(true);
                    m_ScrollToActiveScene = true;
                    m_SceneCreateError.clear();
                    m_ShowSceneCreationHub = false;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancelar", ImVec2(110.0f * scale, 0.0f))) {
        m_ShowSceneCreationHub = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorView::RenderSceneTabActionsModal(float scale) {
    constexpr const char* popupId = "Ações da cena";
    if (m_OpenSceneTabActionsModalRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenSceneTabActionsModalRequested = false;
    }

    if (!ImGui::BeginPopupModal(popupId, &m_ShowSceneTabActionsModal,
                                ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    const size_t slash = m_SceneTabActionPath.find_last_of('/');
    const std::string sceneFile = slash == std::string::npos
        ? m_SceneTabActionPath : m_SceneTabActionPath.substr(slash + 1);
    ImGui::Text("Cena: %s", sceneFile.c_str());
    ImGui::TextUnformatted("O que deseja fazer?");
    ImGui::Separator();

    if (ImGui::Button("Renomear", ImVec2(130.0f * scale, 0.0f))) {
        std::string name = sceneFile;
        if (name.size() >= 5 && name.compare(name.size() - 5, 5, ".shcn") == 0) {
            name.resize(name.size() - 5);
        }
        std::strncpy(m_SceneRenameBuffer, name.c_str(), sizeof(m_SceneRenameBuffer) - 1);
        m_SceneRenameBuffer[sizeof(m_SceneRenameBuffer) - 1] = '\0';
        m_SceneActionError.clear();
        m_ShowSceneRenameModal = true;
        m_OpenSceneRenameModalRequested = true;
        m_ShowSceneTabActionsModal = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Excluir", ImVec2(110.0f * scale, 0.0f))) {
        std::string error;
        if (!m_Functions.DeleteScene(m_SceneTabActionPath, &error)) {
            m_SceneActionError = error;
        } else {
            const auto remainingScenes = m_Functions.GetAvailableScenes();
            if (m_Functions.GetCurrentScenePath().empty() && !remainingScenes.empty()) {
                OpenSceneInEditor(remainingScenes.front());
            }
            SetModified(true);
            m_SceneActionError.clear();
            m_SceneTabActionPath.clear();
            m_ShowSceneTabActionsModal = false;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancelar", ImVec2(110.0f * scale, 0.0f))) {
        m_SceneActionError.clear();
        m_SceneTabActionPath.clear();
        m_ShowSceneTabActionsModal = false;
        ImGui::CloseCurrentPopup();
    }

    if (!m_SceneActionError.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s",
                           m_SceneActionError.c_str());
    }
    ImGui::EndPopup();
}

void EditorView::RenderSceneRenameModal(float scale) {
    constexpr const char* popupId = "Renomear cena";
    if (m_OpenSceneRenameModalRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenSceneRenameModalRequested = false;
    }

    if (!ImGui::BeginPopupModal(popupId, &m_ShowSceneRenameModal,
                                ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    ImGui::TextUnformatted("Novo nome da cena");
    ImGui::SetNextItemWidth(300.0f * scale);
    ImGui::InputText("##SceneRename", m_SceneRenameBuffer, sizeof(m_SceneRenameBuffer));
    if (!m_SceneActionError.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s",
                           m_SceneActionError.c_str());
    }

    if (ImGui::Button("Confirmar", ImVec2(130.0f * scale, 0.0f))) {
        std::string name(m_SceneRenameBuffer);
        const size_t first = name.find_first_not_of(" \t\r\n");
        const size_t last = name.find_last_not_of(" \t\r\n");
        if (first == std::string::npos) {
            m_SceneActionError = "Informe um nome para a cena.";
        } else {
            name = name.substr(first, last - first + 1);
            std::string error;
            const bool renamingActiveScene =
                NormalizeScenePath(m_Functions.GetCurrentScenePath()) == m_SceneTabActionPath;
            if (!m_Functions.RenameScene(m_SceneTabActionPath, name, &error)) {
                m_SceneActionError = error;
            } else {
                m_ScrollToActiveScene = renamingActiveScene;
                SetModified(true);
                m_SceneActionError.clear();
                m_SceneTabActionPath.clear();
                m_ShowSceneRenameModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancelar", ImVec2(110.0f * scale, 0.0f))) {
        m_SceneActionError.clear();
        m_SceneTabActionPath.clear();
        m_ShowSceneRenameModal = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorView::RenderScriptCreationModal(float scale) {
    constexpr const char* popupId = "Adicionar script";
    if (m_OpenScriptCreationModalRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenScriptCreationModalRequested = false;
    }

    if (!ImGui::BeginPopupModal(popupId, &m_ShowScriptCreationModal,
                                ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Novo script");
    ImGui::Separator();
    ImGui::TextUnformatted("Nome do script");
    ImGui::SetNextItemWidth(300.0f * scale);
    ImGui::InputText("##NewScriptName", m_NewScriptName, sizeof(m_NewScriptName));
    ImGui::TextDisabled("O arquivo será criado em Scripts/ com a extensão .shscripts.");

    if (!m_ScriptCreateError.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s",
                           m_ScriptCreateError.c_str());
    }

    if (ImGui::Button("Confirmar", ImVec2(130.0f * scale, 0.0f))) {
        std::string name(m_NewScriptName);
        const size_t first = name.find_first_not_of(" \t\r\n");
        const size_t last = name.find_last_not_of(" \t\r\n");
        if (first == std::string::npos) {
            m_ScriptCreateError = "Informe um nome para o script.";
        } else {
            name = name.substr(first, last - first + 1);
            const bool invalidName = std::any_of(name.begin(), name.end(), [](unsigned char ch) {
                return ch <= 32 || ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
                       ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|';
            });
            if (invalidName || name == "." || name == ".." || name == ".shscripts") {
                m_ScriptCreateError = "Use um nome válido, sem barras ou caracteres inválidos.";
            } else {
                constexpr const char* extension = ".shscripts";
                const size_t extensionLength = std::strlen(extension);
                if (name.size() < extensionLength ||
                    name.compare(name.size() - extensionLength, extensionLength, extension) != 0) {
                    name += extension;
                }

                const std::string relativePath = "Scripts/" + name;
                std::string existingContent;
                if (m_Functions.LoadScriptFile(relativePath, existingContent)) {
                    m_ScriptCreateError = "Já existe um script com esse nome.";
                } else if (!m_Functions.CreateScriptFile(relativePath)) {
                    m_ScriptCreateError = "Não foi possível criar o arquivo de script.";
                } else {
                    m_CurrentEditingScript = relativePath;
                    if (!m_Functions.LoadScriptFile(m_CurrentEditingScript, m_ScriptBuffer)) {
                        m_ScriptCreateError = "O script foi criado, mas não foi possível abri-lo.";
                    } else {
                        auto root = m_Functions.GetRootNode();
                        auto target = root ? root->FindById(m_ScriptTargetNodeId) : nullptr;
                        if (target) target->scriptPath = relativePath;
                        m_ScriptEditorLoadedPath.clear();
                        SetWorkspaceMode(WorkspaceMode::Scripts);
                        SetModified(true);
                        m_ScriptCreateError.clear();
                        m_ShowScriptCreationModal = false;
                        ImGui::CloseCurrentPopup();
                    }
                }
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancelar", ImVec2(110.0f * scale, 0.0f))) {
        m_ShowScriptCreationModal = false;
        m_ScriptCreateError.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorView::RenderLeftHub(const ImVec2& pos, const ImVec2& size, float scale, bool allowResize) {
    ImGui::SetCursorScreenPos(pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.102f, 0.125f, 0.173f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));

    // inScene só é true quando há de fato uma cena aberta (path não vazio).
    // O modo padrão é Mode2D mas sem cena — sem essa checagem os 3 botões nunca apareceriam.
    const bool inScene = (m_WorkspaceMode == WorkspaceMode::Mode2D ||
                          m_WorkspaceMode == WorkspaceMode::Mode3D) &&
                         !m_Functions.GetCurrentScenePath().empty();

    if (ImGui::BeginChild("##LeftEditorHub", size, true, ImGuiWindowFlags_None)) {

        const float btnH = std::max(34.0f * scale, ImGui::GetFrameHeight() * 1.3f);
        const float btnW = size.x - 16.0f * scale;

        // \u2500\u2500 Helper: styled button \u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500
        const auto styledBtn = [&](const char* label, bool accent = false) -> bool {
            ImVec4 bg  = accent ? ImVec4(0.145f, 0.388f, 0.922f, 1.0f)
                                : ImVec4(0.129f, 0.153f, 0.200f, 1.0f);
            ImVec4 hov = ImVec4(0.145f, 0.388f, 0.922f, 1.0f);
            ImVec4 act = ImVec4(0.231f, 0.510f, 0.965f, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Button,        bg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hov);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  act);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
            bool clicked = ImGui::Button(label, ImVec2(btnW, btnH));
            ImGui::PopStyleColor(4);
            ImGui::Spacing();
            return clicked;
        };

        if (!inScene) {
            // \u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550
            //  ESTADO INICIAL \u2014 s\u00f3 os 3 bot\u00f5es
            // \u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550
            ImGui::Spacing();
            ImGui::Spacing();

            if (styledBtn("Cena 2D")) {
                m_Functions.CreateNewScene2D("Cena2D.shcn");
                SetWorkspaceMode(WorkspaceMode::Mode2D);
                SetModified(true);
            }

            if (styledBtn("Cena 3D")) {
                m_Functions.CreateNewScene3D("Cena3D.shcn");
                uint32_t nextId = m_Functions.GetNextNodeId();
                auto scene3DRoot = Sharp::Functions::EditorTools::CreateScene3DRoot(nextId);
                m_Functions.SetRootNode(scene3DRoot);
                SetWorkspaceMode(WorkspaceMode::Mode3D);
                SetModified(true);
            }

            if (styledBtn("Assistente AI")) {
                SetWorkspaceMode(WorkspaceMode::AIAssistant);
            }

        } else {
            // \u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550
            //  CENA ABERTA \u2014 nodes + Tools
            // \u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550\u2550

            // \u2500\u2500 Cabe\u00e7alho da cena \u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500
            {
                const std::string& scenePath = m_Functions.GetCurrentScenePath();
                std::string title = scenePath.empty()
                    ? (m_WorkspaceMode == WorkspaceMode::Mode3D ? "Cena 3D" : "Cena 2D")
                    : std::filesystem::path(NormalizeScenePath(scenePath)).stem().string();
                if (m_Functions.IsCurrentSceneUnsaved() || m_IsModified)
                    title += " *";
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "%s", title.c_str());
                ImGui::PopTextWrapPos();
            }

            ImGui::Separator();

            // \u2500\u2500 \u00c1rvore de nodes \u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500
            auto root = m_Functions.GetRootNode();
            ImGui::Spacing();
            if (root) {
                enum class SceneNodeAction {
                    None,
                    Delete,
                    Cut,
                    Paste,
                    AddScript,
                    Duplicate
                };
                SceneNodeAction pendingAction = SceneNodeAction::None;
                uint32_t pendingActionNodeId = 0;
                const uint32_t selectedId = m_Functions.GetSelectedNodeId();
                const std::string searchText = m_SceneNodeSearchBuffer;
                const auto containsSearch = [&](const std::string& value) {
                    if (searchText.empty()) return true;
                    return std::search(value.begin(), value.end(),
                        searchText.begin(), searchText.end(),
                        [](unsigned char a, unsigned char b) {
                            return std::tolower(a) == std::tolower(b);
                        }) != value.end();
                };
                std::function<bool(const std::shared_ptr<Functions::SceneNode>&)> hasSearchMatch;
                hasSearchMatch = [&](const std::shared_ptr<Functions::SceneNode>& node) {
                    if (!node) return false;
                    if (containsSearch(node->name)) return true;
                    return std::any_of(node->children.begin(), node->children.end(), hasSearchMatch);
                };
                std::function<void(const std::shared_ptr<Functions::SceneNode>&)> drawNode;
                // Altura da linha: no celular o dedo precisa de ~48dp. A
                // linha antiga tinha 48*scale px físicos — no celular do
                // Theo (1080x2400, scale 1.5) só ~4,2 mm, metade do
                // recomendado, e os ícones ficavam grudados. No toque a
                // linha mínima dobra (96*scale = ~144 px, ~8,4 mm no
                // celular dele) e o ícone cresce; no desktop nada muda.
                // `scale > 1.1f` é o mesmo limite que o modo touch do
                // renderer usa (ImGuiSoftwareRenderer::SetScaleFactor).
                const bool touchLayout = scale > 1.1f;
                const float nodeRowMinHeight = (touchLayout ? 96.0f : 48.0f) * scale;
                const float nodeRowHeight = std::max(nodeRowMinHeight, ImGui::GetFontSize() + 24.0f * scale);
                m_LastSceneTreeRowHeight = nodeRowHeight;
                const float nodeFramePaddingY = std::max(
                    12.0f * scale, (nodeRowHeight - ImGui::GetFontSize()) * 0.5f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                                    ImVec2(8.0f * scale, nodeFramePaddingY));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                                    ImVec2((touchLayout ? 6.0f : 4.0f) * scale,
                                           (touchLayout ? 6.0f : 2.0f) * scale));
                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.102f, 0.180f, 0.341f, 0.72f));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.129f, 0.200f, 0.361f, 0.82f));
                ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.145f, 0.388f, 0.922f, 0.95f));
                drawNode = [&](const std::shared_ptr<Functions::SceneNode>& node) {
                    if (!node) return;
                    if (!hasSearchMatch(node)) return;

                    ImGui::PushID(node.get());
                    const bool hasVisibleChildren = std::any_of(
                        node->children.begin(), node->children.end(), hasSearchMatch);
                    if (m_ExpandSceneNodesRequested) {
                        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
                    } else if (m_CollapseSceneNodesRequested) {
                        ImGui::SetNextItemOpen(false, ImGuiCond_Always);
                    } else if (!searchText.empty() && hasVisibleChildren) {
                        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
                    }
                    ImGuiTreeNodeFlags flags =
                        ImGuiTreeNodeFlags_SpanAvailWidth |
                        ImGuiTreeNodeFlags_OpenOnArrow |
                        (searchText.empty() ? ImGuiTreeNodeFlags_DefaultOpen : 0);
                    if (node->children.empty() || !hasVisibleChildren)
                        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
                    if (node->id == selectedId)
                        flags |= ImGuiTreeNodeFlags_Selected;

                    const bool opened = ImGui::TreeNodeEx("##SceneNodeRow", flags);
                    const ImVec2 rowMin = ImGui::GetItemRectMin();
                    const ImVec2 rowMax = ImGui::GetItemRectMax();
                    const float rowCenter = (rowMin.y + rowMax.y) * 0.5f;
                    const ImVec2 cursorAfterTree = ImGui::GetCursorScreenPos();
                    const float treeLabelX = rowMin.x + ImGui::GetTreeNodeToLabelSpacing();
                    const bool rowClicked = ImGui::IsItemClicked();
                    const bool rowHovered = ImGui::IsItemHovered();
                    if (rowClicked)
                        m_Functions.SelectNode(node->id);
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                        m_Functions.SelectNode(node->id);
                        m_SceneNodeActionsNodeId = node->id;
                        m_OpenSceneNodeActionsPopupRequested = true;
                    }
                    ImGui::SetItemTooltip("Toque para selecionar; segure para abrir as opções.");

                    if (rowHovered &&
                        ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                        !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                        if (m_PressedSceneNodeId != node->id) {
                            m_PressedSceneNodeId = node->id;
                            m_SceneNodePressDuration = 0.0f;
                        }
                        m_SceneNodePressDuration += ImGui::GetIO().DeltaTime;
                        if (m_SceneNodePressDuration >= 0.45f) {
                            m_Functions.SelectNode(node->id);
                            m_SceneNodeActionsNodeId = node->id;
                            m_OpenSceneNodeActionsPopupRequested = true;
                            m_PressedSceneNodeId = 0;
                            m_SceneNodePressDuration = 0.0f;
                        }
                    } else if (m_PressedSceneNodeId == node->id) {
                        m_PressedSceneNodeId = 0;
                        m_SceneNodePressDuration = 0.0f;
                    }

                    ImGui::SetCursorScreenPos(cursorAfterTree);
                    // Icone contido na linha: menor que a altura da
                    // linha (com folga), para nao invadir o node de
                    // cima/baixo. A linha de toque continua alta.
                    const float rowHeight = rowMax.y - rowMin.y;
                    // Icone vetorial (primitivas ImGui) com 64% da
                    // altura da linha: preenche a caixa sempre, sem
                    // depender de textura PNG/SVG (que virava um
                    // pontinho no celular).
                    const float iconSize = rowHeight * 0.64f;
                    const ImVec2 iconMin(treeLabelX + 6.0f * scale,
                                         rowCenter - iconSize * 0.5f);
                    {
                        ImDrawList* iconDrawList = ImGui::GetWindowDrawList();
                        iconDrawList->PushClipRect(rowMin, rowMax, true);
                        DrawNodeTypeIcon(iconDrawList, node->type, iconMin, iconSize);
                        iconDrawList->PopClipRect();
                    }
                    ImGui::SetCursorScreenPos(cursorAfterTree);
                    const ImVec2 textPos(iconMin.x + iconSize + 10.0f * scale,
                                         rowCenter - ImGui::GetFontSize() * 0.5f);
                    ImDrawList* rowDrawList = ImGui::GetWindowDrawList();
                    rowDrawList->PushClipRect(rowMin, rowMax, true);
                    rowDrawList->AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), node->name.c_str());
                    if (!node->scriptPath.empty()) {
                        // Simbolo de script logo depois do nome, sem
                        // passar da borda direita da linha.
                        const float badgeSize = rowHeight * 0.52f;
                        const float nameWidth = ImGui::CalcTextSize(node->name.c_str()).x;
                        const float badgeX = std::min(
                            textPos.x + nameWidth + 8.0f * scale,
                            rowMax.x - badgeSize - 6.0f * scale);
                        DrawScriptBadge(rowDrawList,
                                        ImVec2(badgeX, rowCenter - badgeSize * 0.5f),
                                        badgeSize);
                    }
                    if (node->id == selectedId) {
                        rowDrawList->AddRectFilled(
                            ImVec2(rowMin.x + 1.0f * scale, rowMin.y + 4.0f * scale),
                            ImVec2(rowMin.x + 4.0f * scale, rowMax.y - 4.0f * scale),
                            IM_COL32(96, 165, 250, 245), 2.0f * scale);
                    }
                    rowDrawList->PopClipRect();

                    if (opened && hasVisibleChildren) {
                        for (const auto& child : node->children)
                            drawNode(child);
                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                };
                drawNode(root);
                m_ExpandSceneNodesRequested = false;
                m_CollapseSceneNodesRequested = false;
                // Os estilos da árvore (FramePadding grande no toque,
                // para a linha ter ~48dp) valem SÓ para a árvore: se
                // ficarem ativos, os botões dos modais abaixo herdam o
                // padding gigante e o texto sai cortado na borda de
                // baixo do botão (era o bug do modal "Opções do Nó").
                // Ordem LIFO: as cores foram empilhadas por último.
                ImGui::PopStyleColor(3);
                ImGui::PopStyleVar(3);
                if (m_OpenSceneNodeActionsPopupRequested) {
                    ImGui::OpenPopup("SceneNodeActionsPopup");
                    m_OpenSceneNodeActionsPopupRequested = false;
                }
                const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
                // Altura com folga para caber no celular em paisagem
                // sem precisar rolar (92% da tela).
                ImGui::SetNextWindowSize(
                    ImVec2(std::min(440.0f * scale, displaySize.x * 0.92f),
                           std::min(620.0f * scale, displaySize.y * 0.92f)),
                    ImGuiCond_Appearing);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                                    ImVec2(8.0f * scale, 6.0f * scale));
                const bool nodeActionsOpen = ImGui::BeginPopupModal("SceneNodeActionsPopup", nullptr,
                                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                               ImGuiWindowFlags_NoSavedSettings);
                m_SceneNodeActionsPopupOpen = nodeActionsOpen;
                if (nodeActionsOpen) {
                    const auto actionNode = root->FindById(m_SceneNodeActionsNodeId);
                    if (!actionNode) {
                        ImGui::CloseCurrentPopup();
                    } else {
                        if (ImGui::IsWindowAppearing()) {
                            std::strncpy(m_SceneNodeRenameBuffer, actionNode->name.c_str(),
                                         sizeof(m_SceneNodeRenameBuffer) - 1);
                            m_SceneNodeRenameBuffer[sizeof(m_SceneNodeRenameBuffer) - 1] = '\0';
                            m_SceneNodeRenameError.clear();
                        }

                        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Opções do Nó");
                        ImGui::SameLine(std::max(
                            ImGui::GetCursorPosX(),
                            ImGui::GetWindowContentRegionMax().x - 42.0f * scale));
                        if (ImGui::Button("X", ImVec2(36.0f * scale, 32.0f * scale)))
                            ImGui::CloseCurrentPopup();
                        ImGui::Spacing();
                        {
                            const float actIconSize = 48.0f * scale;
                            const ImVec2 actIconPos = ImGui::GetCursorScreenPos();
                            ImGui::Dummy(ImVec2(actIconSize, actIconSize));
                            DrawNodeTypeIcon(ImGui::GetWindowDrawList(),
                                             actionNode->type, actIconPos, actIconSize);
                            ImGui::SameLine();
                        }
                        ImGui::BeginGroup();
                        ImGui::PushTextWrapPos(0.0f);
                        ImGui::TextColored(ImVec4(0.922f, 0.941f, 0.973f, 1.0f), "%s",
                                           actionNode->name.c_str());
                        ImGui::PopTextWrapPos();
                        if (actionNode->name != actionNode->type) {
                            const std::string typeLabel = GetFriendlyNodeTypeName(actionNode->type);
                            ImGui::TextDisabled("%s", typeLabel.c_str());
                        }
                        ImGui::EndGroup();
                        ImGui::Separator();

                        if (ImGui::Button("Adicionar Filho", ImVec2(-1.0f, 42.0f * scale))) {
                            m_AddChildParentId = actionNode->id;
                            m_OpenAddChildPopupRequested = true;
                            ImGui::CloseCurrentPopup();
                        }
                        if (actionNode->scriptPath.empty()) {
                            if (ImGui::Button("Adicionar script", ImVec2(-1.0f, 42.0f * scale))) {
                                pendingAction = SceneNodeAction::AddScript;
                                pendingActionNodeId = actionNode->id;
                                ImGui::CloseCurrentPopup();
                            }
                        } else {
                            ImGui::TextDisabled("%s", actionNode->scriptPath.c_str());
                            if (ImGui::Button("Abrir script", ImVec2(-1.0f, 42.0f * scale))) {
                                std::string content;
                                if (m_Functions.LoadScriptFile(actionNode->scriptPath, content)) {
                                    m_CurrentEditingScript = actionNode->scriptPath;
                                    m_ScriptBuffer = content;
                                    m_ScriptEditorLoadedPath.clear();
                                    SetWorkspaceMode(WorkspaceMode::Scripts);
                                } else {
                                    pendingAction = SceneNodeAction::AddScript;
                                    pendingActionNodeId = actionNode->id;
                                }
                                ImGui::CloseCurrentPopup();
                            }
                        }

                        ImGui::Spacing();
                        ImGui::TextUnformatted("Renomear nó");
                        ImGui::SetNextItemWidth(-1.0f);
                        ImGui::InputText("##SceneNodeRename", m_SceneNodeRenameBuffer,
                                         sizeof(m_SceneNodeRenameBuffer));
                        if (ImGui::Button("Renomear", ImVec2(-1.0f, 38.0f * scale))) {
                            const std::string newName(m_SceneNodeRenameBuffer);
                            bool renamed = false;
                            if (newName.empty()) {
                                m_SceneNodeRenameError = "O nome do nó não pode ficar vazio.";
                            } else if (actionNode == root) {
                                renamed = m_Functions.RenameScene(
                                    m_Functions.GetCurrentScenePath(), newName,
                                    &m_SceneNodeRenameError);
                            } else {
                                renamed = m_Functions.RenameNode(actionNode->id, newName);
                                if (!renamed)
                                    m_SceneNodeRenameError = "Não foi possível renomear este nó.";
                            }
                            if (renamed) {
                                SetModified(true);
                                m_SceneNodeRenameError.clear();
                                m_ScrollToActiveScene = true;
                                ImGui::CloseCurrentPopup();
                            }
                        }
                        if (!m_SceneNodeRenameError.empty()) {
                            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s",
                                               m_SceneNodeRenameError.c_str());
                        }

                        const auto queueAction = [&](SceneNodeAction action) {
                            pendingAction = action;
                            pendingActionNodeId = actionNode->id;
                            ImGui::CloseCurrentPopup();
                        };
                        ImGui::Spacing();
                        ImGui::BeginDisabled(actionNode == root);
                        if (ImGui::Button("Duplicar", ImVec2(-1.0f, 38.0f * scale)))
                            queueAction(SceneNodeAction::Duplicate);
                        if (ImGui::Button("Cortar", ImVec2(-1.0f, 38.0f * scale)))
                            queueAction(SceneNodeAction::Cut);
                        ImGui::EndDisabled();
                        ImGui::BeginDisabled(!m_CutSceneNode);
                        if (ImGui::Button("Colar", ImVec2(-1.0f, 38.0f * scale)))
                            queueAction(SceneNodeAction::Paste);
                        ImGui::EndDisabled();
                        ImGui::BeginDisabled(actionNode == root);
                        if (ImGui::Button("Excluir", ImVec2(-1.0f, 38.0f * scale)))
                            queueAction(SceneNodeAction::Delete);
                        ImGui::EndDisabled();

                        ImGui::Spacing();
                        if (ImGui::Button("Fechar", ImVec2(-1.0f, 38.0f * scale)))
                            ImGui::CloseCurrentPopup();
                        // Rolagem necessária neste frame (0 = o conteúdo
                        // cabe inteiro no modal, sem cortar nenhum rótulo).
                        m_LastSceneNodeActionsScrollMaxY = ImGui::GetScrollMaxY();
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopStyleVar(3);
                if (m_OpenAddChildPopupRequested) {
                    ImGui::OpenPopup("AddChildNodePopup");
                    m_OpenAddChildPopupRequested = false;
                }
                const float popupWidth = std::min(440.0f * scale, displaySize.x * 0.92f);
                const float popupHeight = std::min(660.0f * scale, displaySize.y * 0.84f);
                ImGui::SetNextWindowSize(ImVec2(popupWidth, popupHeight), ImGuiCond_Appearing);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                                    ImVec2(12.0f * scale, 9.0f * scale));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                                    ImVec2(8.0f * scale, 8.0f * scale));
                if (ImGui::BeginPopupModal("AddChildNodePopup", nullptr,
                                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                               ImGuiWindowFlags_NoSavedSettings)) {
                    const auto parentNode = root->FindById(m_AddChildParentId);
                    ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Novo Nó");
                    ImGui::SameLine(std::max(
                        ImGui::GetCursorPosX(),
                        ImGui::GetWindowContentRegionMax().x - 42.0f * scale));
                    if (ImGui::Button("X", ImVec2(36.0f * scale, 32.0f * scale)))
                        ImGui::CloseCurrentPopup();
                    if (parentNode) {
                        ImGui::TextDisabled("Será inserido em:");
                        ImGui::PushTextWrapPos(0.0f);
                        ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "%s",
                                           parentNode->name.c_str());
                        ImGui::PopTextWrapPos();
                        if (parentNode->name != parentNode->type) {
                            const std::string typeLabel =
                                GetFriendlyNodeTypeName(parentNode->type);
                            ImGui::TextDisabled("Tipo: %s", typeLabel.c_str());
                        }
                    } else {
                        ImGui::TextDisabled("Escolha o tipo de nó para adicionar à cena.");
                    }
                    ImGui::Separator();

                    std::vector<Functions::EditorTools::EditorNodeTemplate3D> options;
                    const bool is3DParent = parentNode && (
                        parentNode->type == Functions::EditorTools::kCena3DType ||
                        parentNode->type == Functions::EditorTools::kScene3DType ||
                        parentNode->type == Functions::EditorTools::kSky3DType ||
                        parentNode->type == Functions::EditorTools::kWater3DType ||
                        parentNode->type == "Node3D" || parentNode->type == "MeshInstance3D" ||
                        parentNode->type == "Camera3D" || parentNode->type == "Light3D" ||
                        parentNode->type == "DirectionalLight" ||
                        (parentNode->type == "Animacao" &&
                         (root->type == Functions::EditorTools::kCena3DType ||
                          root->type == Functions::EditorTools::kScene3DType ||
                          Functions::EditorTools::FindNodeByType(
                              root, Functions::EditorTools::kScene3DType))) ||
                        parentNode->type == Functions::EditorTools::kSun3DType);
                    if (is3DParent) {
                        options = Functions::EditorTools::GetCompatibleEditorNodeTemplates3D(
                            parentNode);
                    } else if (parentNode) {
                        for (const auto& item : Functions::EditorTools::GetEditorNodeTemplates2D()) {
                            const char* description = "Nó visual para compor a interface 2D.";
                            if (std::string(item.type) == "Node2D")
                                description = "Agrupa elementos e transformações 2D.";
                            else if (std::string(item.type) == "Sprite2D")
                                description = "Exibe uma imagem dentro da cena 2D.";
                            else if (std::string(item.type) == "Camera2D")
                                description = "Define o enquadramento da cena 2D.";
                            else if (std::string(item.type) == "RigidBody2D")
                                description = "Corpo 2D controlado pela simulação física.";
                            else if (std::string(item.type) == "CollisionShape")
                                description = "Define os limites de colisão de um objeto.";
                            else if (std::string(item.type) == "Animacao")
                                description = "Anima nodes da cena (2D e 3D).";
                            options.push_back({item.name, item.type, description});
                        }
                    }

                    if (options.empty()) {
                        ImGui::TextDisabled("Este nó não aceita novos filhos.");
                    } else {
                        const float availableListHeight = ImGui::GetContentRegionAvail().y - 54.0f * scale;
                        const float listHeight = std::max(80.0f * scale,
                            std::min(560.0f * scale, availableListHeight));
                        ImGui::BeginChild("##ChildNodeOptions", ImVec2(0.0f, listHeight), false);
                        for (const auto& option : options) {
                            ImGui::PushID(option.type);
                            const ImVec2 rowCursor = ImGui::GetCursorScreenPos();
                            const std::string choiceId = "##ChildNodeChoice_" + std::string(option.type);
                            const bool clicked = ImGui::Button(
                                choiceId.c_str(), ImVec2(-1.0f, 66.0f * scale));
                            const ImVec2 rowMin = ImGui::GetItemRectMin();
                            const ImVec2 rowMax = ImGui::GetItemRectMax();
                            const ImVec2 cursorAfterButton = ImGui::GetCursorScreenPos();
                            const float optionIconSize = (rowMax.y - rowMin.y) * 0.64f;
                            const ImVec2 optionIconPos(rowMin.x + 12.0f * scale,
                                                       rowMin.y + (rowMax.y - rowMin.y - optionIconSize) * 0.5f);
                            DrawNodeTypeIcon(ImGui::GetWindowDrawList(),
                                             option.type, optionIconPos, optionIconSize);
                            ImGui::SetCursorScreenPos(cursorAfterButton);

                            const std::string optionLabel = option.name == option.type
                                ? GetFriendlyNodeTypeName(option.type) : option.name;
                            const std::string nodeName = optionLabel;

                            ImDrawList* optionDrawList = ImGui::GetWindowDrawList();
                            optionDrawList->PushClipRect(rowMin, rowMax, true);
                            const ImVec2 optionTextPos(optionIconPos.x + optionIconSize + 12.0f * scale,
                                                       rowMin.y + 12.0f * scale);
                            optionDrawList->AddText(optionTextPos,
                                ImGui::GetColorU32(ImGuiCol_Text), optionLabel.c_str());
                            const ImVec2 descriptionPos(optionTextPos.x,
                                optionTextPos.y + ImGui::GetFontSize() + 3.0f * scale);
                            optionDrawList->AddText(
                                ImGui::GetFont(), ImGui::GetFontSize() * 0.82f,
                                descriptionPos, IM_COL32(186, 200, 220, 220),
                                option.description, nullptr,
                                std::max(1.0f, rowMax.x - descriptionPos.x - 10.0f * scale));
                            optionDrawList->PopClipRect();

                            if (clicked && parentNode) {
                                if (m_Functions.AddNode(parentNode, nodeName, option.type))
                                    SetModified(true);
                                ImGui::CloseCurrentPopup();
                            }
                            ImGui::SetCursorScreenPos(rowCursor);
                            ImGui::Dummy(ImVec2(1.0f, 72.0f * scale));
                            ImGui::PopID();
                        }
                        ImGui::EndChild();
                    }
                    ImGui::Spacing();
                    if (ImGui::Button("Cancelar", ImVec2(-1.0f, 48.0f * scale)))
                        ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
                ImGui::PopStyleVar(4);
                // Os estilos da árvore já foram desempilhados logo após
                // a árvore (antes dos modais) — nada mais a desempilhar.

                if (pendingAction != SceneNodeAction::None) {
                    const auto actionNode = root->FindById(pendingActionNodeId);
                    if (actionNode) {
                        switch (pendingAction) {
                            case SceneNodeAction::Delete:
                                if (actionNode != root && m_Functions.RemoveNode(actionNode->id))
                                    SetModified(true);
                                break;
                            case SceneNodeAction::Cut:
                                if (actionNode != root) {
                                    m_CutSceneNode = m_Functions.CutNode(actionNode->id);
                                    if (m_CutSceneNode) SetModified(true);
                                }
                                break;
                            case SceneNodeAction::Paste:
                                if (m_CutSceneNode && m_Functions.PasteNode(actionNode, m_CutSceneNode)) {
                                    m_CutSceneNode.reset();
                                    SetModified(true);
                                }
                                break;
                            case SceneNodeAction::AddScript: {
                                std::string suggested;
                                for (unsigned char ch : actionNode->name)
                                    if (std::isalnum(ch) || ch == '_' || ch == '-') suggested += static_cast<char>(ch);
                                if (suggested.empty()) suggested = "NovoScript";
                                std::strncpy(m_NewScriptName, suggested.c_str(), sizeof(m_NewScriptName) - 1);
                                m_NewScriptName[sizeof(m_NewScriptName) - 1] = '\0';
                                m_ScriptCreateError.clear();
                                m_ScriptTargetNodeId = actionNode->id;
                                m_ShowScriptCreationModal = true;
                                m_OpenScriptCreationModalRequested = true;
                                break;
                            }
                            case SceneNodeAction::Duplicate:
                                if (m_Functions.DuplicateNode(actionNode->id))
                                    SetModified(true);
                                break;
                            case SceneNodeAction::None:
                                break;
                        }
                    }
                }
            }
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    if (!allowResize) return;

    // Interactive resize handles for Left Hub (fixed at top-left, resize width rightwards & height downwards)
    ImGuiIO& io = ImGui::GetIO();
    float handleThickness = 22.0f * scale;

    // Right border handle (adjusts width)
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - handleThickness * 0.5f, pos.y));
    ImGui::InvisibleButton("##LeftHubResizeWidth", ImVec2(handleThickness, size.y));
    if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
        float newW = size.x + io.MouseDelta.x;
        m_LeftHubCustomWidth = newW;
    }

    // Bottom border handle (adjusts height)
    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + size.y - handleThickness * 0.5f));
    ImGui::InvisibleButton("##LeftHubResizeHeight", ImVec2(size.x, handleThickness));
    if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
        float newH = size.y + io.MouseDelta.y;
        m_LeftHubCustomHeight = newH;
    }

    // Visual resize indicator at bottom-right corner of Left Hub
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 corner(pos.x + size.x - 3.0f * scale, pos.y + size.y - 3.0f * scale);
    ImU32 gripCol = IM_COL32(37, 99, 235, 120);
    dl->AddLine(ImVec2(corner.x - 8.0f * scale, corner.y), ImVec2(corner.x, corner.y - 8.0f * scale), gripCol, 1.5f * scale);
    dl->AddLine(ImVec2(corner.x - 4.0f * scale, corner.y), ImVec2(corner.x, corner.y - 4.0f * scale), gripCol, 1.5f * scale);
}

void EditorView::RenderRightHub(const ImVec2& pos, const ImVec2& size, float scale, bool allowResize) {
    ImGui::SetCursorScreenPos(pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.102f, 0.125f, 0.173f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.102f, 0.180f, 0.341f, 0.92f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.129f, 0.200f, 0.361f, 0.96f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 8.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * scale, 8.0f * scale));

    if (ImGui::BeginChild("##RightEditorHub", size, true, ImGuiWindowFlags_None)) {
        // Hub Header
        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Propriedades");
        ImGui::Separator();

        auto selected = m_Functions.GetSelectedNode();
        if (selected) {
            bool selectedChanged = false;
            const auto beginInspectorCard = [scale](const char* id) {
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.110f, 0.133f, 0.180f, 0.88f));
                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                                    ImVec2(10.0f * scale, 8.0f * scale));
                return ImGui::BeginChild(id, ImVec2(0.0f, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar);
            };
            const auto endInspectorCard = [] {
                ImGui::EndChild();
                ImGui::PopStyleVar(2);
                ImGui::PopStyleColor();
                ImGui::Spacing();
            };
            ImGui::Spacing();
            // Icone vetorial grande do tipo (mesmo desenho da
            // arvore; Animacao = curva + keyframes + play do SVG).
            {
                const float inspIconSize = 56.0f * scale;
                const ImVec2 inspIconPos = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(inspIconSize, inspIconSize));
                DrawNodeTypeIcon(ImGui::GetWindowDrawList(), selected->type,
                                 inspIconPos, inspIconSize);
                ImGui::SameLine();
            }
            ImGui::BeginGroup();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(ImVec4(0.922f, 0.941f, 0.973f, 1.0f), "%s",
                               selected->name.c_str());
            ImGui::PopTextWrapPos();
            const std::string selectedTypeLabel = GetFriendlyNodeTypeName(selected->type);
            ImGui::TextDisabled("%s", selectedTypeLabel.c_str());
            ImGui::EndGroup();
            ImGui::Spacing();
            // Inspetor simplificado: apenas o essencial para cada tipo de nó.
            // Posição, rotação e escala: antes o inspetor só tinha
            // Posição — rotação e escala só existiam no gizmo, então
            // quando o gizmo falhava não havia outro jeito de girar ou
            // escalar o objeto no 3D.
            // Devolvem true quando algum campo mudou (o sol precisa
            // saber O QUE mudou para sincronizar com o céu sem briga).
            const auto compactPosition = [&]() {
                bool changed = false;
                if (!beginInspectorCard("##InspectorPositionCard")) { endInspectorCard(); return changed; }
                ImGui::TextDisabled("Posição");
                const char* axisLabels[] = {"X", "Y", "Z"};
                const char* axisIds[] = {"##posX", "##posY", "##posZ"};
                if (ImGui::BeginTable("##PositionFields", 3, ImGuiTableFlags_SizingStretchSame)) {
                    for (int i = 0; i < 3; ++i) {
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", axisLabels[i]);
                        ImGui::SetNextItemWidth(-1.0f);
                        changed |= ImGui::DragFloat(axisIds[i], &selected->position[i],
                            0.05f, 0.0f, 0.0f, "%.1f");
                    }
                    ImGui::EndTable();
                }
                endInspectorCard();
                if (changed) selectedChanged = true;
                return changed;
            };

            const auto compactRotation = [&]() {
                bool changed = false;
                if (!beginInspectorCard("##InspectorRotationCard")) { endInspectorCard(); return changed; }
                ImGui::TextDisabled("Rotação");
                const char* axisLabels[] = {"X", "Y", "Z"};
                const char* axisIds[] = {"##rotX", "##rotY", "##rotZ"};
                if (ImGui::BeginTable("##RotationFields", 3, ImGuiTableFlags_SizingStretchSame)) {
                    for (int i = 0; i < 3; ++i) {
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", axisLabels[i]);
                        ImGui::SetNextItemWidth(-1.0f);
                        changed |= ImGui::DragFloat(axisIds[i], &selected->rotation[i],
                            0.5f, 0.0f, 0.0f, "%.1f");
                    }
                    ImGui::EndTable();
                }
                endInspectorCard();
                if (changed) selectedChanged = true;
                return changed;
            };

            const auto compactScale = [&]() {
                bool changed = false;
                if (!beginInspectorCard("##InspectorScaleCard")) { endInspectorCard(); return changed; }
                ImGui::TextDisabled("Escala");
                const char* axisLabels[] = {"X", "Y", "Z"};
                const char* axisIds[] = {"##scaleX", "##scaleY", "##scaleZ"};
                if (ImGui::BeginTable("##ScaleFields", 3, ImGuiTableFlags_SizingStretchSame)) {
                    for (int i = 0; i < 3; ++i) {
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", axisLabels[i]);
                        ImGui::SetNextItemWidth(-1.0f);
                        if (ImGui::DragFloat(axisIds[i], &selected->scale[i],
                                             0.02f, 0.0f, 0.0f, "%.2f")) {
                            if (selected->scale[i] < 0.01f) selected->scale[i] = 0.01f;
                            changed = true;
                        }
                    }
                    ImGui::EndTable();
                }
                endInspectorCard();
                if (changed) selectedChanged = true;
                return changed;
            };

            const auto sunToggle = [&](const auto& sun) {
                if (!sun) return;
                bool sunOn = sun->visible;
                if (ImGui::Checkbox("Sol ligado", &sunOn)) {
                    sun->visible = sunOn;
                    selectedChanged = true;
                }
            };

            const auto skyColor = [&](const auto& sky) {
                if (!sky) return;
                ImGui::TextDisabled("Cor do céu");
                if (ImGui::ColorEdit3("##skyColor", sky->skyZenithColor,
                                      ImGuiColorEditFlags_NoInputs)) {
                    for (int i = 0; i < 3; ++i)
                        sky->skyHorizonColor[i] = std::min(1.0f, sky->skyZenithColor[i] * 0.6f + 0.4f);
                    selectedChanged = true;
                }
            };
            if (selected->type == Functions::EditorTools::kWater3DType) {
                if (beginInspectorCard("##InspectorWaterCard")) {
                    // Duas cores separadas: a rasa tinge as cristas, a
                    // beira e a espuma; a profunda tinge o corpo da
                    // agua. Antes havia um unico seletor que derivava
                    // a profunda como rasa * 0.45 — a profunda nao
                    // podia ser escolhida e a agua parecia nao seguir
                    // a cor. A espuma nao tem seletor proprio: ela e
                    // branca tingida com a cor rasa (acompanha o tom).
                    ImGui::TextDisabled("Cor rasa");
                    ImGui::SetNextItemWidth(-1.0f);
                    if (ImGui::ColorEdit3("##waterShallowColor", selected->waterShallowColor,
                                          ImGuiColorEditFlags_NoInputs)) {
                        std::copy_n(selected->waterShallowColor, 4, selected->waterColor);
                        selectedChanged = true;
                    }
                    ImGui::TextDisabled("Cor profunda");
                    ImGui::SetNextItemWidth(-1.0f);
                    if (ImGui::ColorEdit3("##waterDeepColor", selected->waterDeepColor,
                                          ImGuiColorEditFlags_NoInputs)) {
                        selectedChanged = true;
                    }
                    ImGui::TextDisabled("Tamanho");
                    ImGui::TextDisabled("Largura");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::DragFloat("##waterWidth", &selected->waterWidth,
                        0.1f, 0.1f, 1000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::TextDisabled("Comprimento");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::DragFloat("##waterLength", &selected->waterLength,
                        0.1f, 0.1f, 1000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::TextDisabled("Correnteza");
                    selectedChanged |= ImGui::DragFloat2("##waterFlow", selected->waterFlow,
                        0.05f, -20.0f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::TextDisabled("Espuma");
                    selectedChanged |= ImGui::DragFloat("##waterFoam", &selected->waterFoamIntensity,
                        0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::TextDisabled("Densidade");
                    selectedChanged |= ImGui::DragFloat("##waterDensity", &selected->waterDensity,
                        0.01f, 0.1f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::Separator();
                    ImGui::TextDisabled("Efeitos subaquaticos");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::Combo("##waterFx", &selected->waterFxQuality,
                        "Desligado\0Baixa\0Media\0Alta\0");
                    selectedChanged |= ImGui::Checkbox("Raios de sol", &selected->waterRays);
                    selectedChanged |= ImGui::Checkbox("Causticas", &selected->waterCaustics);
                }
                endInspectorCard();
                // Posição e escala da água: a escala agora muda o
                // tamanho desenhado (largura × escala X, comprimento ×
                // escala Z). Rotação não tem campo: a água é um plano
                // horizontal e o desenho não a inclina.
                compactPosition();
                compactScale();
            } else if (selected->type == Functions::EditorTools::kSky3DType) {
                if (beginInspectorCard("##InspectorSkyCard")) {
                    skyColor(selected);
                    ImGui::Separator();
                    auto sun = Functions::EditorTools::FindNodeByType(
                        selected, Functions::EditorTools::kSun3DType);
                    if (sun) {
                        sunToggle(sun);
                    } else {
                        bool sunOn = false;
                        if (ImGui::Checkbox("Sol ligado", &sunOn) && sunOn) {
                            if (m_Functions.AddNode(selected, "Sol", Functions::EditorTools::kSun3DType))
                                selectedChanged = true;
                        }
                    }
                }
                endInspectorCard();
            } else if (selected->type == Functions::EditorTools::kSun3DType) {
                if (beginInspectorCard("##InspectorSunCard")) {
                    skyColor(Functions::EditorTools::FindSky3DParent(selected));
                    sunToggle(selected);
                    auto sunParent = Functions::EditorTools::FindSky3DParent(selected);
                    if (sunParent) {
                        // Posição do sol: elevação e azimute viram a
                        // direção do sol no céu (disco, luz, sombras e
                        // brilho na água seguem juntos).
                        float sunElevation = 0.0f, sunAzimuth = 0.0f;
                        Functions::EditorTools::ElevationAzimuthFromDirection(
                            Math::Vector3(sunParent->skySunDirection[0],
                                          sunParent->skySunDirection[1],
                                          sunParent->skySunDirection[2]),
                            sunElevation, sunAzimuth);
                        const auto applySunDirection = [&]() {
                            const auto dir = Functions::EditorTools::
                                SunDirectionFromElevationAzimuth(sunElevation, sunAzimuth);
                            sunParent->skySunDirection[0] = dir.x;
                            sunParent->skySunDirection[1] = dir.y;
                            sunParent->skySunDirection[2] = dir.z;
                            // O node do sol acompanha: posição e rotação
                            // passam a descrever a mesma direção.
                            Functions::EditorTools::ApplySkyToSunNode(*selected, *sunParent);
                            selectedChanged = true;
                        };
                        ImGui::TextDisabled("Elevação");
                        ImGui::SetNextItemWidth(-1.0f);
                        if (ImGui::DragFloat("##sunElevation", &sunElevation,
                                             0.5f, 2.0f, 88.0f, "%.0f°",
                                             ImGuiSliderFlags_AlwaysClamp))
                            applySunDirection();
                        ImGui::TextDisabled("Azimute");
                        ImGui::SetNextItemWidth(-1.0f);
                        if (ImGui::DragFloat("##sunAzimuth", &sunAzimuth,
                                             0.5f, 0.0f, 360.0f, "%.0f°",
                                             ImGuiSliderFlags_AlwaysClamp))
                            applySunDirection();
                        ImGui::TextDisabled("Força do sol");
                        ImGui::SetNextItemWidth(-1.0f);
                        selectedChanged |= ImGui::DragFloat("##sunIntensity", &sunParent->skySunIntensity,
                            0.05f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                        ImGui::TextDisabled("Cor do sol");
                        ImGui::SetNextItemWidth(-1.0f);
                        if (ImGui::ColorEdit3("##sunColor", sunParent->skySunColor,
                                              ImGuiColorEditFlags_NoInputs)) {
                            // Mantém a cor do próprio nó do sol igual à
                            // escolhida aqui, para não ficar desatualizada.
                            selected->color[0] = sunParent->skySunColor[0];
                            selected->color[1] = sunParent->skySunColor[1];
                            selected->color[2] = sunParent->skySunColor[2];
                            selectedChanged = true;
                        }
                        ImGui::TextDisabled("Força da sombra");
                        ImGui::SetNextItemWidth(-1.0f);
                        selectedChanged |= ImGui::DragFloat("##sunShadowStrength",
                            &sunParent->skyShadowStrength,
                            0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                        if (ImGui::DragFloat("Tamanho aparente", &sunParent->skySunDiscSize,
                            0.001f, 0.015f, 0.12f, "%.3f", ImGuiSliderFlags_AlwaysClamp)) {
                            // A escala do node vira o tamanho do disco.
                            Functions::EditorTools::ApplySkyToSunNode(*selected, *sunParent);
                            selectedChanged = true;
                        }
                        selectedChanged |= ImGui::DragFloat("Intensidade do brilho", &sunParent->skySunGlare,
                            0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                        selectedChanged |= ImGui::Checkbox("Raios solares", &sunParent->skyEnableGodRays);
                        if (sunParent->skyEnableGodRays) {
                            selectedChanged |= ImGui::DragFloat("Intensidade dos raios",
                                &sunParent->skyGodRaysIntensity,
                                0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                        }
                    }
                }
                endInspectorCard();
                // Posição, rotação e escala do sol (gizmo e barra também
                // valem): cada um sincroniza com o céu do seu jeito —
                // posição e rotação mudam a direção do sol, escala muda
                // o tamanho do disco — e o node volta a concordar com
                // o céu, sem briga com elevação/azimute.
                if (auto skyNode = Functions::EditorTools::FindSky3DParent(selected)) {
                    const bool posChanged = compactPosition();
                    const bool rotChanged = compactRotation();
                    const bool scaleChanged = compactScale();
                    if (posChanged) {
                        Functions::EditorTools::ApplySunNodePositionToSky(*selected, *skyNode);
                        Functions::EditorTools::ApplySkyToSunNode(*selected, *skyNode);
                    }
                    if (rotChanged) {
                        Functions::EditorTools::ApplySunNodeRotationToSky(*selected, *skyNode);
                        Functions::EditorTools::ApplySkyToSunNode(*selected, *skyNode);
                    }
                    if (scaleChanged) {
                        Functions::EditorTools::ApplySunNodeScaleToSky(*selected, *skyNode);
                        Functions::EditorTools::ApplySkyToSunNode(*selected, *skyNode);
                    }
                }
            } else {
                compactPosition();
                // Rotação e escala numéricas no inspetor (só para nós
                // 3D com transform: os demais tipos — raiz da cena,
                // nós 2D — continuam só com a posição).
                if (selected->type == "MeshInstance3D" || selected->type == "Node3D" ||
                    selected->type == "Camera3D" || selected->type == "Light3D") {
                    compactRotation();
                    compactScale();
                }
            }
            // Controles da luz (só o que funciona de verdade: sem
            // sombra — o motor só projeta sombra do sol direcional).
            if (selected->type == "Light3D") {
                if (beginInspectorCard("##InspectorLightCard")) {
                    ImGui::TextDisabled("Tipo de luz");
                    const char* typeLabels[] = {"Ponto", "Cone"};
                    int lightTypeIndex = std::clamp(selected->lightType, 0, 1);
                    ImGui::SetNextItemWidth(-1.0f);
                    if (ImGui::Combo("##lightType", &lightTypeIndex, typeLabels, 2)) {
                        selected->lightType = lightTypeIndex;
                        selectedChanged = true;
                    }
                    ImGui::TextDisabled("Força");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::DragFloat("##lightIntensity", &selected->lightIntensity,
                        0.05f, 0.0f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::TextDisabled("Cor da luz");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::ColorEdit3("##lightColor", selected->lightColor,
                                                         ImGuiColorEditFlags_NoInputs);
                    ImGui::TextDisabled("Alcance (m)");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::DragFloat("##lightRange", &selected->lightRange,
                        0.1f, 0.5f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                    if (selected->lightType == 1) {
                        ImGui::TextDisabled("Ângulo do cone");
                        ImGui::SetNextItemWidth(-1.0f);
                        selectedChanged |= ImGui::DragFloat("##lightConeAngle", &selected->lightConeAngle,
                            0.5f, 5.0f, 90.0f, "%.0f°", ImGuiSliderFlags_AlwaysClamp);
                    }
                    ImGui::TextDisabled("Sem sombra: o motor só projeta sombra do sol.");
                }
                endInspectorCard();
            }
            // Node de Animacao: duracao/loop/autoplay/keyframes
            // salvam na cena (registros ANIMACAO e KEYFRAME).
            if (selected->type == "Animacao") {
                if (beginInspectorCard("##InspectorAnimacaoCard")) {
                    ImGui::TextDisabled("Animação");
                    ImGui::TextDisabled("Duração (s)");
                    ImGui::SetNextItemWidth(-1.0f);
                    selectedChanged |= ImGui::DragFloat("##animDuration",
                        &selected->animDuration, 0.1f, 0.1f, 120.0f, "%.1f",
                        ImGuiSliderFlags_AlwaysClamp);
                    bool loop = selected->animLoop;
                    if (ImGui::Checkbox("Loop (repetir)", &loop)) {
                        selected->animLoop = loop;
                        selectedChanged = true;
                    }
                    bool autoplay = selected->animAutoplay;
                    if (ImGui::Checkbox("Autoplay (tocar ao iniciar)", &autoplay)) {
                        selected->animAutoplay = autoplay;
                        selectedChanged = true;
                    }
                    {
                        auto target = Functions::AnimTargetOf(selected);
                        ImGui::TextDisabled("Anima: %s",
                            target ? target->name.c_str() : "-");
                        ImGui::TextDisabled(
                            "Coloque este node como filho do objeto que deve se mover.");
                        ImGui::TextDisabled("Keyframes: %d",
                            static_cast<int>(selected->animKeyframes.size()));
                    }
                    ImGui::TextDisabled("Abra a aba Animação embaixo para a timeline.");
                }
                endInspectorCard();
            }
            // Física 3D no Play (Objeto 3D / Node3D): sem "Corpo rígido"
            // o nó é só visual — cai na água sem quebrar onda nenhuma.
            if (selected->type == "MeshInstance3D" || selected->type == "Node3D") {
                if (beginInspectorCard("##InspectorPhysics3DCard")) {
                    ImGui::TextDisabled("Física (no Play)");
                    bool isBody = selected->isRigidBody;
                    if (ImGui::Checkbox("Corpo rígido", &isBody)) {
                        selected->isRigidBody = isBody;
                        selectedChanged = true;
                    }
                    if (selected->isRigidBody) {
                        const char* bodyLabels[] = {"Dinâmico", "Estático", "Cinemático"};
                        int bodyIndex = selected->bodyType == Functions::PhysicsBodyType::Static
                                            ? 1
                                            : selected->bodyType == Functions::PhysicsBodyType::Kinematic
                                                  ? 2
                                                  : 0;
                        ImGui::TextDisabled("Tipo de corpo");
                        ImGui::SetNextItemWidth(-1.0f);
                        if (ImGui::Combo("##physBodyType", &bodyIndex, bodyLabels, 3)) {
                            selected->bodyType =
                                bodyIndex == 1 ? Functions::PhysicsBodyType::Static
                                : bodyIndex == 2 ? Functions::PhysicsBodyType::Kinematic
                                                 : Functions::PhysicsBodyType::Dynamic;
                            selectedChanged = true;
                        }
                        ImGui::TextDisabled("Massa");
                        ImGui::SetNextItemWidth(-1.0f);
                        selectedChanged |= ImGui::DragFloat("##physMass", &selected->mass,
                            0.05f, 0.1f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                        ImGui::TextDisabled("Na água: abaixo de 1 flutua, acima de 1 afunda.");
                        ImGui::TextDisabled("Atrito");
                        ImGui::SetNextItemWidth(-1.0f);
                        selectedChanged |= ImGui::DragFloat("##physFriction", &selected->friction,
                            0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                        ImGui::TextDisabled("Quique");
                        ImGui::SetNextItemWidth(-1.0f);
                        selectedChanged |= ImGui::DragFloat("##physBounce", &selected->bounce,
                            0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    }
                }
                endInspectorCard();
            }
            if (selectedChanged) SetModified(true);
        } else {
            ImGui::TextDisabled("Nenhum nó selecionado");
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor(5);

    if (!allowResize) return;

    // Interactive resize handles for Right Hub (anchored at top-right, resize width leftwards & height downwards)
    ImGuiIO& io = ImGui::GetIO();
    float handleThickness = 22.0f * scale;

    // Left border handle (adjusts width - dragging left increases width)
    ImGui::SetCursorScreenPos(ImVec2(pos.x - handleThickness * 0.5f, pos.y));
    ImGui::InvisibleButton("##RightHubResizeWidth", ImVec2(handleThickness, size.y));
    if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
        float newW = size.x - io.MouseDelta.x;
        m_RightHubCustomWidth = newW;
    }

    // Bottom border handle (adjusts height)
    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + size.y - handleThickness * 0.5f));
    ImGui::InvisibleButton("##RightHubResizeHeight", ImVec2(size.x, handleThickness));
    if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
        float newH = size.y + io.MouseDelta.y;
        m_RightHubCustomHeight = newH;
    }

    // Visual resize indicator at bottom-left corner of Right Hub
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 corner(pos.x + 3.0f * scale, pos.y + size.y - 3.0f * scale);
    ImU32 gripCol = IM_COL32(37, 99, 235, 120);
    dl->AddLine(ImVec2(corner.x + 8.0f * scale, corner.y), ImVec2(corner.x, corner.y - 8.0f * scale), gripCol, 1.5f * scale);
    dl->AddLine(ImVec2(corner.x + 4.0f * scale, corner.y), ImVec2(corner.x, corner.y - 4.0f * scale), gripCol, 1.5f * scale);
}


void EditorView::RenderWorldStreamingDebug(const ImVec2& viewportPos,
                                           const ImVec2& contentSize,
                                           float scale) {
    // So no Play do editor, com as duas opcoes ligadas. No APK
    // exportado (player mode) nunca aparece.
    if (m_PlayerMode || !IsPlaying() || !IsWorldStreamingEnabled() ||
        !m_Functions.GetCurrentProject().worldStreamingDebug) {
        return;
    }
    const float mapW = std::min(250.0f * scale, contentSize.x * 0.38f);
    const float mapH = mapW * 0.78f;
    if (mapW < 90.0f * scale || contentSize.y < mapH + 20.0f * scale) return;
    const ImVec2 mapPos(viewportPos.x + contentSize.x - mapW - 10.0f * scale,
                        viewportPos.y + 10.0f * scale);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(mapPos, ImVec2(mapPos.x + mapW, mapPos.y + mapH),
                      IM_COL32(7, 10, 18, 215), 8.0f * scale);
    dl->AddRect(mapPos, ImVec2(mapPos.x + mapW, mapPos.y + mapH),
                IM_COL32(37, 99, 235, 220), 8.0f * scale, 0, 1.5f * scale);

    // Alcance do mapa: cobre os objetos, com teto na distancia de sono.
    float range = 60.0f;
    for (const StreamingDebugDot& dot : m_StreamingDebugDots) {
        range = std::max(range, std::abs(dot.position.x - m_CameraPos.x));
        range = std::max(range, std::abs(dot.position.z - m_CameraPos.z));
    }
    range = std::min(range, m_WorldStreamingSettings.sleepDistance);
    const ImVec2 center(mapPos.x + mapW * 0.5f, mapPos.y + mapH * 0.54f);
    const float pixelsPerMeter = (mapW * 0.46f) / range;
    const auto toMap = [&](const Math::Vector3& world) {
        // Cima = -Z, direita = +X (vista de cima do mundo).
        return ImVec2(
            center.x + (world.x - m_CameraPos.x) * pixelsPerMeter,
            center.y + (world.z - m_CameraPos.z) * pixelsPerMeter);
    };

    // Cone do frustum (amarelo, igual ao video de referencia).
    const Math::Vector3 forward = ComputeCameraForward();
    Math::Vector3 forwardXZ(forward.x, 0.0f, forward.z);
    if (forwardXZ.LengthSquared() < 1e-6f) forwardXZ = {0.0f, 0.0f, -1.0f};
    forwardXZ = forwardXZ.Normalized();
    const float halfHorizontal = std::atan(
        std::tan(1.04719755f * 0.5f) *
        std::clamp(m_LastViewportAspect, 0.25f, 4.0f));
    const float coneLength = range * 0.92f;
    const auto coneEdge = [&](float sign) {
        const float c = std::cos(sign * halfHorizontal);
        const float sn = std::sin(sign * halfHorizontal);
        const Math::Vector3 dir(
            forwardXZ.x * c - forwardXZ.z * sn, 0.0f,
            forwardXZ.x * sn + forwardXZ.z * c);
        return toMap(m_CameraPos + dir * coneLength);
    };
    const ImVec2 edgeA = coneEdge(1.0f);
    const ImVec2 edgeB = coneEdge(-1.0f);
    dl->AddTriangleFilled(center, edgeA, edgeB, IM_COL32(250, 204, 21, 70));
    dl->AddLine(center, edgeA, IM_COL32(250, 204, 21, 230), 1.5f * scale);
    dl->AddLine(center, edgeB, IM_COL32(250, 204, 21, 230), 1.5f * scale);
    dl->AddLine(edgeA, edgeB, IM_COL32(250, 204, 21, 160), 1.0f * scale);

    // Objetos: verde ativo, cinza dormindo.
    for (const StreamingDebugDot& dot : m_StreamingDebugDots) {
        const ImVec2 p = toMap(dot.position);
        if (p.x < mapPos.x + 3.0f * scale ||
            p.x > mapPos.x + mapW - 3.0f * scale ||
            p.y < mapPos.y + 3.0f * scale ||
            p.y > mapPos.y + mapH - 3.0f * scale) {
            continue;
        }
        const float r = std::clamp(dot.radius * pixelsPerMeter,
                                   2.0f * scale, 6.0f * scale);
        dl->AddCircleFilled(p, r, dot.active
            ? IM_COL32(74, 222, 128, 235)
            : IM_COL32(120, 130, 145, 200));
    }
    // Camera/jogador no centro.
    dl->AddCircleFilled(center, 4.0f * scale, IM_COL32(255, 255, 255, 255));
    dl->AddCircle(center, 4.0f * scale, IM_COL32(37, 99, 235, 255),
                  0, 1.5f * scale);

    char label[64];
    std::snprintf(label, sizeof(label), "Streaming: %zu/%zu ativos",
                  m_StreamingActiveCount, m_StreamingTotalCount);
    dl->AddText(ImVec2(mapPos.x + 8.0f * scale, mapPos.y + 6.0f * scale),
                IM_COL32(255, 255, 255, 240), label);
}

void EditorView::RenderCentralViewport(const ImVec2& pos, const ImVec2& size, float scale) {
    if (m_WorkspaceMode != WorkspaceMode::Mode3D) {
        m_LeftStick = Math::Vector2(0.0f, 0.0f);
        m_RightStick = Math::Vector2(0.0f, 0.0f);
        m_LeftTouchId = -1;
        m_RightTouchId = -1;
    }

    ImGui::SetCursorScreenPos(pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.110f, 0.153f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

    if (ImGui::BeginChild("##CentralEngineViewport", size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImVec2 contentSize = ImGui::GetContentRegionAvail();
        ImVec2 viewportPos = ImGui::GetCursorScreenPos();
        int vpW = static_cast<int>(contentSize.x);
        int vpH = static_cast<int>(contentSize.y);
        const bool has3DViewport = m_WorkspaceMode == WorkspaceMode::Mode3D && vpW > 4 && vpH > 4;
        if (vpW > 4 && vpH > 4) {
            m_LastViewportAspect =
                static_cast<float>(vpW) / static_cast<float>(vpH);
        }
        const float joystickOuterRadius = 65.0f * scale;
        const float joystickKnobRadius = 28.0f * scale;
        const float joystickMargin = 16.0f * scale;
        const float joystickCenterY = viewportPos.y + contentSize.y - joystickMargin - joystickOuterRadius;
        const ImVec2 leftJoystickCenter(viewportPos.x + joystickMargin + joystickOuterRadius, joystickCenterY);
        const ImVec2 rightJoystickCenter(viewportPos.x + contentSize.x - joystickMargin - joystickOuterRadius, joystickCenterY);
        // Joysticks are editor-testing only; exported games get them
        // via a future plugin, so player mode has no joystick input.
        UpdateVirtualJoysticks(viewportPos, contentSize, scale,
                               has3DViewport && !m_PlayerMode);

        if (m_WorkspaceMode == WorkspaceMode::Mode2D || m_WorkspaceMode == WorkspaceMode::Mode3D) {
            // Mode 2D and Mode 3D: render engine viewport
            if (vpW > 4 && vpH > 4) {
                UpdateViewportTexture(vpW, vpH);

                if (m_WorkspaceMode == WorkspaceMode::Mode3D) {
#if SHARP_EDITOR_HAS_GPU_3D
                    // Arrastando o gizmo ou um campo de posição/eixo: a
                    // cena NÃO renderiza aqui (antes do gizmo atualizar
                    // o nó — era o objeto um passo atrás, o fantasma) e
                    // sem o limite de 30 fps. Renderiza depois do
                    // UpdateTransformGizmo, no mesmo frame; a textura é
                    // amostrada só na apresentação, então a imagem já
                    // mostra a posição nova.
                    const bool deferSceneRender =
                        !m_PlayerMode &&
                        (m_GizmoDragging || ImGui::IsAnyItemActive());
                    m_Mobile3DRenderAccumulator += m_FrameDeltaTime;
                    // Player: render the first frame immediately instead
                    // of waiting for the 30 fps accumulator to fill.
                    if (!deferSceneRender &&
                        (m_Mobile3DRenderAccumulator >= (1.0f / 30.0f) ||
                         (m_PlayerMode && (!m_GPURenderer3D ||
                                           m_GPURenderer3D->GetOutputTexture() == 0)))) {
                        m_Mobile3DRenderAccumulator = 0.0f;
                        RenderEngineScene3D(vpW, vpH);
                    }
#else
                    RenderEngineScene3D(vpW, vpH);
#endif
#if SHARP_EDITOR_HAS_GPU_3D
                    if (m_GPURenderer3D) {
                        const uint32_t fboTex = m_GPURenderer3D->GetOutputTexture();
                        if (fboTex != 0) {
                            ImGui::SetCursorScreenPos(viewportPos);
                            ImGui::Image(static_cast<ImTextureID>(fboTex),
                                         contentSize,
                                         ImVec2(0, 1), ImVec2(1, 0)); // flip Y: FBO is bottom-up
                        }
                    }
#else
                    if (m_ViewportTextureID != 0) {
                        ImGui::SetCursorScreenPos(viewportPos);
                        ImGui::Image(m_ViewportTextureID, contentSize);
                    }
#endif
                } else {
                    RenderEngineScene2D(vpW, vpH);
                    if (m_ViewportTextureID != 0) {
                        ImGui::SetCursorScreenPos(viewportPos);
                        ImGui::Image(m_ViewportTextureID, contentSize);
                    }
                }
            }

            ImDrawList* dl = ImGui::GetWindowDrawList();
            if (has3DViewport) {
                RenderWorldStreamingDebug(viewportPos, contentSize, scale);
            }
            if (!has3DViewport) {
                // Viewport Overlay Indicator (shows current scene and engine mode: 2D / 3D)
                ImVec2 tagPos(viewportPos.x + 10.0f * scale, viewportPos.y + 10.0f * scale);
                std::string overlayText;
                const std::string& scenePath = m_Functions.GetCurrentScenePath();
                if (!scenePath.empty()) {
                    overlayText = scenePath;
                    if (m_Functions.IsCurrentSceneUnsaved() || m_IsModified) {
                        overlayText += " (*)";
                    }
                } else {
                    overlayText = (m_WorkspaceMode == WorkspaceMode::Mode3D) ? "Sharp 3D View" : "Sharp 2D View";
                }
                const char* modeText = overlayText.c_str();
                ImVec2 txtSz = ImGui::CalcTextSize(modeText);
                ImVec2 tagPad(8.0f * scale, 4.0f * scale);
    
                dl->AddRectFilled(
                    tagPos,
                    ImVec2(tagPos.x + txtSz.x + tagPad.x * 2.0f, tagPos.y + txtSz.y + tagPad.y * 2.0f),
                    IM_COL32(7, 10, 18, 210),
                    4.0f * scale
                );
                dl->AddRect(
                    tagPos,
                    ImVec2(tagPos.x + txtSz.x + tagPad.x * 2.0f, tagPos.y + txtSz.y + tagPad.y * 2.0f),
                    IM_COL32(37, 99, 235, 255),
                    4.0f * scale,
                    0,
                    1.0f
                );
                dl->AddText(
                    ImVec2(tagPos.x + tagPad.x, tagPos.y + tagPad.y),
                    IM_COL32(255, 255, 255, 240),
                    modeText
                );
    
            }

            if (has3DViewport && !m_PlayerMode) {
                // 3D toolbar: translucent rounded bar with transform modes and quick actions.
                // Botões maiores no toque (52*scale em vez de 40*scale):
                // no celular do Theo os 40*scale eram pequenos demais
                // para o dedo e o ícone ficava apertado.
                const float btn = (scale > 1.1f ? 52.0f : 40.0f) * scale;
                const float pad = 6.0f * scale;
                const float spacing = 6.0f * scale;
                const ImVec2 barPos(viewportPos.x + 8.0f * scale, viewportPos.y + 8.0f * scale);
                const float barMaxW = std::max(btn, contentSize.x - 16.0f * scale);
                const char* quickLabels[] = {"Grade", "Focar", "Reset"};
                float quickW[3];
                float barW = pad * 2.0f + (btn + spacing) * 3.0f + spacing;
                for (int i = 0; i < 3; ++i) {
                    quickW[i] = ImGui::CalcTextSize(quickLabels[i]).x + 18.0f * scale;
                    barW += quickW[i] + spacing;
                }
                barW = std::min(barW, barMaxW);
                const float barH = btn + pad * 2.0f;
                dl->AddRectFilled(barPos, ImVec2(barPos.x + barW, barPos.y + barH),
                                  IM_COL32(7, 10, 18, 190), 10.0f * scale);
                dl->AddRect(barPos, ImVec2(barPos.x + barW, barPos.y + barH),
                            IM_COL32(37, 99, 235, 90), 10.0f * scale, 0, 1.0f);

                struct ModeButton { const char* id; const char* icon; const char* tip; const char* fallback; };
                static constexpr ModeButton modes[] = {
                    {"##Tool3DPos", "posicao", "Posição", "P"},
                    {"##Tool3DRot", "rotacao", "Rotação", "R"},
                    {"##Tool3DScale", "escala", "Escala", "E"},
                };
                float x = barPos.x + pad;
                const float y = barPos.y + pad;
                for (int i = 0; i < 3; ++i) {
                    ImGui::SetCursorScreenPos(ImVec2(x, y));
                    if (ImGui::InvisibleButton(modes[i].id, ImVec2(btn, btn)))
                        m_3DTransformMode = i;
                    ImGui::SetItemTooltip("%s", modes[i].tip);
                    const bool active = m_3DTransformMode == i;
                    const bool hovered = ImGui::IsItemHovered();
                    const ImU32 bg = active ? IM_COL32(37, 99, 235, 230)
                                   : hovered ? IM_COL32(20, 26, 40, 220) : IM_COL32(14, 16, 22, 200);
                    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + btn, y + btn), bg, 8.0f * scale);
                    // Ferramenta ativa bem visível: borda clara em volta
                    // do botão, além do fundo ciano.
                    if (active)
                        dl->AddRect(ImVec2(x, y), ImVec2(x + btn, y + btn),
                                    IM_COL32(255, 255, 255, 220), 8.0f * scale, 0,
                                    2.0f * scale);
                    // Icones desenhados em vetor, centrados no botao.
                    // Os SVGs antigos tinham o desenho pequeno e
                    // descentrado dentro da textura (print do Theo).
                    {
                        const ImVec2 c(x + btn * 0.5f, y + btn * 0.5f);
                        const float r = btn * 0.30f;
                        const float th = std::max(2.0f, 3.0f * scale);
                        const ImU32 colX = IM_COL32(239, 68, 68, 255);
                        const ImU32 colY = IM_COL32(34, 197, 94, 255);
                        const ImU32 colZ = IM_COL32(59, 130, 246, 255);
                        const ImU32 colW = IM_COL32(235, 240, 248, 255);
                        dl->PushClipRect(ImVec2(x, y), ImVec2(x + btn, y + btn), true);
                        auto arrow = [&](ImVec2 from, ImVec2 to, ImU32 col) {
                            dl->AddLine(from, to, col, th);
                            const float dx = to.x - from.x;
                            const float dy = to.y - from.y;
                            const float len = std::sqrt(dx * dx + dy * dy);
                            if (len < 1.0f) return;
                            const ImVec2 dir(dx / len, dy / len);
                            const ImVec2 perp(-dir.y, dir.x);
                            const float ah = r * 0.42f;
                            const ImVec2 base(to.x - dir.x * ah, to.y - dir.y * ah);
                            dl->AddTriangleFilled(
                                to,
                                ImVec2(base.x + perp.x * ah * 0.55f, base.y + perp.y * ah * 0.55f),
                                ImVec2(base.x - perp.x * ah * 0.55f, base.y - perp.y * ah * 0.55f),
                                col);
                        };
                        if (i == 0) {
                            // Mover: eixos X (vermelho), Y (verde), Z (azul).
                            arrow(c, ImVec2(c.x + r, c.y), colX);
                            arrow(c, ImVec2(c.x, c.y - r), colY);
                            arrow(c, ImVec2(c.x - r * 0.72f, c.y + r * 0.72f), colZ);
                            dl->AddCircleFilled(c, th * 0.9f, colW, 12);
                        } else if (i == 1) {
                            // Girar: seta circular.
                            dl->PathArcTo(c, r * 0.82f, 0.6f, 5.5f, 28);
                            dl->PathStroke(colW, 0, th);
                            const ImVec2 tip(c.x + r * 0.82f * std::cos(0.6f),
                                             c.y + r * 0.82f * std::sin(0.6f));
                            dl->AddTriangleFilled(
                                ImVec2(tip.x + r * 0.28f, tip.y - r * 0.10f),
                                ImVec2(tip.x - r * 0.30f, tip.y - r * 0.34f),
                                ImVec2(tip.x - r * 0.06f, tip.y + r * 0.38f),
                                colY);
                            dl->AddCircleFilled(c, th * 0.8f, colW, 12);
                        } else {
                            // Escala: quadrado com setas nos cantos.
                            const float q = r * 0.58f;
                            dl->AddRect(ImVec2(c.x - q, c.y - q), ImVec2(c.x + q, c.y + q),
                                        colW, 2.0f * scale, 0, th);
                            arrow(ImVec2(c.x + q * 0.4f, c.y - q * 0.4f),
                                  ImVec2(c.x + r, c.y - r), colX);
                            arrow(ImVec2(c.x - q * 0.4f, c.y + q * 0.4f),
                                  ImVec2(c.x - r, c.y + r), colZ);
                            dl->AddCircleFilled(c, th * 0.8f, colY, 12);
                        }
                        dl->PopClipRect();
                    }
                    x += btn + spacing;
                }
                x += spacing;

                const auto rootNode = m_Functions.GetRootNode();
                const auto selectedNode = rootNode ? rootNode->FindById(m_Functions.GetSelectedNodeId()) : nullptr;
                for (int i = 0; i < 3; ++i) {
                    if (x + quickW[i] > barPos.x + barW) break;
                    ImGui::SetCursorScreenPos(ImVec2(x, y));
                    ImGui::PushID(i);
                    const bool clicked = ImGui::InvisibleButton("##Tool3DQuick", ImVec2(quickW[i], btn));
                    const bool hovered = ImGui::IsItemHovered();
                    ImGui::PopID();
                    const bool toggledOn = (i == 0 && m_Show3DGrid);
                    const ImU32 bg = toggledOn ? IM_COL32(0, 120, 150, 220)
                                   : hovered ? IM_COL32(20, 26, 40, 220) : IM_COL32(14, 16, 22, 200);
                    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + quickW[i], y + btn), bg, 8.0f * scale);
                    const ImVec2 ts = ImGui::CalcTextSize(quickLabels[i]);
                    dl->AddText(ImVec2(x + (quickW[i] - ts.x) * 0.5f, y + (btn - ts.y) * 0.5f),
                                IM_COL32(235, 240, 245, 245), quickLabels[i]);
                    if (clicked) {
                        if (i == 0) {
                            m_Show3DGrid = !m_Show3DGrid;
                        } else if (i == 1) {
                            if (selectedNode) {
                                // Posição NO MUNDO do nó (antes era a
                                // posição local: filho de pai movido ou
                                // rotacionado focava no lugar errado).
                                const Math::Matrix4x4 world = GetSelectedNodeWorldMatrix();
                                const Math::Vector3 target(world(0, 3), world(1, 3), world(2, 3));
                                m_CameraPos = target + ComputeCameraForward() * -6.0f;
                            }
                        } else {
                            m_CameraPos = Math::Vector3(0.0f, 2.4f, 7.0f);
                            m_CameraYaw = 3.14159265f;
                            m_CameraPitch = -0.16f;
                        }
                    }
                    x += quickW[i] + spacing;
                }

                // Transform fields for the selected 3D node, shown under the bar.
                const bool is3DNode = selectedNode &&
                    (selectedNode->type == "MeshInstance3D" || selectedNode->type == "Node3D" ||
                     selectedNode->type == Functions::EditorTools::kWater3DType ||
                     selectedNode->type == Functions::EditorTools::kSun3DType ||
                     selectedNode->type == "Camera3D" || selectedNode->type == "Light3D");
                const ImVec2 infoPos(barPos.x, barPos.y + barH + 6.0f * scale);
                if (is3DNode) {
                    const bool isWater = selectedNode->type == Functions::EditorTools::kWater3DType;
                    const float fieldsW = std::min(barMaxW, 300.0f * scale);
                    const float rowH = ImGui::GetFrameHeightWithSpacing();
                    // 3 linhas: posição + rotação + escala (água: posição
                    // + largura + comprimento). Antes só havia Posição —
                    // rotação e escala não tinham campo nenhum no 3D.
                    const float fieldsH = rowH * 3.0f + 12.0f * scale;
                    dl->AddRectFilled(infoPos, ImVec2(infoPos.x + fieldsW, infoPos.y + fieldsH),
                                      IM_COL32(7, 10, 18, 190), 10.0f * scale);
                    ImGui::SetCursorScreenPos(ImVec2(infoPos.x + 8.0f * scale, infoPos.y + 6.0f * scale));
                    ImGui::PushItemWidth(fieldsW - 90.0f * scale);
                    bool changed = false;
                    bool toolbarPosChanged = false;
                    bool toolbarRotChanged = false;
                    bool toolbarScaleChanged = false;
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted("Posição");
                    ImGui::SameLine(80.0f * scale + infoPos.x - ImGui::GetWindowPos().x);
                    toolbarPosChanged = ImGui::DragFloat3("##ToolbarPos", &selectedNode->position[0], 0.05f);
                    changed |= toolbarPosChanged;
                    if (!isWater) {
                        ImGui::SetCursorScreenPos(ImVec2(infoPos.x + 8.0f * scale, ImGui::GetCursorScreenPos().y));
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("Rotação");
                        ImGui::SameLine(80.0f * scale + infoPos.x - ImGui::GetWindowPos().x);
                        toolbarRotChanged = ImGui::DragFloat3("##ToolbarRot", &selectedNode->rotation[0], 0.5f);
                        changed |= toolbarRotChanged;
                        ImGui::SetCursorScreenPos(ImVec2(infoPos.x + 8.0f * scale, ImGui::GetCursorScreenPos().y));
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("Escala");
                        ImGui::SameLine(80.0f * scale + infoPos.x - ImGui::GetWindowPos().x);
                        if (ImGui::DragFloat3("##ToolbarScale", &selectedNode->scale[0], 0.02f)) {
                            for (int i = 0; i < 3; ++i)
                                if (selectedNode->scale[i] < 0.01f) selectedNode->scale[i] = 0.01f;
                            toolbarScaleChanged = true;
                            changed = true;
                        }
                    }
                    if (isWater) {
                        ImGui::SetCursorScreenPos(ImVec2(infoPos.x + 8.0f * scale, ImGui::GetCursorScreenPos().y));
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("Largura");
                        ImGui::SameLine(80.0f * scale + infoPos.x - ImGui::GetWindowPos().x);
                        changed |= ImGui::DragFloat("##ToolbarWaterW", &selectedNode->waterWidth, 0.1f, 0.1f, 10000.0f);
                        ImGui::SetCursorScreenPos(ImVec2(infoPos.x + 8.0f * scale, ImGui::GetCursorScreenPos().y));
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("Comprimento");
                        ImGui::SameLine(80.0f * scale + infoPos.x - ImGui::GetWindowPos().x);
                        changed |= ImGui::DragFloat("##ToolbarWaterL", &selectedNode->waterLength, 0.1f, 0.1f, 10000.0f);
                    }
                    ImGui::PopItemWidth();
                    if (changed) {
                        SetModified(true);
                        // Campos da barra no sol: igual ao inspetor e ao
                        // gizmo — cada campo sincroniza com o céu.
                        if (selectedNode->type == Functions::EditorTools::kSun3DType) {
                            if (auto skyNode = Functions::EditorTools::FindSky3DParent(selectedNode)) {
                                if (toolbarPosChanged) {
                                    Functions::EditorTools::ApplySunNodePositionToSky(*selectedNode, *skyNode);
                                }
                                if (toolbarRotChanged) {
                                    Functions::EditorTools::ApplySunNodeRotationToSky(*selectedNode, *skyNode);
                                }
                                if (toolbarScaleChanged) {
                                    Functions::EditorTools::ApplySunNodeScaleToSky(*selectedNode, *skyNode);
                                }
                                Functions::EditorTools::ApplySkyToSunNode(*selectedNode, *skyNode);
                            }
                        }
                    }
                } else {
                    const char* hint = "Selecione um objeto 3D para editar a transformação";
                    const ImVec2 ts = ImGui::CalcTextSize(hint);
                    dl->AddRectFilled(infoPos, ImVec2(infoPos.x + ts.x + 16.0f * scale, infoPos.y + ts.y + 10.0f * scale),
                                      IM_COL32(7, 10, 18, 170), 8.0f * scale);
                    dl->AddText(ImVec2(infoPos.x + 8.0f * scale, infoPos.y + 5.0f * scale),
                                IM_COL32(200, 210, 220, 230), hint);
                }

                // Gizmo de transformar sobre o nó selecionado (setas /
                // anéis / quadradinhos coloridos, arrastáveis com o dedo).
                UpdateTransformGizmo(viewportPos, contentSize, scale);
#if SHARP_EDITOR_HAS_GPU_3D
                if (m_GizmoDragging || ImGui::IsAnyItemActive()) {
                    RenderEngineScene3D(vpW, vpH);
                    m_Mobile3DRenderAccumulator = 1.0f / 30.0f;
                }
#endif
                DrawTransformGizmo(dl, viewportPos, contentSize, scale);

                DrawVirtualJoystick(dl, leftJoystickCenter, joystickOuterRadius,
                                    joystickKnobRadius, m_LeftStick);
                DrawVirtualJoystick(dl, rightJoystickCenter, joystickOuterRadius,
                                    joystickKnobRadius, m_RightStick);
            }
        } else if (m_WorkspaceMode == WorkspaceMode::Scripts) {
            // Workspace Mode: Scripts
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale, 10.0f * scale));
            ImGui::BeginChild("##ScriptsWorkspaceView", contentSize, false);

            ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Editor de Scripts Sharp");
            ImGui::Separator();
            ImGui::Spacing();

            auto scripts = m_Functions.GetProjectScripts();
            if (!m_CurrentEditingScript.empty() &&
                std::find(scripts.begin(), scripts.end(), m_CurrentEditingScript) == scripts.end()) {
                scripts.insert(scripts.begin(), m_CurrentEditingScript);
            }
            if (scripts.empty()) {
                ImGui::TextDisabled("Nenhum script encontrado no projeto.");
                if (ImGui::Button("Criar Novo Script (Main.shscripts)")) {
                    m_Functions.CreateScriptFile("Scripts/Main.shscripts");
                    m_CurrentEditingScript = "Scripts/Main.shscripts";
                    m_Functions.LoadScriptFile(m_CurrentEditingScript, m_ScriptBuffer);
                }
            } else {
                if (m_CurrentEditingScript.empty() || std::find(scripts.begin(), scripts.end(), m_CurrentEditingScript) == scripts.end()) {
                    m_CurrentEditingScript = scripts.front();
                    m_Functions.LoadScriptFile(m_CurrentEditingScript, m_ScriptBuffer);
                }

                // Script Selection Tabs
                ImGui::Text("Scripts:");
                ImGui::SameLine();
                for (const auto& s : scripts) {
                    bool isSelected = (s == m_CurrentEditingScript);
                    if (isSelected) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
                    }
                    if (ImGui::SmallButton(s.c_str())) {
                        m_CurrentEditingScript = s;
                        m_Functions.LoadScriptFile(m_CurrentEditingScript, m_ScriptBuffer);
                    }
                    if (isSelected) {
                        ImGui::PopStyleColor(2);
                    }
                    ImGui::SameLine();
                }
                ImGui::NewLine();
                ImGui::Separator();

                // Code Editor Preview Area
                ImGui::Text("Arquivo: %s", m_CurrentEditingScript.c_str());
                if (m_ScriptEditorLoadedPath != m_CurrentEditingScript) {
                    std::strncpy(m_ScriptEditorBuffer, m_ScriptBuffer.c_str(),
                                 sizeof(m_ScriptEditorBuffer) - 1);
                    m_ScriptEditorBuffer[sizeof(m_ScriptEditorBuffer) - 1] = '\0';
                    m_ScriptEditorLoadedPath = m_CurrentEditingScript;
                }

                float codeEditorH = std::max(60.0f * scale, contentSize.y - 120.0f * scale);
                ImGui::InputTextMultiline("##CodeEditorText", m_ScriptEditorBuffer,
                                          sizeof(m_ScriptEditorBuffer),
                                          ImVec2(-1.0f, codeEditorH), ImGuiInputTextFlags_AllowTabInput);

                if (ImGui::Button("Salvar Script")) {
                    m_Functions.SaveScriptFile(m_CurrentEditingScript, m_ScriptEditorBuffer);
                    m_ScriptBuffer = m_ScriptEditorBuffer;
                    SetModified(true);
                }
            }

            ImGui::EndChild();
            ImGui::PopStyleVar();
        } else if (m_WorkspaceMode == WorkspaceMode::Plugins) {
            // Workspace Mode: Plugins - grade de cards com abas de categoria.
            // Plugin = pacote .zip com plugin.json + .so C++ (arm64-v8a).
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * scale, 12.0f * scale));
            ImGui::BeginChild("##PluginsWorkspaceView", contentSize, false);

            struct PluginCard {
                std::string id;
                std::string name;
                std::string desc;
                std::string category; // "2D", "3D" ou "Ferramentas"
                std::string version;
                std::string downloadUrl;
                int motif;            // desenho vetorial do banner
            };
            // Catalogo online: a Engine le o plugins.json do site da Sharp.
            // Offline ou erro: usa a lista embutida abaixo.
            static const char* kPluginsCatalogUrl =
                "https://kivorny.github.io/sharpengine/plugins.json";
            static std::vector<PluginCard> s_OnlinePlugins;
            static std::mutex s_PluginsMutex;
            static std::atomic<int> s_PluginsState{0}; // 0 nao buscou, 1 buscando, 2 online, 3 offline
            auto startFetch = []() {
                int expected = s_PluginsState.load();
                if (expected == 1) return;
                s_PluginsState.store(1);
                std::thread([]() {
                    std::string json = Platform::AndroidAssetManager::FetchUrlText(kPluginsCatalogUrl);
                    std::vector<PluginCard> parsed;
                    auto field = [](const std::string& obj, const char* key) -> std::string {
                        std::string pat = std::string("\"") + key + "\"";
                        size_t k = obj.find(pat);
                        if (k == std::string::npos) return {};
                        size_t colon = obj.find(':', k + pat.size());
                        if (colon == std::string::npos) return {};
                        size_t q1 = obj.find('"', colon);
                        if (q1 == std::string::npos) return {};
                        std::string out;
                        for (size_t i = q1 + 1; i < obj.size(); ++i) {
                            if (obj[i] == '\\' && i + 1 < obj.size()) { out += obj[i + 1]; ++i; continue; }
                            if (obj[i] == '"') break;
                            out += obj[i];
                        }
                        return out;
                    };
                    size_t pos = json.find("\"plugins\"");
                    if (pos == std::string::npos) pos = 0;
                    while (true) {
                        size_t open = json.find('{', pos);
                        if (open == std::string::npos) break;
                        size_t close = json.find('}', open);
                        if (close == std::string::npos) break;
                        std::string obj = json.substr(open, close - open + 1);
                        pos = close + 1;
                        PluginCard card;
                        card.id = field(obj, "id");
                        card.name = field(obj, "name");
                        if (card.name.empty()) continue;
                        card.desc = field(obj, "description");
                        card.category = field(obj, "category");
                        card.version = field(obj, "version");
                        card.downloadUrl = field(obj, "downloadUrl");
                        card.motif = card.category == "2D" ? 0 : card.category == "3D" ? 1
                                   : (int)(parsed.size() % 3) + 2;
                        parsed.push_back(card);
                    }
                    if (!parsed.empty()) {
                        std::lock_guard<std::mutex> lock(s_PluginsMutex);
                        s_OnlinePlugins = parsed;
                        s_PluginsState.store(2);
                    } else {
                        s_PluginsState.store(3);
                    }
                }).detach();
            };
            if (s_PluginsState.load() == 0) startFetch();

            static const PluginCard builtinPlugins[] = {
                { "sharp-2d-tilemap", "Sharp 2D Tilemap", "Edicao de tilemaps e autotiles 2D.", "2D", "0.1.0", "", 0 },
                { "sharp-3d-material-pbr", "Sharp 3D Material PBR", "Materiais e iluminacao fisica para o 3D.", "3D", "0.1.0", "", 1 },
                { "sharp-audio-synthesis", "Sharp Audio Synthesis", "Sintetizador procedural de efeitos sonoros.", "Ferramentas", "0.1.0", "", 2 },
                { "sharp-network-multiplayer", "Sharp Network Multiplayer", "Sincronizacao multiplayer para jogos.", "Ferramentas", "0.1.0", "", 3 },
                { "sharp-joystick", "Sharp Joystick", "Joystick virtual para jogos exportados.", "Ferramentas", "0.1.0", "", 4 }
            };
            std::vector<PluginCard> plugins;
            {
                std::lock_guard<std::mutex> lock(s_PluginsMutex);
                if (s_PluginsState.load() == 2 && !s_OnlinePlugins.empty())
                    plugins = s_OnlinePlugins;
            }
            if (plugins.empty())
                plugins.assign(builtinPlugins, builtinPlugins + 5);
            const int pluginCount = (int)plugins.size();

            static bool s_InstalledScanned = false;
            static int s_PluginCategory = 0; // 0 Todos, 1 2D, 2 3D, 3 Ferramentas
            const char* categories[] = { "Todos", "2D", "3D", "Ferramentas" };
            ImDrawList* dl = ImGui::GetWindowDrawList();
            for (int c = 0; c < 4; ++c) {
                if (c > 0) ImGui::SameLine(0.0f, 28.0f * scale);
                bool active = (s_PluginCategory == c);
                ImVec2 tp = ImGui::GetCursorScreenPos();
                ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(0.922f,0.941f,0.973f,1.0f)
                                                             : ImVec4(0.50f,0.55f,0.64f,1.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0,0,0,0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0,0,0,0));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0,0,0,0));
                ImVec2 tsz = ImGui::CalcTextSize(categories[c]);
                if (ImGui::Button(categories[c], ImVec2(tsz.x + 8.0f*scale, 40.0f*scale)))
                    s_PluginCategory = c;
                ImGui::PopStyleColor(4);
                if (active) {
                    float uy = tp.y + 42.0f * scale;
                    dl->AddRectFilled(ImVec2(tp.x + 4.0f*scale, uy),
                                      ImVec2(tp.x + tsz.x + 4.0f*scale, uy + 3.0f*scale),
                                      IM_COL32(37, 99, 235, 255), 2.0f*scale);
                }
            }
            ImGui::Spacing();
            {
                int st = s_PluginsState.load();
                ImGui::TextDisabled("%s", st == 2 ? "Catalogo online do site da Sharp Engine"
                                        : st == 1 ? "Carregando catalogo do site..."
                                                  : "Sem conexao: mostrando catalogo embutido");
                ImGui::SameLine(0.0f, 18.0f * scale);
                if (ImGui::SmallButton("Atualizar")) { startFetch(); s_InstalledScanned = false; }
            }
            ImGui::Spacing();

            // Plugins instalados no projeto (pasta plugins/) e estado da instalacao.
            static std::vector<Plugins::InstalledPlugin> s_Installed;
            static std::string s_PluginStatus;
            static std::atomic<int> s_InstallState{0}; // 0 livre, 1 baixando
            auto rescanInstalled = [&]() {
                s_Installed = Plugins::ScanInstalled(m_CurrentProjectPath);
                for (auto& ip : s_Installed)
                    if (ip.enabled && !ip.loaded) Plugins::Load(ip);
                s_InstalledScanned = true;
            };
            if (!s_InstalledScanned) rescanInstalled();
            if (!s_PluginStatus.empty()) {
                ImGui::TextWrapped("%s", s_PluginStatus.c_str());
                ImGui::Spacing();
            }

            float availW = ImGui::GetContentRegionAvail().x;
            int cols = (int)(availW / (300.0f * scale));
            if (cols < 2) cols = 2; if (cols > 5) cols = 5;
            float gap = 16.0f * scale;
            float cardW = (availW - gap * (cols - 1)) / cols;
            float bannerH = cardW * 0.46f;
            float cardH = bannerH + 136.0f * scale;
            int col = 0;
            for (int i = 0; i < pluginCount; ++i) {
                if (s_PluginCategory != 0 && plugins[i].category != categories[s_PluginCategory])
                    continue;
                if (col > 0) ImGui::SameLine(0.0f, gap);
                ImVec2 cp = ImGui::GetCursorScreenPos();
                ImGui::PushID(i);
                ImGui::BeginChild("##PluginCard", ImVec2(cardW, cardH), false,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImDrawList* cdl = ImGui::GetWindowDrawList();
                ImVec2 cmin = cp, cmax(cp.x + cardW, cp.y + cardH);
                cdl->AddRectFilled(cmin, cmax, IM_COL32(16, 19, 27, 255), 14.0f*scale);
                cdl->AddRect(cmin, cmax, IM_COL32(52, 60, 78, 255), 14.0f*scale, 0, 1.5f*scale);
                // Banner vetorial (identidade Sharp, sem imagem externa)
                ImVec2 bmin = cmin, bmax(cp.x + cardW, cp.y + bannerH);
                cdl->PushClipRect(bmin, bmax, true);
                cdl->AddRectFilled(bmin, bmax, IM_COL32(8, 10, 16, 255));
                cdl->AddCircleFilled(ImVec2(bmax.x - cardW*0.12f, bmin.y + bannerH*0.15f),
                                     bannerH*0.85f, IM_COL32(37, 99, 235, 70));
                cdl->AddCircleFilled(ImVec2(bmin.x + cardW*0.10f, bmax.y),
                                     bannerH*0.55f, IM_COL32(96, 165, 250, 45));
                ImVec2 ctr((bmin.x+bmax.x)*0.5f, (bmin.y+bmax.y)*0.5f);
                float r = bannerH * 0.30f;
                const ImU32 silver = IM_COL32(235, 240, 248, 255);
                const ImU32 blue = IM_COL32(96, 165, 250, 255);
                const ImU32 deep = IM_COL32(37, 99, 235, 255);
                if (plugins[i].motif == 0) { // grade de tiles
                    for (int gy = -1; gy <= 1; ++gy) for (int gx = -2; gx <= 2; ++gx) {
                        ImVec2 t(ctr.x + gx*r*0.72f, ctr.y + gy*r*0.72f);
                        cdl->AddRectFilled(ImVec2(t.x-r*0.30f,t.y-r*0.30f), ImVec2(t.x+r*0.30f,t.y+r*0.30f),
                                           ((gx+gy)%2==0)?deep:IM_COL32(30,41,59,255), 4.0f*scale);
                    }
                } else if (plugins[i].motif == 1) { // esfera de material
                    cdl->AddCircleFilled(ctr, r, IM_COL32(30,41,59,255));
                    cdl->AddCircle(ctr, r, silver, 0, 3.0f*scale);
                    cdl->AddCircleFilled(ImVec2(ctr.x-r*0.35f, ctr.y-r*0.35f), r*0.28f, blue);
                    cdl->AddEllipse(ctr, ImVec2(r*1.25f, r*0.38f), blue, 0.0f, 0, 3.0f*scale);
                } else if (plugins[i].motif == 2) { // onda de audio
                    const float hs[] = {0.35f,0.7f,1.0f,0.55f,0.85f,0.4f,0.65f};
                    for (int b = 0; b < 7; ++b) {
                        float x = ctr.x + (b-3)*r*0.42f, h = r*hs[b];
                        cdl->AddRectFilled(ImVec2(x-r*0.11f,ctr.y-h), ImVec2(x+r*0.11f,ctr.y+h),
                                           b%2?silver:blue, r*0.11f);
                    }
                } else if (plugins[i].motif == 3) { // rede
                    ImVec2 pts[] = {ctr, ImVec2(ctr.x-r*1.3f,ctr.y-r*0.7f), ImVec2(ctr.x+r*1.3f,ctr.y-r*0.7f),
                                    ImVec2(ctr.x-r*1.1f,ctr.y+r*0.8f), ImVec2(ctr.x+r*1.1f,ctr.y+r*0.8f)};
                    for (int k = 1; k < 5; ++k) cdl->AddLine(ctr, pts[k], blue, 3.0f*scale);
                    for (int k = 0; k < 5; ++k) cdl->AddCircleFilled(pts[k], k?r*0.22f:r*0.30f, k?silver:deep);
                } else { // joystick
                    cdl->AddCircle(ctr, r*1.05f, silver, 0, 3.5f*scale);
                    cdl->AddCircleFilled(ImVec2(ctr.x+r*0.25f, ctr.y-r*0.15f), r*0.42f, deep);
                    cdl->AddCircleFilled(ImVec2(ctr.x+r*0.25f, ctr.y-r*0.15f), r*0.16f, blue);
                }
                cdl->PopClipRect();
                // Nome, descricao e estado honesto
                ImGui::SetCursorPos(ImVec2(14.0f*scale, bannerH + 10.0f*scale));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f,0.941f,0.973f,1.0f));
                ImGui::TextUnformatted(plugins[i].name.c_str());
                ImGui::PopStyleColor();
                ImGui::SetCursorPosX(14.0f*scale);
                ImGui::PushTextWrapPos(cardW - 14.0f*scale);
                ImGui::TextDisabled("%s", plugins[i].desc.c_str());
                ImGui::PopTextWrapPos();
                ImGui::SetCursorPos(ImVec2(14.0f*scale, cardH - 42.0f*scale));
                Plugins::InstalledPlugin* inst = nullptr;
                for (auto& ip : s_Installed)
                    if (ip.id == plugins[i].id) { inst = &ip; break; }
                if (inst) {
                    ImGui::TextColored(inst->loaded ? ImVec4(0.35f,0.9f,0.5f,1.0f)
                                                    : ImVec4(0.96f,0.65f,0.35f,1.0f),
                                       "%s", inst->loaded ? "Instalado - Ativo" : "Instalado");
                    ImGui::SameLine(0.0f, 10.0f*scale);
                    if (ImGui::Button(inst->enabled ? "Desativar" : "Ativar",
                                      ImVec2(100.0f*scale, 34.0f*scale))) {
                        bool en = !inst->enabled;
                        Plugins::SetEnabled(*inst, en);
                        if (en) Plugins::Load(*inst);
                        rescanInstalled();
                    }
                    if (!inst->loadError.empty())
                        ImGui::TextDisabled("%s", inst->loadError.c_str());
                } else if (!plugins[i].downloadUrl.empty()) {
                    bool busy = s_InstallState.load() == 1;
                    ImGui::BeginDisabled(busy);
                    if (ImGui::Button(busy ? "Baixando..." : "Baixar",
                                      ImVec2(110.0f*scale, 34.0f*scale))) {
                        s_InstallState.store(1);
                        s_PluginStatus = "Baixando " + plugins[i].name + "...";
                        std::string url = plugins[i].downloadUrl;
                        std::string proj = m_CurrentProjectPath;
                        std::thread([url, proj]() {
                            auto bytes = Platform::AndroidAssetManager::FetchUrlBytes(url);
                            std::string id;
                            std::string err = bytes.empty() ? "download falhou"
                                : Plugins::InstallFromZip(proj, bytes, id);
                            if (err.empty()) {
                                auto list = Plugins::ScanInstalled(proj);
                                for (auto& ip : list)
                                    if (ip.id == id) Plugins::Load(ip);
                                s_PluginStatus = "Plugin instalado e ativo. Toque em Atualizar.";
                            } else {
                                s_PluginStatus = "Erro ao instalar: " + err;
                            }
                            s_InstalledScanned = false;
                            s_InstallState.store(0);
                        }).detach();
                    }
                    ImGui::EndDisabled();
                } else {
                    ImGui::BeginDisabled(true);
                    ImGui::Button("Em breve", ImVec2(110.0f*scale, 34.0f*scale));
                    ImGui::EndDisabled();
                }
                ImGui::EndChild();
                ImGui::PopID();
                if (++col >= cols) { col = 0; ImGui::Spacing(); }
            }

            ImGui::EndChild();
            ImGui::PopStyleVar();
        } else if (m_WorkspaceMode == WorkspaceMode::AIAssistant) {
            // Workspace Mode: AIAssistant
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 10.0f * scale));
            ImGui::BeginChild("##AIAssistantWorkspaceView", contentSize, false);

            ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Assistente AI Sharp Engine");
            ImGui::Separator();
            ImGui::Spacing();

            // Chat history region
            float chatH = std::max(60.0f * scale, contentSize.y - 90.0f * scale);
            if (ImGui::BeginChild("##AIChatHistory", ImVec2(0.0f, chatH), true)) {
                for (const auto& msg : m_AIChatMessages) {
                    if (msg.first == "Você") {
                        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "[Você]: %s", msg.second.c_str());
                    } else {
                        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "[Sharp AI]: %s", msg.second.c_str());
                    }
                    ImGui::Spacing();
                }
            }
            ImGui::EndChild();

            ImGui::Spacing();

            // Prompt Input and Send Button
            float sendBtnW = 80.0f * scale;
            ImGui::PushItemWidth(contentSize.x - sendBtnW - 24.0f * scale);
            bool enterPressed = ImGui::InputTextWithHint("##AIPrompt", "Digite sua pergunta ou pedido para a IA...", m_AIPromptBuffer, sizeof(m_AIPromptBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::PopItemWidth();
            ImGui::SameLine();

            if (ImGui::Button("Enviar", ImVec2(sendBtnW, 0)) || enterPressed) {
                if (std::strlen(m_AIPromptBuffer) > 0) {
                    m_AIChatMessages.push_back({"Você", m_AIPromptBuffer});
                    std::string promptStr(m_AIPromptBuffer);
                    std::string aiResponse;
                    if (promptStr.find("script") != std::string::npos || promptStr.find("código") != std::string::npos) {
                        aiResponse = "Criei um exemplo de script em 'Scripts/' para sua cena com suporte a física e controle do jogador.";
                    } else if (promptStr.find("cena") != std::string::npos || promptStr.find("nó") != std::string::npos) {
                        aiResponse = "Analisei sua árvore de nós. Recomendo adicionar um Sprite2D com Collider2D para interações físicas.";
                    } else {
                        aiResponse = "Comando processado com sucesso pelo Assistente AI!";
                    }
                    m_AIChatMessages.push_back({"Sharp AI", aiResponse});
                    m_AIPromptBuffer[0] = '\0';
                }
            }

            ImGui::EndChild();
            ImGui::PopStyleVar();
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderBottomHub(const ImVec2& pos, const ImVec2& size, float scale) {
    ImGui::SetCursorScreenPos(pos);

    // Style the glued bottom hub panel
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.075f, 0.090f, 0.122f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 6.0f * scale));

    if (ImGui::BeginChild("##GluedBottomHubPanel", size, true, ImGuiWindowFlags_None)) {
        ImGuiIO& io = ImGui::GetIO();
        const float gripWidth = std::min(72.0f * scale, std::max(1.0f, size.x - 16.0f * scale));
        const ImVec2 gripPos(pos.x + (size.x - gripWidth) * 0.5f, pos.y + 2.0f * scale);
        ImGui::SetCursorScreenPos(gripPos);
        ImGui::InvisibleButton("##BottomHubResizeHeight", ImVec2(gripWidth, 20.0f * scale));
        if (ImGui::IsItemActive() && !ImGui::IsItemActivated()) {
            m_BottomHubHeight = size.y - io.MouseDelta.y;
        }
        ImDrawList* gripDrawList = ImGui::GetWindowDrawList();
        const float gripMidX = pos.x + size.x * 0.5f;
        const float gripY = pos.y + 12.0f * scale;
        const ImU32 gripColor = IM_COL32(37, 99, 235, 200);
        gripDrawList->AddLine(ImVec2(gripMidX - 18.0f * scale, gripY),
                              ImVec2(gripMidX + 18.0f * scale, gripY), gripColor, 2.0f * scale);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 8.0f * scale, pos.y + 28.0f * scale));

        // Hub Header with title and close button
        const char* title = "Painel Inferior";
        if (m_ActiveBottomTab == BottomBarTab::FileManagement) title = "Gerenciador de Arquivos";
        else if (m_ActiveBottomTab == BottomBarTab::Console) title = "Console & Logs";
        else if (m_ActiveBottomTab == BottomBarTab::Animation) title = "Editor de Animação";

        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "%s", title);
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 22.0f * scale);
        if (ImGui::SmallButton("X")) {
            m_ActiveBottomTab = BottomBarTab::None;
        }
        ImGui::Separator();
        ImGui::Spacing();

        // Single shared panel with switching UI depending on active tab
        if (m_ActiveBottomTab == BottomBarTab::FileManagement) {
            EnsureFileManagerIcons();
            static bool s_FileListView = false;

            const ImVec4 kSilver(0.922f, 0.941f, 0.973f, 1.0f);
            const ImVec4 kMuted(0.729f, 0.784f, 0.863f, 1.0f);
            const ImVec4 kEyeBlue(0.145f, 0.388f, 0.922f, 1.0f);
            const ImVec4 kLightBlue(0.376f, 0.647f, 0.980f, 1.0f);

            auto goUp = [&]() {
                size_t slashPos = m_CurrentFileBrowserPath.find_last_of("/\\");
                if (slashPos != std::string::npos) {
                    m_CurrentFileBrowserPath = m_CurrentFileBrowserPath.substr(0, slashPos);
                } else {
                    m_CurrentFileBrowserPath.clear();
                }
                m_SelectedBrowserItem.clear();
            };
            auto chip = [&](const char* label, const char* target) {
                const bool active = m_CurrentFileBrowserPath == target;
                ImGui::PushStyleColor(ImGuiCol_Button,
                    active ? kEyeBlue : ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                    active ? kLightBlue : ImVec4(0.086f, 0.106f, 0.157f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(1, 1, 1, 1) : kSilver);
                const float w = ImGui::CalcTextSize(label).x + 28.0f * scale;
                if (ImGui::Button(label, ImVec2(w, 34.0f * scale))) {
                    m_CurrentFileBrowserPath = target;
                    m_SelectedBrowserItem.clear();
                }
                ImGui::PopStyleColor(3);
            };

            // Breadcrumb: Projeto / pasta / subpasta (tocavel)
            if (!m_CurrentFileBrowserPath.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, kSilver);
                if (ImGui::Button("< Voltar", ImVec2(92.0f * scale, 34.0f * scale))) goUp();
                ImGui::PopStyleColor(2);
                ImGui::SameLine(0.0f, 12.0f * scale);
            }
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kLightBlue, "Projeto");
            if (m_CurrentFileBrowserPath.empty()) {
                ImGui::SameLine(0.0f, 6.0f * scale);
                ImGui::TextColored(kMuted, "/ raiz");
            } else {
                std::string acc;
                size_t start = 0;
                while (start <= m_CurrentFileBrowserPath.size()) {
                    size_t slash = m_CurrentFileBrowserPath.find('/', start);
                    std::string seg = m_CurrentFileBrowserPath.substr(
                        start, slash == std::string::npos ? std::string::npos : slash - start);
                    if (!acc.empty()) acc += "/";
                    acc += seg;
                    ImGui::SameLine(0.0f, 6.0f * scale);
                    ImGui::TextColored(kMuted, "/");
                    ImGui::SameLine(0.0f, 6.0f * scale);
                    ImGui::PushID(acc.c_str());
                    ImGui::PushStyleColor(ImGuiCol_Text, kSilver);
                    if (ImGui::SmallButton(seg.c_str())) {
                        m_CurrentFileBrowserPath = acc;
                        m_SelectedBrowserItem.clear();
                    }
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                    if (slash == std::string::npos) break;
                    start = slash + 1;
                }
            }

            // Busca + alternar grade/lista
            const float toggleW = 118.0f * scale;
            ImGui::SetNextItemWidth(std::max(120.0f * scale,
                ImGui::GetContentRegionAvail().x - toggleW - 10.0f * scale));
            ImGui::InputTextWithHint("##FileBrowserSearch", "Buscar arquivos e pastas...",
                                     m_FileBrowserSearch, sizeof(m_FileBrowserSearch));
            ImGui::SameLine(0.0f, 10.0f * scale);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, kSilver);
            if (ImGui::Button(s_FileListView ? "Grade" : "Lista",
                              ImVec2(toggleW, 0.0f))) {
                s_FileListView = !s_FileListView;
            }
            ImGui::PopStyleColor(2);

            chip("Raiz", "");
            ImGui::SameLine(0.0f, 8.0f * scale);
            chip("Assets", "Assets");
            ImGui::SameLine(0.0f, 8.0f * scale);
            chip("Scenes", "Scenes");
            ImGui::SameLine(0.0f, 8.0f * scale);
            chip("Scripts", "Scripts");

            auto entries = m_Functions.GetDirectoryEntries(m_CurrentFileBrowserPath);
            const auto lower = [](std::string value) {
                for (char& ch : value)
                    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                return value;
            };
            const std::string query = lower(m_FileBrowserSearch);
            entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const auto& entry) {
                return !query.empty() && lower(entry.name).find(query) == std::string::npos;
            }), entries.end());
            std::stable_sort(entries.begin(), entries.end(), [&](const auto& a, const auto& b) {
                if (a.isDirectory != b.isDirectory) return a.isDirectory;
                return lower(a.name) < lower(b.name);
            });
            ImGui::SameLine(0.0f, 14.0f * scale);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kMuted, "%zu itens", entries.size());

            auto openEntry = [&](const auto& entry) {
                m_SelectedBrowserItem = entry.relativePath;
                if (entry.isDirectory) {
                    m_CurrentFileBrowserPath = entry.relativePath;
                    m_SelectedBrowserItem.clear();
                } else if (IsModel3DFile(entry.name)) {
                    OpenMeshPreview(entry.relativePath);
                } else if (entry.name.size() >= 5 &&
                           entry.name.compare(entry.name.size() - 5, 5, ".shcn") == 0) {
                    OpenSceneInEditor(entry.relativePath);
                } else if (entry.name.rfind(".shscripts") != std::string::npos ||
                           entry.name.rfind(".cs") != std::string::npos) {
                    std::string content;
                    if (m_Functions.LoadScriptFile(entry.relativePath, content)) {
                        m_CurrentEditingScript = entry.relativePath;
                        m_ScriptBuffer = std::move(content);
                        m_ScriptEditorLoadedPath.clear();
                        SetWorkspaceMode(WorkspaceMode::Scripts);
                    } else {
                        m_Functions.AddLog("[ERROR] Não foi possível abrir o script: " +
                                           entry.relativePath);
                    }
                }
            };
            auto kindOf = [&](const auto& entry) -> std::string {
                if (entry.isDirectory) return "PASTA";
                if (IsModel3DFile(entry.name)) return "MODELO 3D";
                if (entry.name.size() >= 5 &&
                    entry.name.compare(entry.name.size() - 5, 5, ".shcn") == 0) return "CENA";
                if (entry.name.rfind(".shscripts") != std::string::npos) return "SCRIPT";
                if (entry.name.rfind(".png") != std::string::npos ||
                    entry.name.rfind(".jpg") != std::string::npos) return "IMAGEM";
                return "ARQUIVO";
            };
            auto sizeOf = [&](const auto& entry) -> std::string {
                if (entry.isDirectory) return "";
                char buf[32];
                if (entry.sizeBytes >= 1024 * 1024)
                    std::snprintf(buf, sizeof(buf), "%.1f MB",
                                  static_cast<double>(entry.sizeBytes) / 1048576.0);
                else if (entry.sizeBytes >= 1024)
                    std::snprintf(buf, sizeof(buf), "%.0f KB",
                                  static_cast<double>(entry.sizeBytes) / 1024.0);
                else
                    std::snprintf(buf, sizeof(buf), "%zu B", entry.sizeBytes);
                return buf;
            };

            ImGui::BeginChild("##FileManagerHubGrid", ImVec2(0, 0), false,
                              ImGuiWindowFlags_AlwaysVerticalScrollbar);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            if (entries.empty()) {
                ImGui::Spacing();
                ImGui::TextColored(kMuted, "%s", query.empty()
                    ? "Esta pasta está vazia."
                    : "Nada encontrado para essa busca.");
            } else if (s_FileListView) {
                const float rowH = 56.0f * scale;
                const float rowW = ImGui::GetContentRegionAvail().x;
                for (const auto& entry : entries) {
                    ImGui::PushID(entry.relativePath.c_str());
                    ImVec2 p = ImGui::GetCursorScreenPos();
                    bool clicked = ImGui::InvisibleButton("##ItemRowBtn", ImVec2(rowW, rowH));
                    bool hovered = ImGui::IsItemHovered();
                    bool isSelected = (m_SelectedBrowserItem == entry.relativePath);
                    if (clicked) openEntry(entry);
                    dl->AddRectFilled(p, ImVec2(p.x + rowW, p.y + rowH),
                        isSelected ? IM_COL32(13, 27, 56, 255)
                                   : (hovered ? IM_COL32(18, 24, 38, 255) : IM_COL32(8, 10, 16, 255)),
                        10.0f * scale);
                    dl->AddRect(p, ImVec2(p.x + rowW, p.y + rowH),
                        isSelected ? IM_COL32(37, 99, 235, 255) : IM_COL32(48, 58, 74, 200),
                        10.0f * scale, 0, isSelected ? 1.6f * scale : 1.0f * scale);
                    if (isSelected)
                        dl->AddRectFilled(p, ImVec2(p.x + 4.0f * scale, p.y + rowH),
                                          IM_COL32(37, 99, 235, 255), 2.0f * scale);
                    ImTextureID iconID = entry.isDirectory ? m_FolderIconID
                        : (IsModel3DFile(entry.name) ? m_Model3DIconID : m_FileIconID);
                    const float ic = 36.0f * scale;
                    if (iconID != 0)
                        dl->AddImage(iconID, ImVec2(p.x + 12.0f * scale, p.y + (rowH - ic) * 0.5f),
                                     ImVec2(p.x + 12.0f * scale + ic, p.y + (rowH + ic) * 0.5f));
                    dl->AddText(ImVec2(p.x + 60.0f * scale, p.y + 10.0f * scale),
                                IM_COL32(235, 240, 248, 255), entry.name.c_str());
                    std::string meta = kindOf(entry);
                    std::string sz = sizeOf(entry);
                    if (!sz.empty()) meta += "  -  " + sz;
                    dl->AddText(ImVec2(p.x + 60.0f * scale, p.y + 32.0f * scale),
                                IM_COL32(186, 200, 220, 255), meta.c_str());
                    if (entry.isDirectory) {
                        const char* arrow = ">";
                        ImVec2 as = ImGui::CalcTextSize(arrow);
                        dl->AddText(ImVec2(p.x + rowW - as.x - 16.0f * scale,
                                           p.y + (rowH - as.y) * 0.5f),
                                    IM_COL32(96, 165, 250, 255), arrow);
                    }
                    ImGui::PopID();
                    ImGui::Spacing();
                }
            } else {
                float availWidth = ImGui::GetContentRegionAvail().x;
                float cardWidth = std::clamp(availWidth / 3.2f, 118.0f * scale, 158.0f * scale);
                float cardHeight = 132.0f * scale;
                float iconSize = 50.0f * scale;
                const float cardGap = 10.0f * scale;
                int columns = std::max(1, static_cast<int>((availWidth + cardGap) / (cardWidth + cardGap)));
                int itemIndex = 0;
                for (const auto& entry : entries) {
                    if (itemIndex > 0 && (itemIndex % columns) != 0)
                        ImGui::SameLine(0.0f, cardGap);
                    ImGui::PushID(entry.relativePath.c_str());
                    ImVec2 p = ImGui::GetCursorScreenPos();
                    bool clicked = ImGui::InvisibleButton("##ItemCardBtn", ImVec2(cardWidth, cardHeight));
                    bool hovered = ImGui::IsItemHovered();
                    bool isSelected = (m_SelectedBrowserItem == entry.relativePath);
                    if (clicked) openEntry(entry);
                    dl->AddRectFilled(p, ImVec2(p.x + cardWidth, p.y + cardHeight),
                        isSelected ? IM_COL32(13, 27, 56, 255)
                                   : (hovered ? IM_COL32(18, 24, 38, 255) : IM_COL32(8, 10, 16, 255)),
                        12.0f * scale);
                    dl->AddRect(p, ImVec2(p.x + cardWidth, p.y + cardHeight),
                        isSelected ? IM_COL32(37, 99, 235, 255) : IM_COL32(48, 58, 74, 200),
                        12.0f * scale, 0, isSelected ? 1.6f * scale : 1.0f * scale);
                    if (isSelected)
                        dl->AddRectFilled(p, ImVec2(p.x + cardWidth, p.y + 4.0f * scale),
                                          IM_COL32(37, 99, 235, 255), 2.0f * scale);
                    ImTextureID iconID = entry.isDirectory ? m_FolderIconID
                        : (IsModel3DFile(entry.name) ? m_Model3DIconID : m_FileIconID);
                    float iconX = p.x + (cardWidth - iconSize) * 0.5f;
                    float iconY = p.y + 12.0f * scale;
                    if (iconID != 0) {
                        dl->AddImage(iconID, ImVec2(iconX, iconY),
                                     ImVec2(iconX + iconSize, iconY + iconSize));
                    } else if (entry.isDirectory) {
                        dl->AddRectFilled(ImVec2(iconX, iconY + 8.0f * scale),
                                          ImVec2(iconX + iconSize, iconY + iconSize),
                                          IM_COL32(37, 99, 235, 255), 6.0f * scale);
                    } else {
                        dl->AddRectFilled(ImVec2(iconX + 8.0f * scale, iconY),
                                          ImVec2(iconX + iconSize - 8.0f * scale, iconY + iconSize),
                                          IM_COL32(235, 240, 248, 255), 4.0f * scale);
                    }
                    const float labelY = p.y + cardHeight - 52.0f * scale;
                    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                                ImVec2(p.x + 10.0f * scale, labelY),
                                IM_COL32(235, 240, 248, 255), entry.name.c_str(),
                                nullptr, cardWidth - 20.0f * scale);
                    std::string meta = kindOf(entry);
                    std::string sz = sizeOf(entry);
                    if (!sz.empty()) meta += "  -  " + sz;
                    dl->AddText(ImVec2(p.x + 10.0f * scale, labelY + 20.0f * scale),
                                entry.isDirectory ? IM_COL32(96, 165, 250, 255)
                                                  : IM_COL32(186, 200, 220, 255),
                                meta.c_str());
                    ImGui::PopID();
                    itemIndex++;
                    if (itemIndex % columns == 0) ImGui::Spacing();
                }
            }
            ImGui::EndChild();
        } else if (m_ActiveBottomTab == BottomBarTab::Console) {
            const auto& logs = m_Functions.GetLogs();
            if (logs.empty()) {
                ImGui::TextDisabled("Nenhuma mensagem de log.");
            } else {
                for (const auto& log : logs) {
                    if (log.find("[ERRO]") != std::string::npos || log.find("[ERROR]") != std::string::npos) {
                        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", log.c_str());
                    } else if (log.find("[WARN]") != std::string::npos) {
                        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", log.c_str());
                    } else {
                        ImGui::TextUnformatted(log.c_str());
                    }
                }
            }
        } else if (m_ActiveBottomTab == BottomBarTab::Animation) {
            // Painel de Animação: keyframes reais no node Animacao
            // (salvam no .shcn como KEYFRAME). O node anima o pai
            // dele; scrub e play aplicam a transformacao interpolada
            // no alvo aqui no editor.
            const ImVec4 kSilver(0.922f, 0.941f, 0.973f, 1.0f);
            const ImVec4 kMuted(0.729f, 0.784f, 0.863f, 1.0f);
            const ImVec4 kEyeBlue(0.145f, 0.388f, 0.922f, 1.0f);
            const ImVec4 kLightBlue(0.376f, 0.647f, 0.980f, 1.0f);
            static float s_AnimTime = 0.0f;      // segundos
            static bool s_AnimPlaying = false;
            static int s_SelectedKey = -1;
            static uint32_t s_AnimNodeId = 0;
            // Painel FIXO no ultimo node de Animacao selecionado:
            // selecionar outros nodes nao troca nem fecha a
            // timeline; so outro node de Animacao assume o painel.
            // Mensagem so quando nenhum foi selecionado ainda ou o
            // node ativo foi excluido (nao existe mais na cena).
            auto currentSelected = m_Functions.GetSelectedNode();
            if (currentSelected && currentSelected->type == "Animacao" &&
                currentSelected->id != s_AnimNodeId) {
                s_AnimNodeId = currentSelected->id;
                s_SelectedKey = -1;
                s_AnimTime = 0.0f;
                s_AnimPlaying = false;
            }
            auto animRoot = m_Functions.GetRootNode();
            auto selected = (animRoot && s_AnimNodeId != 0)
                ? animRoot->FindById(s_AnimNodeId) : nullptr;
            if (selected && selected->type != "Animacao") selected = nullptr;
            if (!selected) s_AnimNodeId = 0;
            const bool animSelected = selected != nullptr;
            // Duracao vem do node de Animacao ativo no painel.
            const float kAnimDuration = animSelected
                ? std::clamp(selected->animDuration, 0.1f, 120.0f) : 5.0f;
            auto animTarget = animSelected
                ? Functions::AnimTargetOf(selected) : nullptr;
            if (s_AnimPlaying && animSelected) {
                s_AnimTime += io.DeltaTime;
                if (s_AnimTime >= kAnimDuration) {
                    if (selected->animLoop) {
                        s_AnimTime = 0.0f;
                    } else {
                        s_AnimTime = kAnimDuration;
                        s_AnimPlaying = false;
                    }
                }
            }
            if (s_AnimPlaying && animSelected)
                Functions::ApplyAnimationAt(selected, s_AnimTime);
            if (!animSelected) {
                // Mesmo painel de Animacao, conteudo trocado: sem node de
                // Animacao selecionado a timeline/transporte/tracks somem
                // e aparece SO esta mensagem, centrada na area do painel.
                // Nenhum painel/hub novo e criado.
                s_AnimPlaying = false;
                const ImVec2 avail = ImGui::GetContentRegionAvail();
                const char* msg1 = "Selecione um node de Animação";
                const char* msg2 = "Crie um node Animação na árvore (2D ou 3D) e selecione ele.";
                const char* msg3 = "Ele fica ativo aqui até selecionar outro node de Animação.";
                ImFont* font = ImGui::GetFont();
                const float titleSize = ImGui::GetFontSize() * 1.7f;
                const float subSize = ImGui::GetFontSize() * 1.1f;
                const ImVec2 ts1 = font->CalcTextSizeA(titleSize, 1000000.0f, 0.0f, msg1);
                const ImVec2 ts2 = font->CalcTextSizeA(subSize, 1000000.0f, 0.0f, msg2);
                const ImVec2 ts3 = font->CalcTextSizeA(subSize, 1000000.0f, 0.0f, msg3);
                const float gap = 14.0f * scale;
                const float lineGap = 6.0f * scale;
                const float totalH = ts1.y + gap + ts2.y + lineGap + ts3.y;
                const ImVec2 start = ImGui::GetCursorScreenPos();
                const float topY = start.y + std::max(0.0f, (avail.y - totalH) * 0.5f);
                ImDrawList* msgDl = ImGui::GetWindowDrawList();
                msgDl->AddText(font, titleSize,
                               ImVec2(start.x + std::max(0.0f, (avail.x - ts1.x) * 0.5f), topY),
                               IM_COL32(235, 240, 248, 255), msg1);
                msgDl->AddText(font, subSize,
                               ImVec2(start.x + std::max(0.0f, (avail.x - ts2.x) * 0.5f),
                                      topY + ts1.y + gap),
                               IM_COL32(186, 200, 220, 255), msg2);
                msgDl->AddText(font, subSize,
                               ImVec2(start.x + std::max(0.0f, (avail.x - ts3.x) * 0.5f),
                                      topY + ts1.y + gap + ts2.y + lineGap),
                               IM_COL32(186, 200, 220, 255), msg3);
                ImGui::Dummy(avail);
            } else {

            // Barra: play / pause / stop + tempo + node selecionado
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float btn = 48.0f * scale;
            auto transportBtn = [&](const char* id, int kind, bool active) {
                ImVec2 p = ImGui::GetCursorScreenPos();
                bool clicked = ImGui::InvisibleButton(id, ImVec2(btn, btn));
                bool hovered = ImGui::IsItemHovered();
                dl->AddRectFilled(p, ImVec2(p.x + btn, p.y + btn),
                    active ? IM_COL32(13, 27, 56, 255)
                           : (hovered ? IM_COL32(18, 24, 38, 255) : IM_COL32(8, 10, 16, 255)),
                    10.0f * scale);
                dl->AddRect(p, ImVec2(p.x + btn, p.y + btn),
                    active ? IM_COL32(37, 99, 235, 255) : IM_COL32(48, 58, 74, 200),
                    10.0f * scale, 0, active ? 1.6f * scale : 1.0f * scale);
                const ImVec2 c(p.x + btn * 0.5f, p.y + btn * 0.5f);
                const float r = btn * 0.22f;
                if (kind == 0) { // play: triangulo
                    dl->AddTriangleFilled(ImVec2(c.x - r * 0.7f, c.y - r),
                                          ImVec2(c.x - r * 0.7f, c.y + r),
                                          ImVec2(c.x + r, c.y),
                                          IM_COL32(96, 165, 250, 255));
                } else if (kind == 1) { // pause: duas barras
                    dl->AddRectFilled(ImVec2(c.x - r, c.y - r),
                                      ImVec2(c.x - r * 0.25f, c.y + r),
                                      IM_COL32(235, 240, 248, 255), 2.0f * scale);
                    dl->AddRectFilled(ImVec2(c.x + r * 0.25f, c.y - r),
                                      ImVec2(c.x + r, c.y + r),
                                      IM_COL32(235, 240, 248, 255), 2.0f * scale);
                } else { // stop: quadrado
                    dl->AddRectFilled(ImVec2(c.x - r * 0.85f, c.y - r * 0.85f),
                                      ImVec2(c.x + r * 0.85f, c.y + r * 0.85f),
                                      IM_COL32(235, 240, 248, 255), 3.0f * scale);
                }
                return clicked;
            };
            if (transportBtn("##AnimPlay", 0, s_AnimPlaying)) {
                if (s_AnimTime >= kAnimDuration) s_AnimTime = 0.0f;
                s_AnimPlaying = true;
            }
            ImGui::SameLine(0.0f, 8.0f * scale);
            if (transportBtn("##AnimPause", 1, !s_AnimPlaying && s_AnimTime > 0.0f))
                s_AnimPlaying = false;
            ImGui::SameLine(0.0f, 8.0f * scale);
            if (transportBtn("##AnimStop", 2, false)) {
                s_AnimPlaying = false;
                s_AnimTime = 0.0f;
                Functions::ApplyAnimationAt(selected, 0.0f);
            }
            ImGui::SameLine(0.0f, 16.0f * scale);
            ImGui::BeginGroup();
            char timeBuf[64];
            std::snprintf(timeBuf, sizeof(timeBuf), "%.2fs / %.2fs",
                          s_AnimTime, kAnimDuration);
            ImGui::TextColored(kSilver, "%s", timeBuf);
            if (selected) {
                ImGui::TextColored(kLightBlue, "Animação ativa: %s", selected->name.c_str());
                ImGui::SameLine(0.0f, 8.0f * scale);
                ImGui::TextColored(kMuted, "anima: %s",
                    animTarget ? animTarget->name.c_str() : "-");
            } else {
                ImGui::TextColored(kMuted, "Selecione um node");
            }
            ImGui::EndGroup();

            // + Keyframe captura a transformacao atual do alvo no
            // tempo do playhead. Excluir remove o keyframe
            // selecionado (losango clicado na timeline).
            const float addW = 170.0f * scale;
            const float delW = 190.0f * scale;
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - addW - delW - 8.0f * scale));
            if (ImGui::Button("+ Keyframe", ImVec2(addW, btn)) && animTarget) {
                Functions::AnimKeyframe key;
                key.time = s_AnimTime;
                for (int i = 0; i < 3; ++i) {
                    key.position[i] = animTarget->position[i];
                    key.rotation[i] = animTarget->rotation[i];
                    key.scale[i] = animTarget->scale[i];
                }
                auto& keys = selected->animKeyframes;
                auto existing = std::find_if(keys.begin(), keys.end(),
                    [&](const Functions::AnimKeyframe& k) {
                        return std::abs(k.time - key.time) < 0.01f;
                    });
                if (existing != keys.end()) {
                    *existing = key;
                    s_SelectedKey = static_cast<int>(existing - keys.begin());
                } else {
                    keys.push_back(key);
                    std::sort(keys.begin(), keys.end(),
                        [](const Functions::AnimKeyframe& a,
                           const Functions::AnimKeyframe& b) {
                            return a.time < b.time;
                        });
                    s_SelectedKey = static_cast<int>(
                        std::find_if(keys.begin(), keys.end(),
                            [&](const Functions::AnimKeyframe& k) {
                                return std::abs(k.time - key.time) < 0.01f;
                            }) - keys.begin());
                }
                m_IsModified = true;
            }
            ImGui::SameLine(0.0f, 8.0f * scale);
            const bool hasSelectedKey = s_SelectedKey >= 0 &&
                s_SelectedKey < static_cast<int>(selected->animKeyframes.size());
            if (!hasSelectedKey) ImGui::BeginDisabled();
            if (ImGui::Button("Excluir keyframe", ImVec2(delW, btn)) && hasSelectedKey) {
                selected->animKeyframes.erase(
                    selected->animKeyframes.begin() + s_SelectedKey);
                s_SelectedKey = -1;
                m_IsModified = true;
            }
            if (!hasSelectedKey) ImGui::EndDisabled();

            ImGui::Spacing();

            // Timeline: rotulos a esquerda, regua + tracks a direita.
            const float labelW = 130.0f * scale;
            const float rulerH = 30.0f * scale;
            const float trackH = 36.0f * scale;
            const char* trackNames[3] = {"Posição", "Rotação", "Escala"};
            const ImVec2 tlPos = ImGui::GetCursorScreenPos();
            const float tlW = ImGui::GetContentRegionAvail().x;
            const float tlH = rulerH + trackH * 3.0f;
            const float laneX = tlPos.x + labelW;
            const float laneW = std::max(60.0f * scale, tlW - labelW);
            auto timeToX = [&](float t) {
                return laneX + laneW * (t / kAnimDuration);
            };

            // Fundo e separadores
            dl->AddRectFilled(tlPos, ImVec2(tlPos.x + tlW, tlPos.y + tlH),
                              IM_COL32(5, 7, 12, 255), 10.0f * scale);
            dl->AddRect(tlPos, ImVec2(tlPos.x + tlW, tlPos.y + tlH),
                        IM_COL32(48, 58, 74, 200), 10.0f * scale);
            dl->AddLine(ImVec2(laneX, tlPos.y), ImVec2(laneX, tlPos.y + tlH),
                        IM_COL32(48, 58, 74, 200), 1.0f * scale);
            dl->AddLine(ImVec2(tlPos.x, tlPos.y + rulerH),
                        ImVec2(tlPos.x + tlW, tlPos.y + rulerH),
                        IM_COL32(48, 58, 74, 200), 1.0f * scale);
            for (int i = 0; i < 3; ++i) {
                const float y = tlPos.y + rulerH + trackH * static_cast<float>(i);
                if (i > 0)
                    dl->AddLine(ImVec2(tlPos.x, y), ImVec2(tlPos.x + tlW, y),
                                IM_COL32(27, 34, 48, 255), 1.0f * scale);
                const ImVec2 ts = ImGui::CalcTextSize(trackNames[i]);
                dl->AddText(ImVec2(tlPos.x + 14.0f * scale,
                                   y + (trackH - ts.y) * 0.5f),
                            selected ? IM_COL32(235, 240, 248, 255)
                                     : IM_COL32(186, 200, 220, 255),
                            trackNames[i]);
            }

            // Regua: segundos inteiros com rotulo, meios segundos sem.
            for (int half = 0; half <= static_cast<int>(kAnimDuration * 2.0f + 0.5f); ++half) {
                const float t = static_cast<float>(half) * 0.5f;
                const float x = timeToX(t);
                const bool whole = (half % 2 == 0);
                dl->AddLine(ImVec2(x, tlPos.y + rulerH),
                            ImVec2(x, tlPos.y + tlH),
                            whole ? IM_COL32(27, 34, 48, 255)
                                  : IM_COL32(16, 20, 30, 255),
                            1.0f * scale);
                dl->AddLine(ImVec2(x, tlPos.y + rulerH - (whole ? 10.0f : 6.0f) * scale),
                            ImVec2(x, tlPos.y + rulerH),
                            IM_COL32(186, 200, 220, 255), 1.0f * scale);
                if (whole) {
                    char secBuf[16];
                    std::snprintf(secBuf, sizeof(secBuf), "%ds", half / 2);
                    const ImVec2 ts = ImGui::CalcTextSize(secBuf);
                    const float tx = std::clamp(x - ts.x * 0.5f, laneX + 2.0f * scale,
                                                tlPos.x + tlW - ts.x - 2.0f * scale);
                    dl->AddText(ImVec2(tx, tlPos.y + 4.0f * scale),
                                IM_COL32(186, 200, 220, 255), secBuf);
                }
            }

            if (selected->animKeyframes.empty()) {
                const char* emptyText = "Sem keyframes - posicione o alvo e toque em + Keyframe";
                const ImVec2 ets = ImGui::CalcTextSize(emptyText);
                dl->AddText(ImVec2(laneX + (laneW - ets.x) * 0.5f,
                                   tlPos.y + rulerH + (trackH * 3.0f - ets.y) * 0.5f),
                            IM_COL32(186, 200, 220, 255), emptyText);
            }
            // Losangos dos keyframes nas tres tracks (o keyframe
            // guarda posicao+rotacao+escala juntas).
            for (int ki = 0; ki < static_cast<int>(selected->animKeyframes.size()); ++ki) {
                const float kx = timeToX(selected->animKeyframes[ki].time);
                const bool isSel = ki == s_SelectedKey;
                const float r = (isSel ? 11.0f : 8.0f) * scale;
                for (int tr = 0; tr < 3; ++tr) {
                    const float cy = tlPos.y + rulerH + trackH * (tr + 0.5f);
                    dl->AddQuadFilled(ImVec2(kx, cy - r), ImVec2(kx + r, cy),
                                      ImVec2(kx, cy + r), ImVec2(kx - r, cy),
                                      isSel ? IM_COL32(96, 165, 250, 255)
                                            : IM_COL32(37, 99, 235, 255));
                    if (isSel)
                        dl->AddQuad(ImVec2(kx, cy - r), ImVec2(kx + r, cy),
                                    ImVec2(kx, cy + r), ImVec2(kx - r, cy),
                                    IM_COL32(235, 240, 248, 255), 2.0f * scale);
                }
            }

            // Playhead arrastavel (area de toque = regua + tracks)
            ImGui::SetCursorScreenPos(ImVec2(laneX, tlPos.y));
            ImGui::InvisibleButton("##AnimTimelineScrub", ImVec2(laneW, tlH));
            if (ImGui::IsItemClicked()) {
                // Toque perto de um losango seleciona o keyframe e
                // pula o playhead para o tempo dele.
                int nearest = -1;
                float nearestDist = 24.0f * scale;
                for (int ki = 0; ki < static_cast<int>(selected->animKeyframes.size()); ++ki) {
                    const float dist = std::abs(
                        timeToX(selected->animKeyframes[ki].time) - io.MousePos.x);
                    if (dist < nearestDist) { nearestDist = dist; nearest = ki; }
                }
                if (nearest >= 0) {
                    s_SelectedKey = nearest;
                    s_AnimTime = selected->animKeyframes[nearest].time;
                    s_AnimPlaying = false;
                    Functions::ApplyAnimationAt(selected, s_AnimTime);
                }
            }
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const float frac = std::clamp(
                    (io.MousePos.x - laneX) / laneW, 0.0f, 1.0f);
                s_AnimTime = frac * kAnimDuration;
                s_AnimPlaying = false;
                Functions::ApplyAnimationAt(selected, s_AnimTime);
            }
            const float headX = timeToX(s_AnimTime);
            dl->AddLine(ImVec2(headX, tlPos.y), ImVec2(headX, tlPos.y + tlH),
                        IM_COL32(37, 99, 235, 255), 2.0f * scale);
            dl->AddTriangleFilled(
                ImVec2(headX - 7.0f * scale, tlPos.y),
                ImVec2(headX + 7.0f * scale, tlPos.y),
                ImVec2(headX, tlPos.y + 12.0f * scale),
                IM_COL32(96, 165, 250, 255));
            ImGui::SetCursorScreenPos(ImVec2(tlPos.x, tlPos.y + tlH + 6.0f * scale));
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
            } // fim: node de Animacao selecionado
            (void)kEyeBlue;
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

// ════════════════════════════════════════════════════════════════
//  Preview 3D de arquivo do gerenciador de arquivos
// ════════════════════════════════════════════════════════════════

void EditorView::OpenMeshPreview(const std::string& relativePath) {
    if (m_PreviewMeshPath == relativePath && m_ShowMeshPreview) return; // já aberto

    if (m_PreviewTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_PreviewTextureID);
        m_PreviewTextureID = 0;
    }
    m_PreviewRenderer.reset();
    m_PreviewFramebuffer.reset();
    m_PreviewDepthBuffer.reset();
    m_PreviewTexture.reset();
    m_PreviewMeshResource.reset();
    m_PreviewMeshPath   = relativePath;
    m_PreviewPartNames.clear();
    m_ShowMeshPreview   = true;
    m_PreviewMeshLoaded = false;
    m_PreviewMeshError  = false;
    m_PreviewErrorMessage.clear();
    m_PreviewMaterialWarning.clear();
    m_PreviewDiffuseTexture.clear();
    m_PreviewDiffuseTextureExists = false;
    m_PreviewMaterialCount = 0;
    m_PreviewHasMaterials = false;
    m_PreviewFileSize = 0;
    m_MeshLoadFailures.erase(relativePath);
    m_PreviewBounds = Geometry::Mesh3D::Bounds{};
    m_PreviewFrameWidth = 0;
    m_PreviewFrameHeight = 0;
    m_PreviewMeshScale = 1.0f;
    m_PreviewRotation = 0.0f;
    ResetPreviewView();
    if (const auto cached = m_MeshCache.find(relativePath); cached != m_MeshCache.end()) {
        ApplyPreviewMeshResult(cached->second);
    }
    m_OpenMeshPreviewPopupRequested = true;
    m_Functions.AddLog("[INFO] Pré-visualização do modelo: " + relativePath);
    // Mesh carregada de forma lazy no primeiro frame de RenderMeshPreviewModal
}

void EditorView::CloseMeshPreview() {
    // Fechar a prévia não altera nada na cena: nenhum nó é criado,
    // nenhuma cena é criada e nada é salvo. Só limpa o estado da prévia.
    m_ShowMeshPreview   = false;
    m_OpenMeshPreviewPopupRequested = false;
    m_PreviewMeshLoaded = false;
    m_PreviewMeshResource.reset();
    m_PreviewMeshPath.clear();
    m_PreviewPartNames.clear();
    m_PreviewMeshError = false;
    m_PreviewErrorMessage.clear();
    m_PreviewMaterialWarning.clear();
    m_PreviewDiffuseTexture.clear();
    if (m_PreviewTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_PreviewTextureID);
        m_PreviewTextureID = 0;
    }
    m_PreviewRenderer.reset();
    m_PreviewFramebuffer.reset();
    m_PreviewDepthBuffer.reset();
    m_PreviewTexture.reset();
}

void EditorView::ResetPreviewView() {
    m_PreviewUserYaw = 0.0f;
    m_PreviewUserPitch = 0.0f;
    m_PreviewZoom = 1.0f;
    m_PreviewAutoRotate = true;
}

//  Prévia 3D: estúdio escuro, sem céu atmosférico.
//
//  O céu antigo (DrawSky com sol e raios) deixava o fundo claro e
//  estourado no celular e competia com o modelo. Aqui o fundo é um
//  cinza-azulado escuro fixo com uma grade no chão, como no editor:
//  o modelo é o assunto, em qualquer aparelho. O modelo fica apoiado
//  no chão (base da bbox em y=0) e a câmera é posicionada pela
//  distância que enquadra o modelo inteiro, então ele nunca nasce
//  minúsculo nem cortado, não importa a escala do .obj.
void EditorView::RenderMeshPreview(int width, int height) {
    width = std::clamp(width, 64, 640);
    height = std::clamp(height, 48, 480);
    if (!m_PreviewFramebuffer || width != m_PreviewFrameWidth || height != m_PreviewFrameHeight) {
        if (m_PreviewTextureID != 0) {
            ImGuiSoftwareRenderer::UnregisterTexture(m_PreviewTextureID);
            m_PreviewTextureID = 0;
        }
        m_PreviewRenderer.reset();
        m_PreviewFramebuffer = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color::Black);
        m_PreviewDepthBuffer = std::make_shared<Renderer::DepthBuffer>(width, height);
        m_PreviewRenderer = std::make_unique<Renderer::SoftwareRenderer3D>(
            m_PreviewFramebuffer, m_PreviewDepthBuffer);
        // Fundo escuro desde o primeiro frame (antes era branco 255).
        std::vector<uint8_t> dark(static_cast<size_t>(width * height * 4), 255);
        for (size_t i = 0; i + 3 < dark.size(); i += 4) {
            dark[i] = 13; dark[i + 1] = 18; dark[i + 2] = 26; dark[i + 3] = 255;
        }
        m_PreviewTexture = std::make_shared<Renderer::Texture2D>(
            width, height, std::move(dark));
        m_PreviewTextureID = ImGuiSoftwareRenderer::RegisterTexture(m_PreviewTexture);
        m_PreviewFrameWidth = width;
        m_PreviewFrameHeight = height;

        // Enquadramento a partir da bbox: o modelo é normalizado para
        // ~2.4 unidades na maior dimensão e apoiado no chão.
        m_PreviewBounds = m_PreviewMeshResource->mesh.ComputeBounds();
        m_PreviewMeshCenter = m_PreviewBounds.center;
        m_PreviewMeshScale = 2.4f / m_PreviewBounds.largestExtent;
    }

    if (m_PreviewAutoRotate) {
        m_PreviewRotation += std::max(m_FrameDeltaTime, 0.0f) * 0.45f;
    }

    // Câmera orbital: alvo no centro do modelo apoiado no chão.
    const float scaledHeight = m_PreviewBounds.extent.y * m_PreviewMeshScale;
    const float scaledWidth = std::max(m_PreviewBounds.extent.x, m_PreviewBounds.extent.z) * m_PreviewMeshScale;
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    const float halfFovTan = std::tan(1.04719755f * 0.5f); // Camera3D fov 60°
    const float fitHeight = (scaledHeight * 0.5f) / halfFovTan;
    const float fitWidth = (scaledWidth * 0.5f) / (halfFovTan * aspect);
    const float distance = std::max(fitHeight, fitWidth) * 1.35f / m_PreviewZoom;

    const float yaw = m_PreviewRotation + m_PreviewUserYaw;
    const float pitch = std::clamp(0.35f + m_PreviewUserPitch, -0.15f, 1.1f);
    const Math::Vector3 target(0.0f, scaledHeight * 0.5f, 0.0f);
    const Math::Vector3 offset(
        std::sin(yaw) * std::cos(pitch),
        std::sin(pitch),
        std::cos(yaw) * std::cos(pitch));
    Renderer::Camera3D camera;
    camera.position = target + offset * distance;
    camera.target = target;
    camera.aspectRatio = aspect;
    camera.farPlane = 100.0f;

    m_PreviewRenderer->ClearSky();
    m_PreviewRenderer->SetLightDirection(Math::Vector3(-0.45f, -0.8f, -0.5f));
    m_PreviewRenderer->SetLightColor(Renderer::Color(1.0f, 0.91f, 0.78f, 1.0f));
    m_PreviewRenderer->SetAmbientIntensity(0.38f);
    m_PreviewRenderer->SetDiffuseStrength(0.9f);
    m_PreviewRenderer->SetSpecularStrength(0.35f);
    m_PreviewRenderer->SetShininess(32.0f);
    m_PreviewRenderer->SetToneMappingEnabled(true);
    m_PreviewRenderer->SetGammaCorrectionEnabled(true);
    m_PreviewRenderer->SetExposure(0.95f);
    m_PreviewRenderer->Clear(Renderer::Color(0.05f, 0.07f, 0.10f, 1.0f));
    m_PreviewRenderer->DrawGrid(camera, 0.5f, Renderer::Color(0.36f, 0.43f, 0.52f, 0.35f));

    // Translada a bbox para o centro em X/Z e a base em y=0, escala e gira.
    const Math::Matrix4x4 model = Math::Matrix4x4::RotationY(yaw)
        * Math::Matrix4x4::Scale(m_PreviewMeshScale)
        * Math::Matrix4x4::Translation(Math::Vector3(-m_PreviewMeshCenter.x,
                                                     -m_PreviewBounds.min.y,
                                                     -m_PreviewMeshCenter.z));
    // Albedo branco: a cor por vértice (Kd do .mtl, quando há) aparece
    // com a cor real. Sem .mtl os vértices são brancos e a luz dá o volume.
    Renderer::Material3D material;
    material.albedo = Renderer::Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.roughness = 0.6f;
    material.specular = 0.3f;
    if (m_PreviewMeshResource->materialRanges.empty()) {
        m_PreviewRenderer->DrawMesh(m_PreviewMeshResource->mesh, model, camera, material);
    } else {
        for (const auto& range : m_PreviewMeshResource->materialRanges) {
            Renderer::Material3D rangeMaterial = material;
            if (range.materialIndex >= 0 &&
                range.materialIndex <
                    static_cast<int>(m_PreviewMeshResource->materials.size())) {
                rangeMaterial = CreateOBJRenderMaterial(
                    m_PreviewMeshResource->materials[
                        static_cast<size_t>(range.materialIndex)],
                    material.albedo, material.specular);
            }
            m_PreviewRenderer->DrawMeshPart(
                m_PreviewMeshResource->mesh, model, camera, rangeMaterial,
                range.indexStart, range.indexCount);
        }
    }

    std::memcpy(m_PreviewTexture->GetData(), m_PreviewFramebuffer->GetData(),
                m_PreviewFramebuffer->GetByteSize());
    ImGuiSoftwareRenderer::UpdateTexture(m_PreviewTextureID, m_PreviewTexture);
}

bool EditorView::AddPreviewMeshToScene(const std::string& displayName) {
    // Só adiciona o que foi carregado de verdade para evitar substituir
    // formatos sem loader por um cubo na viewport.
    if (!m_PreviewMeshLoaded) {
        m_Functions.AddLog("[ERROR] Não foi possível adicionar o modelo: a prévia não carregou.");
        return false;
    }

    // Nome do nó raiz: o nome do arquivo, sem extensão e sem caracteres
    // inválidos. Se estiver vazio, usa "Modelo3D".
    std::string nodeName = displayName;
    {
        const size_t extension = nodeName.find_last_of('.');
        if (extension != std::string::npos) nodeName.resize(extension);
        for (char& ch : nodeName) {
            if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') ch = '_';
        }
        if (nodeName.empty()) nodeName = "Modelo3D";
    }

    // O modelo entra na cena 3D atual — ou numa cena 3D nova, quando
    // não há nenhuma — como "Objeto 3D", na escala original do
    // arquivo e na origem. As partes do arquivo (objetos/grupos do
    // .obj) viram filhos dele. Sem opções de escala, rotação ou
    // posição: o que o arquivo tem é o que entra na cena.
    auto root = m_Functions.AddModelToScene(m_PreviewMeshPath, m_PreviewPartNames, nodeName);
    if (!root) {
        m_Functions.AddLog("[ERROR] Não foi possível adicionar o modelo à cena 3D.");
        return false;
    }
    if (!m_PreviewMaterialWarning.empty()) {
        m_Functions.AddLog("[WARN] " + m_PreviewMaterialWarning);
    }
    m_Functions.StageCurrentScene();
    SetModified(true);
    SetWorkspaceMode(WorkspaceMode::Mode3D);
    return true;
}

// ────────────────────────────────────────────────────────────
//  RenderMeshPreviewModal
//
//  Modal de preview de arquivo 3D — usa apenas ImDrawList +
//  ImGui widgets, SEM GPURenderer3D separado.
//  Motivo: criar um segundo GPURenderer dentro do loop de render
//  do renderer principal conflita com o estado GL (FBO binding,
//  VAO/VBO state) e trava o app.
//
//  O modal mostra: ícone 3D grande, nome do arquivo, stats
//  (vértices / triângulos), e os dois botões.
//
//  IMPORTANTE — usa BeginPopupModal, igual a todos os outros
//  modais do editor. NÃO voltar a fazer overlay próprio com
//  SetNextWindowFocus() todo frame: o FocusWindow() do ImGui
//  limpa o ActiveId quando o foco muda de janela raiz, e o
//  overlay focado todo frame roubava o clique dos botões do
//  modal antes do toque ser solto — Cancelar e Adicionar nunca
//  completavam o clique (nem no desktop, nem no Android).
// ────────────────────────────────────────────────────────────
void EditorView::RenderMeshPreviewModal(float scale) {
    ImGuiIO& io = ImGui::GetIO();

    // Popup modal padrão do ImGui (igual aos outros modais do editor):
    // OpenPopup uma vez ao abrir; BeginPopupModal cuida de foco,
    // ordem na tela e bloqueio de cliques atrás do modal.
    constexpr const char* popupId = "MeshPreview";
    if (m_OpenMeshPreviewPopupRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenMeshPreviewPopupRequested = false;
    }
    if (!m_ShowMeshPreview) return;

    // ── Nome curto e extensão ────────────────────────────────
    std::string shortName = m_PreviewMeshPath;
    const size_t sl = shortName.find_last_of("/\\");
    if (sl != std::string::npos) shortName = shortName.substr(sl + 1);
    std::string ext;
    {
        const size_t dot = m_PreviewMeshPath.rfind('.');
        if (dot != std::string::npos) ext = m_PreviewMeshPath.substr(dot);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    const bool hasNativePreview = ext == ".obj" || ext == ".stl" || ext == ".ply" ||
                                  ext == ".gltf" || ext == ".glb";

    // ── Carrega o mesh (lazy) ─────────────────────────────────
    if (!m_PreviewMeshLoaded && !m_PreviewMeshError) {
        if (hasNativePreview) {
            std::string fullPath = m_Functions.GetProjectPath();
            if (!fullPath.empty() && fullPath.back() != '/') fullPath += '/';
            fullPath += m_PreviewMeshPath;
            {
                std::error_code ec;
                m_PreviewFileSize = static_cast<size_t>(
                    std::filesystem::file_size(fullPath, ec));
                if (ec) m_PreviewFileSize = 0;
            }
            if (const auto cached = m_MeshCache.find(m_PreviewMeshPath);
                cached != m_MeshCache.end()) {
                ApplyPreviewMeshResult(cached->second);
            } else {
                m_WorldStreaming.RequestMesh(m_PreviewMeshPath, std::move(fullPath));
            }
        } else {
            m_PreviewMeshError = true;
            m_PreviewErrorMessage = "Formato sem loader: " + ext +
                " não é suportado ainda (formatos aceitos: .obj, .stl, .ply, .gltf e .glb).";
        }
    }

    // ── Dimensões do modal ────────────────────────────────────
    // Alto o bastante para caber os controles da prévia sem
    // apertar a área 3D.
    const float modalW = std::min(600.0f * scale, io.DisplaySize.x * 0.94f);
    const float modalH = std::min(700.0f * scale, io.DisplaySize.y * 0.96f);
    const float pad    = 16.0f * scale;
    const float radius = 14.0f * scale;

    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - modalW) * 0.5f,
                                   (io.DisplaySize.y - modalH) * 0.5f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(modalW, modalH), ImGuiCond_Appearing);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,    ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,   radius);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,    8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,      ImVec2(10.0f * scale, 10.0f * scale));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.090f, 0.110f, 0.153f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border,   ImVec4(0.145f, 0.388f, 0.922f, 0.45f));
    if (!ImGui::BeginPopupModal(popupId, &m_ShowMeshPreview,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(5);
        return;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wPos = ImGui::GetWindowPos();
    const float innerW = modalW - pad * 2.0f;
    bool requestClose = false;

    // ── Cabeçalho: ícone + nome + badge + botão vermelho de fechar ─
    const float headerH = 34.0f * scale;
    {
        const ImVec2 hp = ImGui::GetCursorScreenPos();
        // ícone cubo
        const float cs = 22.0f * scale;
        const ImVec2 c0(hp.x, hp.y + (headerH - cs) * 0.5f);
        dl->AddRectFilled(c0, ImVec2(c0.x + cs, c0.y + cs), IM_COL32(37, 99, 235, 40), 6.0f * scale);
        dl->AddRect(c0, ImVec2(c0.x + cs, c0.y + cs), IM_COL32(37, 99, 235, 200), 6.0f * scale, 0, 1.5f * scale);
        dl->AddLine(ImVec2(c0.x + cs * 0.3f, c0.y + cs * 0.5f), ImVec2(c0.x + cs * 0.7f, c0.y + cs * 0.5f),
                    IM_COL32(0, 210, 240, 255), 1.5f * scale);
        dl->AddLine(ImVec2(c0.x + cs * 0.5f, c0.y + cs * 0.3f), ImVec2(c0.x + cs * 0.5f, c0.y + cs * 0.7f),
                    IM_COL32(0, 210, 240, 255), 1.5f * scale);

        const float textX = c0.x + cs + 10.0f * scale;
        const ImVec2 ts = ImGui::CalcTextSize(shortName.c_str());
        dl->AddText(ImVec2(textX, hp.y + (headerH - ts.y) * 0.5f),
                    IM_COL32(235, 242, 248, 255), shortName.c_str());

        // badge de formato
        std::string badge = ext.empty() ? std::string("3D") : ext.substr(1);
        for (char& c : badge) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const ImVec2 bs = ImGui::CalcTextSize(badge.c_str());
        const float bx = textX + ts.x + 10.0f * scale;
        const float bpx = 7.0f * scale, bpy = 3.0f * scale;
        const float by = hp.y + (headerH - bs.y) * 0.5f;
        dl->AddRectFilled(ImVec2(bx, by - bpy), ImVec2(bx + bs.x + bpx * 2, by + bs.y + bpy),
                          IM_COL32(37, 99, 235, 45), 20.0f * scale);
        dl->AddText(ImVec2(bx + bpx, by), IM_COL32(0, 210, 240, 255), badge.c_str());

        // botão vermelho de fechar (X desenhado)
        const float closeS = headerH;
        ImGui::SetCursorScreenPos(ImVec2(wPos.x + modalW - pad - closeS, hp.y));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, closeS * 0.5f);
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.86f, 0.20f, 0.24f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.30f, 0.33f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.70f, 0.14f, 0.18f, 1.0f));
        const ImVec2 bp = ImGui::GetCursorScreenPos();
        if (ImGui::Button("##ClosePreview", ImVec2(closeS, closeS))) {
            m_Functions.AddLog("[INFO] Pré-visualização fechada (X): nada foi adicionado à cena.");
            requestClose = true;
        }
        const float xi = closeS * 0.28f;
        const ImU32 xc = IM_COL32(255, 255, 255, 255);
        dl->AddLine(ImVec2(bp.x + xi, bp.y + xi), ImVec2(bp.x + closeS - xi, bp.y + closeS - xi), xc, 2.5f * scale);
        dl->AddLine(ImVec2(bp.x + closeS - xi, bp.y + xi), ImVec2(bp.x + xi, bp.y + closeS - xi), xc, 2.5f * scale);
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();

        ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + headerH + 12.0f * scale));
    }

    // ── Área de preview ───────────────────────────────────────
    // Alturas fixas das seções abaixo da prévia: a prévia usa o resto.
    const float btnH   = 48.0f * scale;
    const float statsH = 54.0f * scale;
    const float controlsH = 38.0f * scale;
    const float hintH = 18.0f * scale;
    const float infoH = 40.0f * scale;
    // Só uma linha explicando o que o botão faz (sem opções de importação).
    const float importH = 28.0f * scale;
    const float sectionGap = 8.0f * scale;
    const ImVec2 pMin = ImGui::GetCursorScreenPos();
    const float remaining = (wPos.y + modalH - pad) - pMin.y;
    const float previewH = std::max(110.0f * scale,
        remaining - statsH - controlsH - hintH - infoH - importH - btnH - sectionGap * 6.0f);
    const ImVec2 pMax(pMin.x + innerW, pMin.y + previewH);

    dl->AddRectFilled(pMin, pMax, IM_COL32(20, 28, 38, 255), 10.0f * scale);
    if (m_PreviewMeshLoaded) {
        // Framebuffer na proporção real da área (antes era 256x192 fixo
        // e esticado para a área — o modelo ficava deformado).
        const float fbW = std::min(innerW, 640.0f);
        const float fbH = std::clamp(fbW * previewH / innerW, 48.0f, 480.0f);
        RenderMeshPreview(static_cast<int>(fbW), static_cast<int>(fbH));
        if (m_PreviewTextureID != 0) {
            dl->AddImageRounded(m_PreviewTextureID, pMin, pMax, ImVec2(0, 0), ImVec2(1, 1),
                                IM_COL32_WHITE, 10.0f * scale);
        }
    } else {
        const char* placeholder = m_PreviewMeshError ? "Erro ao ler o arquivo 3D"
                                                     : "Carregando modelo...";
        const ImVec2 ls = ImGui::CalcTextSize(placeholder);
        dl->AddText(ImVec2(pMin.x + (innerW - ls.x) * 0.5f, pMin.y + (previewH - ls.y) * 0.5f),
                    m_PreviewMeshError ? IM_COL32(255, 150, 60, 255)
                                       : IM_COL32(170, 190, 205, 255),
                    placeholder);
    }
    dl->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 18), 10.0f * scale);

    // ── Interação na prévia: arrastar gira, roda dá zoom ──────
    // O botão invisível cobre a área da imagem e recebe toque/mouse.
    ImGui::SetCursorScreenPos(pMin);
    ImGui::InvisibleButton("##PreviewDrag", ImVec2(innerW, previewH));
    if (m_PreviewMeshLoaded) {
        if (ImGui::IsItemActive()) {
            const ImVec2 drag = io.MouseDelta;
            m_PreviewUserYaw += drag.x * 0.01f;
            m_PreviewUserPitch = std::clamp(m_PreviewUserPitch - drag.y * 0.01f, -0.5f, 0.75f);
            m_PreviewAutoRotate = false;
        }
        if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
            m_PreviewZoom = std::clamp(m_PreviewZoom * (1.0f + io.MouseWheel * 0.1f), 0.5f, 2.5f);
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            ResetPreviewView();
        }
    }

    // ── Controles da prévia ───────────────────────────────────
    ImGui::Spacing();
    {
        const float smallBtnW = (innerW - 3.0f * 10.0f * scale) * 0.25f;
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.122f, 0.145f, 0.192f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.180f, 0.220f, 0.298f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
        if (ImGui::Button(m_PreviewAutoRotate ? "Girar: sim" : "Girar: nao",
                          ImVec2(smallBtnW, controlsH))) {
            m_PreviewAutoRotate = !m_PreviewAutoRotate;
        }
        ImGui::SameLine(0.0f, 10.0f * scale);
        if (ImGui::Button("Recentrar", ImVec2(smallBtnW, controlsH))) ResetPreviewView();
        ImGui::SameLine(0.0f, 10.0f * scale);
        if (ImGui::Button("Zoom -", ImVec2(smallBtnW, controlsH))) {
            m_PreviewZoom = std::clamp(m_PreviewZoom / 1.25f, 0.5f, 2.5f);
        }
        ImGui::SameLine(0.0f, 10.0f * scale);
        if (ImGui::Button("Zoom +", ImVec2(smallBtnW, controlsH))) {
            m_PreviewZoom = std::clamp(m_PreviewZoom * 1.25f, 0.5f, 2.5f);
        }
        ImGui::PopStyleColor(3);
    }
    ImGui::TextDisabled("Arraste para girar - roda para zoom - duplo toque recentra");

    // ── Stats em "chips" ──────────────────────────────────────
    {
        const ImVec2 sp = ImGui::GetCursorScreenPos();
        const float chipGap = 10.0f * scale;
        const float chipW = (innerW - chipGap) * 0.5f;
        const float chipH = statsH - 8.0f * scale;
        auto chip = [&](float x, const char* value, const char* label) {
            dl->AddRectFilled(ImVec2(x, sp.y), ImVec2(x + chipW, sp.y + chipH),
                              IM_COL32(22, 30, 40, 255), 8.0f * scale);
            const ImVec2 vs = ImGui::CalcTextSize(value);
            const ImVec2 lsz = ImGui::CalcTextSize(label);
            const float total = vs.x + 6.0f * scale + lsz.x;
            const float tx = x + (chipW - total) * 0.5f;
            const float ty = sp.y + (chipH - vs.y) * 0.5f;
            dl->AddText(ImVec2(tx, ty), IM_COL32(0, 210, 240, 255), value);
            dl->AddText(ImVec2(tx + vs.x + 6.0f * scale, ty), IM_COL32(200, 216, 236, 230), label);
        };
        char v1[32], v2[32];
        if (m_PreviewMeshLoaded) {
            std::snprintf(v1, sizeof(v1), "%zu", m_PreviewMeshResource->mesh.GetVertexCount());
            std::snprintf(v2, sizeof(v2), "%zu", m_PreviewMeshResource->mesh.GetTriangleCount());
        } else {
            std::snprintf(v1, sizeof(v1), "-");
            std::snprintf(v2, sizeof(v2), "-");
        }
        chip(sp.x, v1, "vertices");
        chip(sp.x + chipW + chipGap, v2, "triangulos");
        ImGui::Dummy(ImVec2(innerW, statsH));
    }

    // ── Dimensões, tamanho e material ─────────────────────────
    {
        auto formatSize = [](size_t bytes) -> std::string {
            char buf[32];
            if (bytes >= 1024 * 1024) {
                std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / 1048576.0);
            } else if (bytes >= 1024) {
                std::snprintf(buf, sizeof(buf), "%.0f KB", static_cast<double>(bytes) / 1024.0);
            } else {
                std::snprintf(buf, sizeof(buf), "%zu B", bytes);
            }
            return std::string(buf);
        };
        if (m_PreviewMeshLoaded && m_PreviewBounds.valid) {
            char dims[192];
            std::snprintf(dims, sizeof(dims), "Tamanho: %.2f x %.2f x %.2f m  -  %s",
                          m_PreviewBounds.extent.x, m_PreviewBounds.extent.y,
                          m_PreviewBounds.extent.z, formatSize(m_PreviewFileSize).c_str());
            ImGui::TextDisabled("%s", dims);
        } else {
            ImGui::TextDisabled("Tamanho: -  -  %s", formatSize(m_PreviewFileSize).c_str());
        }
        if (m_PreviewMeshLoaded) {
            if (m_PreviewHasMaterials) {
                std::string mat = "Material: " + std::to_string(m_PreviewMaterialCount) +
                    (m_PreviewMaterialCount == 1 ? " cor (MTL)" : " cores (MTL)");
                if (!m_PreviewDiffuseTexture.empty()) {
                    mat += "  -  Textura: " + m_PreviewDiffuseTexture +
                        (m_PreviewDiffuseTextureExists ? " (aplicada)"
                                                       : " (arquivo nao encontrado)");
                }
                ImGui::TextDisabled("%s", mat.c_str());
            } else {
                ImGui::TextDisabled("Sem arquivo .mtl - modelo sem cores de material");
            }
        } else if (m_PreviewMeshError) {
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.25f, 1.0f), "%s",
                               m_PreviewErrorMessage.c_str());
        } else {
            ImGui::TextDisabled("Carregando informacoes do modelo...");
        }
    }

    // ── O que o botão faz ─────────────────────────────────────
    // Sem opções de importação: o modelo entra na cena 3D atual
    // (ou numa cena nova, se não houver nenhuma) como "Objeto 3D",
    // na escala original do arquivo, e cada parte dele vira um filho.
    ImGui::Separator();
    if (m_PreviewMeshLoaded && m_PreviewPartNames.size() > 1) {
        ImGui::TextDisabled("Adicionar cria \"Objeto 3D\" com %zu partes.",
                            m_PreviewPartNames.size());
    } else {
        ImGui::TextDisabled("Adicionar cria \"Objeto 3D\" na cena 3D atual.");
    }

    // ── Botões de ação ────────────────────────────────────────
    {
        const float btnGap = 12.0f * scale;
        const float btnW = (innerW - btnGap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(pMin.x, wPos.y + modalH - pad - btnH));

        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.122f, 0.145f, 0.192f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.180f, 0.220f, 0.298f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.26f, 0.31f, 0.38f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_Functions.AddLog("[INFO] Pré-visualização fechada (Cancelar): nada foi adicionado à cena.");
            requestClose = true;
        }
        ImGui::PopStyleColor(4);

        ImGui::SameLine(0.0f, btnGap);

        // Só permite adicionar o modelo depois que o carregamento terminou.
        const bool canAdd = m_PreviewMeshLoaded;
        if (!canAdd) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.72f, 0.88f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.0f, 0.50f, 0.62f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        if (ImGui::Button("+  Adicionar a Cena", ImVec2(btnW, btnH))) {
            m_Functions.AddLog("[INFO] Adicionar a Cena: " + shortName);
            AddPreviewMeshToScene(shortName);
            requestClose = true;
        }
        ImGui::PopStyleColor(4);
        if (!canAdd) ImGui::EndDisabled();
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_Functions.AddLog("[INFO] Pré-visualização fechada (Esc): nada foi adicionado à cena.");
        requestClose = true;
    }
    if (requestClose) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(5);

    if (requestClose) CloseMeshPreview();
}

void EditorView::RenderBottomBar(const ImVec2& pos, const ImVec2& size, float scale) {
    ImGui::SetCursorScreenPos(pos);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Bottom Bar Background (matching Top Bar styling, smaller height)
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                      IM_COL32(7, 10, 18, 255), 6.0f * scale);
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                IM_COL32(48, 54, 61, 255), 6.0f * scale, 0, 1.0f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 4.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * scale);

    if (ImGui::BeginChild("##EditorBottomBar", size, false, ImGuiWindowFlags_NoScrollbar)) {
        const bool mobileLayout = ImGui::GetIO().DisplaySize.x / scale < 720.0f;
        if (mobileLayout) {
            const float gap = 6.0f * scale;
            const float buttonHeight = std::max(48.0f * scale,
                                                ImGui::GetContentRegionAvail().y);
            const float buttonWidth =
                (ImGui::GetContentRegionAvail().x - 2.0f * gap) / 3.0f;
            const char* labels[] = {"Arquivos", "Cena", "Inspetor"};
            const bool active[] = {
                m_ActiveBottomTab == BottomBarTab::FileManagement,
                m_MobilePanel == EditorMobilePanel::Scene,
                m_MobilePanel == EditorMobilePanel::Inspector
            };
            for (int i = 0; i < 3; ++i) {
                if (active[i]) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.08f, 0.73f, 0.86f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.52f, 0.66f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.04f, 0.08f, 0.10f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.17f, 0.21f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.19f, 0.27f, 0.32f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.84f, 0.89f, 0.93f, 1.0f));
                }
                if (ImGui::Button(labels[i], ImVec2(buttonWidth, buttonHeight))) {
                    if (i == 0) {
                        m_MobilePanel = EditorMobilePanel::None;
                        ToggleBottomBarTab(BottomBarTab::FileManagement);
                    } else {
                        m_ActiveBottomTab = BottomBarTab::None;
                        m_MobilePanel = i == 1
                            ? EditorMobilePanel::Scene : EditorMobilePanel::Inspector;
                    }
                }
                ImGui::PopStyleColor(4);
                if (i < 2) {
                    ImGui::SameLine(0.0f, gap);
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();
            return;
        }

        float btnH = std::max(24.0f * scale, size.y - 8.0f * scale);

        // Three balanced options on the bottom bar.
        struct BottomTabInfo {
            BottomBarTab tab;
            const char* label;
        };
        const BottomTabInfo tabs[] = {
            { BottomBarTab::FileManagement, "Arquivos" },
            { BottomBarTab::Console, "Console" },
            { BottomBarTab::Animation, "Animação" }
        };
        const float buttonGap = 6.0f * scale;
        const float buttonWidth =
            (ImGui::GetContentRegionAvail().x - buttonGap * 2.0f) / 3.0f;

        for (int i = 0; i < 3; ++i) {
            bool isActive = (m_ActiveBottomTab == tabs[i].tab);
            ImVec2 optBtnSize(buttonWidth, btnH);

            if (isActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.78f, 0.82f, 1.0f));
            }

            if (ImGui::Button(tabs[i].label, optBtnSize)) {
                ToggleBottomBarTab(tabs[i].tab);
            }

            ImGui::PopStyleColor(4);
            if (i < 2) {
                ImGui::SameLine(0.0f, buttonGap);
            }
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void EditorView::RenderTopBar(float scale, float& outTopBarH) {
    // Generously sized scene top bar for touch screens and mobile displays
    float barH = std::max(52.0f * scale, ImGui::GetFrameHeight() * 1.75f);
    outTopBarH = barH;
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Top Bar Background
    dl->AddRectFilled(screenPos, ImVec2(screenPos.x + availW, screenPos.y + barH),
                      IM_COL32(7, 10, 18, 255), 8.0f * scale);
    dl->AddRect(screenPos, ImVec2(screenPos.x + availW, screenPos.y + barH),
                IM_COL32(48, 54, 61, 255), 8.0f * scale, 0, 1.0f);

    float btnH = std::max(40.0f * scale, ImGui::GetFrameHeight() * 1.45f);
    float btnPadY = (barH - btnH) * 0.5f;
    float curY = screenPos.y + btnPadY;
    float curX = screenPos.x + 10.0f * scale;

    // --- LEFT: Hamburger Button (≡) ---
    float hamburgerSize = btnH;
    ImGui::SetCursorScreenPos(ImVec2(curX, curY));
    if (HamburgerButton("##HamburgerBtn", ImVec2(hamburgerSize, hamburgerSize))) {
        SetHamburgerMenuOpen(!m_ShowHamburgerMenu);
    }

    // --- RIGHT: Play and Restart buttons ---
    // Enlarge buttons and provide safe distance to avoid misclicks on fingers
    float playBtnW = std::max(46.0f * scale, ImGui::GetFrameHeight() * 1.55f);
    float restartBtnW = playBtnW;
    float rightBtnH = btnH;
    float rightSpacing = 16.0f * scale; // Increased distance between buttons to avoid misclicks
    float rightGroupW = playBtnW + rightSpacing + restartBtnW;
    float rightStartX = screenPos.x + availW - rightGroupW - 10.0f * scale;

    ImGui::SetCursorScreenPos(ImVec2(rightStartX, curY));
    if (PlayIconButton("##PlayBtn", ImVec2(playBtnW, rightBtnH), IsPlaying())) {
        TriggerPlayToggle();
    }

    ImGui::SetCursorScreenPos(ImVec2(rightStartX + playBtnW + rightSpacing, curY));
    if (RestartIconButton("##RestartPlayBtn", ImVec2(restartBtnW, rightBtnH))) {
        TriggerRestartPlay();
    }

    // --- CENTER: 2D, 3D, Scripts, Plugins, Assistente AI ---
    // Hub Projeto fica so no menu hamburger (pedido do Theo).
    struct ModeBtnInfo {
        WorkspaceMode mode;
        const char* label;
    };
    const ModeBtnInfo modes[] = {
        { WorkspaceMode::Mode2D, "2D" },
        { WorkspaceMode::Mode3D, "3D" },
        { WorkspaceMode::Scripts, "Scripts" },
        { WorkspaceMode::Plugins, "Plugins" },
        { WorkspaceMode::AIAssistant, "Assistente AI" }
    };

    const bool mobileLayout = ImGui::GetIO().DisplaySize.x / scale < 720.0f;
    float leftBound = curX + hamburgerSize + 14.0f * scale;
    float rightBound = rightStartX - 10.0f * scale;
    if (mobileLayout) {
        const char* currentMode = "2D";
        for (const ModeBtnInfo& mode : modes) {
            if (mode.mode == m_WorkspaceMode) {
                currentMode = mode.mode == WorkspaceMode::AIAssistant ? "Assistente"
                    : mode.mode == WorkspaceMode::Scripts ? "Scripts"
                    : mode.mode == WorkspaceMode::Plugins ? "Plugins" : mode.label;
                break;
            }
        }
        const float comboWidth = std::max(52.0f * scale, rightBound - leftBound);
        ImGui::SetCursorScreenPos(ImVec2(leftBound, curY));
        ImGui::SetNextItemWidth(comboWidth);
        if (ImGui::BeginCombo("##WorkspaceMode", currentMode)) {
            const char* labels[] = {"2D", "3D", "Scripts", "Plugins", "Assistente AI"};
            for (int i = 0; i < 5; ++i) {
                const bool selected = m_WorkspaceMode == modes[i].mode;
                if (ImGui::Selectable(labels[i], selected)) {
                    SetWorkspaceMode(modes[i].mode);
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    } else {
    float modeSpacing = 8.0f * scale;
    float modeBtnH = btnH;

    // Calculate total center width to center the buttons nicely
    float totalModeW = 0.0f;
    float modeWidths[5];
    for (int i = 0; i < 5; ++i) {
        float textW = ImGui::CalcTextSize(modes[i].label).x;
        modeWidths[i] = std::max(textW + 24.0f * scale, 48.0f * scale);
        totalModeW += modeWidths[i] + modeSpacing;
    }
    totalModeW -= modeSpacing; // sem espacamento apos o ultimo botao

    float centerStartX = screenPos.x + (availW - totalModeW) * 0.5f;

    // Responsive adaptation on smaller/compact screens to avoid clipping
    if (centerStartX < leftBound) centerStartX = leftBound;
    if (centerStartX + totalModeW > rightBound) {
        float remainingSpace = std::max(0.0f, rightBound - leftBound);
        if (remainingSpace > 0.0f) {
            float availableForButtons = remainingSpace - (4.0f * 4.0f * scale);
            float scaleRatio = std::clamp(availableForButtons / totalModeW, 0.65f, 1.0f);
            modeSpacing = 4.0f * scale;
            centerStartX = leftBound;
            for (int i = 0; i < 5; ++i) {
                modeWidths[i] *= scaleRatio;
            }
        }
    }

    float modeCursorX = centerStartX;
    for (int i = 0; i < 5; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(modeCursorX, curY));
        bool isActive = (m_WorkspaceMode == modes[i].mode);

        if (isActive) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
        }

        if (ImGui::Button(modes[i].label, ImVec2(modeWidths[i], modeBtnH))) {
            SetWorkspaceMode(modes[i].mode);
        }

        ImGui::PopStyleColor(4);
        modeCursorX += modeWidths[i] + modeSpacing;
    }

    }

    // Set cursor below top bar for scene view / future panels
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, screenPos.y + barH + 8.0f * scale));
}

void EditorView::RenderHamburgerMenuModal(float scale) {
    constexpr const char* popupId = "##HamburgerMenuPopup";

    // Request opening the popup if requested via UI or API
    if (m_OpenHamburgerMenuRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenHamburgerMenuRequested = false;
    }

    // Programmatic close if menu was externally closed while popup was open
    if (!m_ShowHamburgerMenu && ImGui::IsPopupOpen(popupId)) {
        if (ImGui::BeginPopup(popupId)) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    float topBarH = std::max(52.0f * scale, ImGui::GetFrameHeight() * 1.75f);
    float menuW = std::min(240.0f * scale, io.DisplaySize.x * 0.85f);
    float posX = 10.0f * scale;
    float posY = topBarH + 6.0f * scale;

    ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(menuW, 0.0f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.102f, 0.125f, 0.173f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale, 10.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * scale, 8.0f * scale));

    if (ImGui::BeginPopup(popupId, flags)) {
        m_ShowHamburgerMenu = true;
        float itemH = std::max(38.0f * scale, ImGui::GetFrameHeight() * 1.35f);
        ImVec2 btnSize(-1, itemH);

        if (io.DisplaySize.x / scale < 720.0f) {
            if (ImGui::Button("Árvore da cena", btnSize)) {
                m_MobilePanel = EditorMobilePanel::Scene;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Button("Inspetor", btnSize)) {
                m_MobilePanel = EditorMobilePanel::Inspector;
                ImGui::CloseCurrentPopup();
            }
            ImGui::Separator();
        }

        // Option 1: Projeto
        if (ImGui::Button("Projeto", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Projeto");
        }

        // Option 2: Export
        if (ImGui::Button("Export", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Export");
        }

        ImGui::Separator();

        // Option 3: Reiniciar Editor
        if (ImGui::Button("Reiniciar Editor", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Reiniciar Editor");
        }

        // Option 4: Sair
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Sair", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Sair");
        }
        ImGui::PopStyleColor();

        ImGui::EndPopup();
    } else {
        // Naturally closed (e.g. by clicking outside or pressing Escape)
        m_ShowHamburgerMenu = false;
    }

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}


namespace {
// Android permissions offered in the Project hub (Godot-style list)
struct HubPermission { const char* label; const char* desc; const char* name; };
constexpr HubPermission kHubPermissions[] = {
    { "Internet", "Acesso à rede", "android.permission.INTERNET" },
    { "Estado da rede", "Ver se está conectado", "android.permission.ACCESS_NETWORK_STATE" },
    { "Wi-Fi", "Ver estado do Wi-Fi", "android.permission.ACCESS_WIFI_STATE" },
    { "Mudar Wi-Fi", "Ligar/desligar Wi-Fi", "android.permission.CHANGE_WIFI_STATE" },
    { "Vibrar", "Vibração do aparelho", "android.permission.VIBRATE" },
    { "Manter tela ligada", "A tela não apaga jogando", "android.permission.WAKE_LOCK" },
    { "Lanterna", "Usar o flash como lanterna", "android.permission.FLASHLIGHT" },
    { "Armazenamento (ler)", "Ler arquivos do aparelho", "android.permission.READ_EXTERNAL_STORAGE" },
    { "Armazenamento (escrever)", "Salvar arquivos no aparelho", "android.permission.WRITE_EXTERNAL_STORAGE" },
    { "Todos os arquivos", "Acesso total ao armazenamento", "android.permission.MANAGE_EXTERNAL_STORAGE" },
    { "Fotos e mídia", "Ler fotos e vídeos", "android.permission.READ_MEDIA_IMAGES" },
    { "Câmera", "Usar a câmera", "android.permission.CAMERA" },
    { "Microfone", "Gravar áudio", "android.permission.RECORD_AUDIO" },
    { "Localização precisa", "GPS do aparelho", "android.permission.ACCESS_FINE_LOCATION" },
    { "Localização aproximada", "Localização pela rede", "android.permission.ACCESS_COARSE_LOCATION" },
    { "Localização em segundo plano", "GPS com o app fechado", "android.permission.ACCESS_BACKGROUND_LOCATION" },
    { "Notificações", "Enviar notificações", "android.permission.POST_NOTIFICATIONS" },
    { "Bluetooth", "Conectar dispositivos Bluetooth", "android.permission.BLUETOOTH_CONNECT" },
    { "NFC", "Ler tags NFC", "android.permission.NFC" },
    { "Sensores do corpo", "Batimento e sensores", "android.permission.BODY_SENSORS" },
    { "Atividade física", "Passos e movimento", "android.permission.ACTIVITY_RECOGNITION" },
    { "Serviço em primeiro plano", "Rodar com notificação fixa", "android.permission.FOREGROUND_SERVICE" },
    { "Alarmes exatos", "Agendar alarmes precisos", "android.permission.SCHEDULE_EXACT_ALARM" },
    { "Biometria", "Digital e rosto", "android.permission.USE_BIOMETRIC" },
    { "Contatos", "Ler contatos", "android.permission.READ_CONTACTS" },
    { "Ligar", "Fazer ligações", "android.permission.CALL_PHONE" },
    { "Enviar SMS", "Mandar mensagens SMS", "android.permission.SEND_SMS" },
    { "Receber SMS", "Ler SMS recebidos", "android.permission.RECEIVE_SMS" },
    { "Calendário", "Ler e escrever eventos", "android.permission.READ_CALENDAR" },
    { "Sobrepor outros apps", "Janela flutuante", "android.permission.SYSTEM_ALERT_WINDOW" },
    { "Instalar apps", "Instalar APKs", "android.permission.REQUEST_INSTALL_PACKAGES" },
};
constexpr int kHubPermissionCount =
    static_cast<int>(sizeof(kHubPermissions) / sizeof(kHubPermissions[0]));
} // namespace

void EditorView::RenderProjectHub(float scale) {
    if (!m_ShowProjectHub) { m_ProjectHubLoaded = false; return; }

    if (!m_ProjectHubLoaded) {
        const auto& info = m_Functions.GetCurrentProject();
        std::string appName = info.appName.empty() ? info.name : info.appName;
        std::snprintf(m_AppNameBuf, sizeof(m_AppNameBuf), "%s", appName.c_str());
        std::string package = info.packageName;
        if (package.empty()) {
            std::string slug;
            for (char c : info.name) {
                if (std::isalnum(static_cast<unsigned char>(c)))
                    slug += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (slug.empty()) slug = "meujogo";
            package = "com.kivorny." + slug;
        }
        std::snprintf(m_PackageBuf, sizeof(m_PackageBuf), "%s", package.c_str());
        std::snprintf(m_VersionNameBuf, sizeof(m_VersionNameBuf), "%s",
                      info.versionName.empty() ? "1.0.0" : info.versionName.c_str());
        m_VersionCodeBuf = info.versionCode > 0 ? info.versionCode : 1;
        for (int i = 0; i < kHubPermissionCount; ++i) {
            m_PermStates[i] =
                info.permissions.find(kHubPermissions[i].name) != std::string::npos;
        }
        m_WorldStreamingBuf = info.worldStreaming;
        m_WorldStreamingDebugBuf = info.worldStreamingDebug;
        m_ProjectHubStatus.clear();
        m_ProjectHubLoaded = true;
    }

    ImGuiIO& io = ImGui::GetIO();
    float hubW = std::min(760.0f * scale, io.DisplaySize.x * 0.94f);
    float hubH = std::min(560.0f * scale, io.DisplaySize.y * 0.92f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(hubW, hubH), ImGuiCond_Appearing);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.090f, 0.122f, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.380f, 0.451f, 0.561f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImVec4(0.020f, 0.027f, 0.047f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.020f, 0.027f, 0.047f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * scale, 16.0f * scale));

    if (ImGui::Begin("Projeto", &m_ShowProjectHub, ImGuiWindowFlags_NoCollapse)) {
        // Tabs
        float availW = ImGui::GetContentRegionAvail().x;
        float tabGap = 8.0f * scale;
        float tabW = (availW - tabGap * 2.0f) / 3.0f;
        float tabH = std::max(44.0f * scale, ImGui::GetFrameHeight() * 1.3f);
        const char* tabs[] = { "Geral", "Permissões", "Opções do jogo" };
        for (int i = 0; i < 3; ++i) {
            bool active = m_ProjectHubTab == i;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            if (ImGui::Button(tabs[i], ImVec2(tabW, tabH))) m_ProjectHubTab = i;
            if (active) ImGui::PopStyleColor(2);
            if (i < 2) ImGui::SameLine(0, tabGap);
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float bodyH = ImGui::GetContentRegionAvail().y - 84.0f * scale;
        if (bodyH < 120.0f * scale) bodyH = 120.0f * scale;
        ImGui::BeginChild("##ProjectBody", ImVec2(0, bodyH), false,
                          ImGuiWindowFlags_AlwaysVerticalScrollbar);

        if (m_ProjectHubTab == 0) {
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "Aplicativo");
            ImGui::Spacing();
            ImGui::TextDisabled("Nome do app");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputText("##AppName", m_AppNameBuf, sizeof(m_AppNameBuf));
            ImGui::Spacing();
            ImGui::TextDisabled("Package (ex: com.kivorny.meujogo)");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputText("##Package", m_PackageBuf, sizeof(m_PackageBuf));
            std::string pkg = m_PackageBuf;
            bool pkgOk = !pkg.empty() && pkg.find('.') != std::string::npos &&
                         pkg.front() != '.' && pkg.back() != '.';
            for (char c : pkg) {
                if (!(std::islower(static_cast<unsigned char>(c)) ||
                      std::isdigit(static_cast<unsigned char>(c)) || c == '.' || c == '_'))
                    pkgOk = false;
            }
            if (pkgOk) {
                ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f),
                                   "Package válido");
            } else {
                ImGui::TextColored(ImVec4(0.973f, 0.443f, 0.443f, 1.0f),
                                   "Package inválido: usa letras minúsculas e pontos");
            }
            ImGui::Spacing();
            float halfW = (ImGui::GetContentRegionAvail().x - 10.0f * scale) * 0.5f;
            ImGui::TextDisabled("Versão");
            ImGui::SameLine(halfW + 10.0f * scale);
            ImGui::TextDisabled("Código da versão");
            ImGui::SetNextItemWidth(halfW);
            ImGui::InputText("##VersionName", m_VersionNameBuf, sizeof(m_VersionNameBuf));
            ImGui::SameLine(0, 10.0f * scale);
            ImGui::SetNextItemWidth(halfW);
            ImGui::InputInt("##VersionCode", &m_VersionCodeBuf, 1, 10);
            if (m_VersionCodeBuf < 1) m_VersionCodeBuf = 1;
            ImGui::Spacing();
            ImGui::TextDisabled("Ícone: icon.png na pasta do projeto");
            ImGui::TextDisabled("Cena principal: %s",
                m_Functions.GetCurrentProject().mainScene.empty()
                    ? "(nenhuma)" : m_Functions.GetCurrentProject().mainScene.c_str());
        } else if (m_ProjectHubTab == 2) {
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f),
                               "Opções do jogo");
            ImGui::TextDisabled("Ajudas que o jogo pode usar. Só funciona o que você ligar aqui.");
            ImGui::Spacing();
            ImGui::Checkbox("World Streaming", &m_WorldStreamingBuf);
            ImGui::TextDisabled("Só fica ativo o que a câmera vê ou está perto dela; o resto dorme. Vale no Play e no jogo exportado. Desligado por padrão.");
            if (!m_WorldStreamingBuf) ImGui::BeginDisabled();
            ImGui::Checkbox("Ver World Streaming no Play", &m_WorldStreamingDebugBuf);
            if (!m_WorldStreamingBuf) ImGui::EndDisabled();
            ImGui::TextDisabled("Minimapa de cima no Play do editor: cone da câmera, verde ativo, cinza dormindo. Nunca aparece no jogo exportado.");
        } else {
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "Permissões");
            ImGui::TextDisabled("Só liga o que o jogo realmente usa.");
            ImGui::Spacing();
            for (int i = 0; i < kHubPermissionCount; ++i) {
                ImGui::Checkbox(kHubPermissions[i].label, &m_PermStates[i]);
                ImGui::SameLine();
                ImGui::TextDisabled("- %s", kHubPermissions[i].desc);
            }
        }
        ImGui::EndChild();

        if (!m_ProjectHubStatus.empty()) {
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "%s",
                               m_ProjectHubStatus.c_str());
        }
        ImGui::Spacing();
        float btnW = (ImGui::GetContentRegionAvail().x - 10.0f * scale) * 0.5f;
        float btnH = std::max(46.0f * scale, ImGui::GetFrameHeight() * 1.3f);
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowProjectHub = false;
        }
        ImGui::SameLine(0, 10.0f * scale);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        if (ImGui::Button("Salvar", ImVec2(btnW, btnH))) {
            Functions::ProjectInfo info = m_Functions.GetCurrentProject();
            info.appName = m_AppNameBuf;
            info.packageName = m_PackageBuf;
            info.versionName = m_VersionNameBuf;
            info.versionCode = m_VersionCodeBuf;
            std::string perms;
            for (int i = 0; i < kHubPermissionCount; ++i) {
                if (!m_PermStates[i]) continue;
                if (!perms.empty()) perms += ",";
                perms += kHubPermissions[i].name;
            }
            info.permissions = perms;
            info.worldStreaming = m_WorldStreamingBuf;
            info.worldStreamingDebug = m_WorldStreamingDebugBuf;
            if (m_Functions.SaveProjectInfo(info)) {
                m_ShowProjectHub = false;
            } else {
                m_ProjectHubStatus = "Não consegui salvar. Confere o espaço no aparelho.";
            }
        }
        ImGui::PopStyleColor(3);
    }
    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
}

void EditorView::RenderExportHub(float scale) {
    if (!m_ShowExportHub) return;

    ImGuiIO& io = ImGui::GetIO();
    float hubW = std::min(860.0f * scale, io.DisplaySize.x * 0.94f);
    float hubH = std::min(560.0f * scale, io.DisplaySize.y * 0.92f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(hubW, hubH), ImGuiCond_Appearing);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.090f, 0.122f, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.380f, 0.451f, 0.561f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImVec4(0.020f, 0.027f, 0.047f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.020f, 0.027f, 0.047f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * scale, 16.0f * scale));

    if (ImGui::Begin("Exportar", &m_ShowExportHub, ImGuiWindowFlags_NoCollapse)) {
        const auto& info = m_Functions.GetCurrentProject();
        float availW = ImGui::GetContentRegionAvail().x;
        float gap = 16.0f * scale;
        bool twoColumns = availW > 620.0f * scale;
        float leftW = twoColumns ? 250.0f * scale : availW;
        float rightW = twoColumns ? availW - leftW - gap : availW;
        float bodyH = ImGui::GetContentRegionAvail().y - 84.0f * scale;
        if (bodyH < 140.0f * scale) bodyH = 140.0f * scale;

        // Presets (Godot-style platform list)
        ImGui::BeginChild("##ExportPresets", ImVec2(leftW, twoColumns ? bodyH : 0),
                          false, ImGuiWindowFlags_NoScrollbar);
        ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "Plataformas");
        ImGui::Spacing();
        struct Preset { const char* name; const char* desc; };
        const Preset presets[] = {
            { "Android", "APK para celular" },
            { "Windows", "Executável .exe" },
            { "Linux", "Executável Linux" },
        };
        EnsureFileManagerIcons();
        for (int i = 0; i < 3; ++i) {
            bool active = m_ExportPlatform == i;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            ImVec2 presetPos = ImGui::GetCursorScreenPos();
            float presetW = ImGui::GetContentRegionAvail().x;
            std::string label = std::string("      ") + presets[i].name +
                                "\n      " + presets[i].desc;
            bool clicked = ImGui::Button(label.c_str(),
                              ImVec2(-1.0f, 58.0f * scale));
            if (m_PlatformLogoIDs[i] != 0) {
                float logoSize = 36.0f * scale;
                ImVec2 logoPos(presetPos.x + 14.0f * scale,
                               presetPos.y + (58.0f * scale - logoSize) * 0.5f);
                ImGui::GetWindowDrawList()->AddImage(
                    m_PlatformLogoIDs[i], logoPos,
                    ImVec2(logoPos.x + logoSize, logoPos.y + logoSize));
            }
            (void)presetW;
            if (clicked) {
                m_ExportPlatform = i;
                m_ExportStatus.clear();
            }
            if (active) ImGui::PopStyleColor(2);
            ImGui::Spacing();
        }
        ImGui::EndChild();

        if (twoColumns) ImGui::SameLine(0, gap);

        // Options for the selected preset
        ImGui::BeginChild("##ExportOptions", ImVec2(rightW, twoColumns ? bodyH : 0),
                          false, ImGuiWindowFlags_NoScrollbar);
        ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "Opções");
        ImGui::Spacing();
        std::string appName = info.appName.empty() ? info.name : info.appName;
        ImGui::TextDisabled("Aplicativo");
        ImGui::Text("%s", appName.empty() ? "(sem nome)" : appName.c_str());
        ImGui::Spacing();
        if (m_ExportPlatform == 0) {
            ImGui::TextDisabled("Package");
            ImGui::Text("%s", info.packageName.empty()
                                  ? "(define no hub Projeto)" : info.packageName.c_str());
            ImGui::Spacing();
            ImGui::TextDisabled("Versão");
            ImGui::Text("%s (%d)", info.versionName.c_str(), info.versionCode);
            ImGui::Spacing();
            int permCount = 0;
            for (char c : info.permissions) if (c == ',') ++permCount;
            if (!info.permissions.empty()) ++permCount;
            ImGui::TextDisabled("Permissões");
            ImGui::Text("%d selecionadas no hub Projeto", permCount);
            ImGui::Spacing();
        }
        ImGui::TextDisabled("Cena principal");
        ImGui::Text("%s", info.mainScene.empty() ? "(nenhuma)" : info.mainScene.c_str());
        ImGui::Spacing();
        ImGui::TextDisabled("Destino");
        ImGui::TextWrapped("Documents/Sharp Engine/Exports/%s",
                           presets[m_ExportPlatform].name);
        ImGui::Spacing();
        ImGui::TextDisabled("Inclui Scenes, Scripts e Assets.");
        ImGui::TextDisabled("A Engine gera o APK sozinha, sem Termux.");
        if (m_ExportPlatform == 0) {
            ImGui::TextDisabled("Template do jogo embutido na Engine.");
        }
        ImGui::EndChild();

        if (!m_ExportStatus.empty()) {
            bool isError = m_ExportStatus.rfind("ERRO", 0) == 0;
            ImGui::TextColored(isError ? ImVec4(0.973f, 0.443f, 0.443f, 1.0f)
                                       : ImVec4(0.376f, 0.647f, 0.980f, 1.0f),
                               "%s", m_ExportStatus.c_str());
        }
        ImGui::Spacing();
        float btnW = (ImGui::GetContentRegionAvail().x - 10.0f * scale) * 0.5f;
        float btnH = std::max(46.0f * scale, ImGui::GetFrameHeight() * 1.3f);
        if (ImGui::Button("Fechar", ImVec2(btnW, btnH))) {
            m_ShowExportHub = false;
        }
        ImGui::SameLine(0, 10.0f * scale);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        std::string exportLabel =
            std::string("Exportar para ") + presets[m_ExportPlatform].name;
        if (ImGui::Button(exportLabel.c_str(), ImVec2(btnW, btnH))) {
            m_ExportStep = 1;
            m_ExportStatus.clear();
        }
        ImGui::PopStyleColor(3);
    }
    ImGui::End();

    // ---- Export flow: formato -> carregando -> escolher pasta -> pronto ----
    if (m_ExportStep == 1) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(560.0f * scale, io.DisplaySize.x * 0.92f), 0),
                                 ImGuiCond_Always);
        if (ImGui::Begin("Formato de exportação", nullptr,
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Como quer exportar para %s?",
                        m_ExportPlatform == 0 ? "Android" :
                        m_ExportPlatform == 1 ? "Windows" : "Linux");
            ImGui::Spacing();
            struct FormatOption { const char* name; const char* desc; };
            const FormatOption androidFormats[] = {
                { "APK", "Instala direto no celular" },
                { "AAB", "Para publicar na Play Store" },
            };
            const FormatOption windowsFormats[] = {
                { "EXE", "Executável do Windows" },
            };
            const FormatOption linuxFormats[] = {
                { "Executável", "Binário do Linux" },
            };
            const FormatOption* formats = m_ExportPlatform == 0 ? androidFormats :
                                          m_ExportPlatform == 1 ? windowsFormats : linuxFormats;
            int formatCount = m_ExportPlatform == 0 ? 2 : 1;
            float fmtW = ImGui::GetContentRegionAvail().x;
            for (int i = 0; i < formatCount; ++i) {
                std::string label = std::string(formats[i].name) + "\n" + formats[i].desc;
                if (ImGui::Button(label.c_str(), ImVec2(fmtW, 58.0f * scale))) {
                    m_ExportFormat = formats[i].name;
                    m_ExportStep = 2;
                    m_ExportProgress = 0.0f;
                    m_ExportDone = false;
                    m_ExportSuccess = false;
                    m_ExportThreadResult.clear();
                    Functions::ExportPlatform platform =
                        m_ExportPlatform == 0 ? Functions::ExportPlatform::Android :
                        m_ExportPlatform == 1 ? Functions::ExportPlatform::Windows :
                                                Functions::ExportPlatform::Linux;
                    std::string projectPath = m_CurrentProjectPath;
                    // The exported game starts on the main scene; if the
                    // user never picked one, the scene open now is it.
                    if (!m_Functions.HasMainScene() &&
                        !m_Functions.GetCurrentScenePath().empty()) {
                        m_Functions.SetMainScene(m_Functions.GetCurrentScenePath());
                    }
                    bool saved = m_Functions.SaveProject();
                    if (m_ExportThread.joinable()) m_ExportThread.join();
                    const std::string exportFormat = m_ExportFormat;
                    {
                        std::lock_guard<std::mutex> lock(m_TerminalMutex);
                        m_TerminalLog = "$ sharp build " + exportFormat + "\n";
                    }
                    m_ExportThread = std::thread([this, platform, projectPath, saved, exportFormat]() {
                        if (!saved) {
                            m_ExportThreadResult =
                                "Não foi possível salvar o projeto antes de exportar.";
                            m_ExportSuccess = false;
                            m_ExportDone = true;
                            return;
                        }
                        std::string error, applicationPath;
                        std::string outputDirectory =
                            DefaultExportDirectory(projectPath, platform);
                        bool ok = false;
                        auto terminalLog = [this](const std::string& line) {
                            std::lock_guard<std::mutex> lock(m_TerminalMutex);
                            m_TerminalLog += line + "\n";
                            if (m_TerminalLog.size() > 60000) {
                                m_TerminalLog.erase(0, m_TerminalLog.size() - 60000);
                            }
                        };
                        if (platform == Functions::ExportPlatform::Android) {
                            // Self-contained export: the Engine carries a
                            // prebuilt player template and packages/signs
                            // the game APK itself. No Termux, no compiler.
                            if (exportFormat == "AAB") {
                                error = "AAB ainda não é gerado dentro da Engine. "
                                        "Exporta em APK por enquanto.";
                            } else {
                                terminalLog("$ sharp export apk");
                                std::vector<uint8_t> templateApk;
                                bool haveTemplate =
                                    Platform::AndroidAssetManager::ReadAsset(
                                        "players/player-template.apk", templateApk);
                                if (!haveTemplate) {
                                    // Desktop/dev fallback next to the binary.
                                    std::ifstream in("assets/players/player-template.apk",
                                                     std::ios::binary);
                                    if (in) {
                                        templateApk.assign(
                                            std::istreambuf_iterator<char>(in),
                                            std::istreambuf_iterator<char>());
                                        haveTemplate = !templateApk.empty();
                                    }
                                }
                                if (!haveTemplate) {
                                    error = "Template do jogo não encontrado dentro "
                                            "da Engine (players/player-template.apk).";
                                } else {
                                    Functions::ApkIdentity identity;
                                    std::ifstream projectFile(
                                        projectPath + "/project.sharp");
                                    std::string line;
                                    std::string fallbackName;
                                    while (std::getline(projectFile, line)) {
                                        auto eq = line.find('=');
                                        if (eq == std::string::npos) continue;
                                        std::string key = line.substr(0, eq);
                                        std::string value = line.substr(eq + 1);
                                        if (!value.empty() && value.back() == '\r')
                                            value.pop_back();
                                        if (key == "name") fallbackName = value;
                                        else if (key == "appName") identity.appName = value;
                                        else if (key == "packageName") identity.packageName = value;
                                        else if (key == "versionName") identity.versionName = value;
                                        else if (key == "versionCode") {
                                            try { identity.versionCode = std::stoi(value); }
                                            catch (...) {}
                                        } else if (key == "permissions") {
                                            std::size_t pos = 0;
                                            while (pos < value.size()) {
                                                auto comma = value.find(',', pos);
                                                std::string perm = value.substr(
                                                    pos, comma == std::string::npos
                                                             ? std::string::npos
                                                             : comma - pos);
                                                if (!perm.empty())
                                                    identity.permissions.push_back(perm);
                                                if (comma == std::string::npos) break;
                                                pos = comma + 1;
                                            }
                                        }
                                    }
                                    if (identity.appName.empty())
                                        identity.appName = fallbackName;
                                    if (identity.packageName.empty()) {
                                        std::string slug;
                                        for (char c : fallbackName) {
                                            if (std::isalnum(static_cast<unsigned char>(c)))
                                                slug += static_cast<char>(
                                                    std::tolower(static_cast<unsigned char>(c)));
                                        }
                                        identity.packageName =
                                            "com.kivorny." + (slug.empty() ? "jogo" : slug);
                                    }
                                    std::string outputDirectory =
                                        DefaultExportDirectory(projectPath, platform);
                                    applicationPath = outputDirectory + "/jogo.apk";
                                    ok = Functions::ApkPackager::BuildGameApk(
                                        templateApk, projectPath, identity,
                                        applicationPath, terminalLog, &error);
                                }
                            }
                        } else {
                            std::string outputDirectory =
                                DefaultExportDirectory(projectPath, platform);
                            ok = Functions::CppProjectExporter::BuildProject(
                                projectPath, platform, outputDirectory,
                                &applicationPath, &error);
                        }
                        m_ExportThreadResult = ok ? applicationPath : error;
                        m_ExportSuccess = ok;
                        m_ExportDone = true;
                    });
                }
                ImGui::Spacing();
            }
            if (ImGui::Button("Voltar", ImVec2(fmtW, 46.0f * scale))) {
                m_ExportStep = 0;
            }
        }
        ImGui::End();
    } else if (m_ExportStep == 2) {
        // Horizontal loading hub
        m_ExportProgress += io.DeltaTime * 0.25f;
        if (m_ExportProgress > 0.92f) m_ExportProgress = 0.92f;
        if (m_ExportDone) {
            if (m_ExportThread.joinable()) m_ExportThread.join();
            if (m_ExportSuccess) {
                m_ExportedFile = m_ExportThreadResult;
                m_ExportBrowsePath = "/storage/emulated/0";
                std::error_code ec;
                if (!std::filesystem::is_directory(m_ExportBrowsePath, ec)) {
                    m_ExportBrowsePath = DefaultExportDirectory(
                        m_CurrentProjectPath, Functions::ExportPlatform::Android);
                }
                m_ExportStep = 3;
            } else {
                m_ExportStatus = "ERRO  " + m_ExportThreadResult;
                m_ExportStep = 4;
            }
        } else {
            ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(
                ImVec2(std::min(720.0f * scale, io.DisplaySize.x * 0.92f), 0),
                ImGuiCond_Always);
            if (ImGui::Begin("Exportando", nullptr,
                             ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("Gerando %s para %s...",
                            m_ExportFormat.c_str(),
                            m_ExportPlatform == 0 ? "Android" :
                            m_ExportPlatform == 1 ? "Windows" : "Linux");
                ImGui::Spacing();
                ImGui::ProgressBar(m_ExportProgress, ImVec2(-1.0f, 26.0f * scale), "");
                ImGui::Spacing();
                ImGui::TextDisabled("Terminal interno da Engine:");
                ImGui::BeginChild("##SharpTerminal",
                                  ImVec2(0, 220.0f * scale), true);
                {
                    std::lock_guard<std::mutex> lock(m_TerminalMutex);
                    ImGui::TextUnformatted(m_TerminalLog.c_str());
                }
                if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f) {
                    ImGui::SetScrollHereY(1.0f);
                }
                ImGui::EndChild();
                ImGui::TextDisabled("Não fecha o app enquanto exporta.");
            }
            ImGui::End();
        }
    } else if (m_ExportStep == 3) {
        // File manager rooted at /storage/emulated/0
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(
            ImVec2(std::min(820.0f * scale, io.DisplaySize.x * 0.94f),
                   std::min(560.0f * scale, io.DisplaySize.y * 0.92f)),
            ImGuiCond_Always);
        if (ImGui::Begin("Onde salvar o arquivo?", nullptr,
                         ImGuiWindowFlags_NoCollapse)) {
            ImGui::TextDisabled("%s", m_ExportBrowsePath.c_str());
            ImGui::Spacing();
            float listH = ImGui::GetContentRegionAvail().y - 120.0f * scale;
            if (listH < 120.0f * scale) listH = 120.0f * scale;
            ImGui::BeginChild("##ExportFolders", ImVec2(0, listH), true);
            std::error_code ec;
            std::filesystem::path current(m_ExportBrowsePath);
            if (current.has_parent_path() &&
                m_ExportBrowsePath != "/storage/emulated/0" &&
                m_ExportBrowsePath != "/storage/emulated/0/") {
                if (ImGui::Selectable("..  (voltar)", false, 0,
                                      ImVec2(0, 40.0f * scale))) {
                    m_ExportBrowsePath = current.parent_path().string();
                }
            }
            std::vector<std::string> folders;
            for (const auto& entry :
                 std::filesystem::directory_iterator(current, ec)) {
                std::error_code entryEc;
                if (entry.is_directory(entryEc)) {
                    folders.push_back(entry.path().filename().string());
                }
            }
            std::sort(folders.begin(), folders.end());
            for (const auto& folder : folders) {
                if (folder.empty() || folder[0] == '.') continue;
                std::string label = folder + "/";
                if (ImGui::Selectable(label.c_str(), false, 0,
                                      ImVec2(0, 40.0f * scale))) {
                    m_ExportBrowsePath = (current / folder).string();
                }
            }
            if (folders.empty()) {
                ImGui::TextDisabled("Nenhuma pasta aqui.");
            }
            ImGui::EndChild();
            ImGui::Spacing();
            float btnW2 = (ImGui::GetContentRegionAvail().x - 10.0f * scale) * 0.5f;
            float btnH2 = std::max(46.0f * scale, ImGui::GetFrameHeight() * 1.3f);
            if (ImGui::Button("Cancelar", ImVec2(btnW2, btnH2))) {
                m_ExportStep = 0;
            }
            ImGui::SameLine(0, 10.0f * scale);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            if (ImGui::Button("Salvar aqui", ImVec2(btnW2, btnH2))) {
                std::error_code copyEc;
                std::filesystem::path source(m_ExportedFile);
                std::filesystem::path destination =
                    std::filesystem::path(m_ExportBrowsePath) / source.filename();
                // Android export delivers the assembled Android project
                // (.zip with the transpiled C++); the build-game workflow
                // compiles it into the real APK/AAB. Keep its name.
                std::filesystem::copy_file(
                    source, destination,
                    std::filesystem::copy_options::overwrite_existing, copyEc);
                if (copyEc) {
                    m_ExportStatus = "ERRO  Não consegui copiar para " +
                                     destination.string();
                } else {
                    m_ExportStatus = "OK  Arquivo salvo em " + destination.string();
                }
                m_ExportStep = 4;
            }
            ImGui::PopStyleColor(2);
        }
        ImGui::End();
    } else if (m_ExportStep == 4) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(620.0f * scale, io.DisplaySize.x * 0.92f), 0),
                                 ImGuiCond_Always);
        if (ImGui::Begin("Exportação", nullptr,
                         ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_AlwaysAutoResize)) {
            bool isError = m_ExportStatus.rfind("ERRO", 0) == 0;
            ImGui::TextColored(isError ? ImVec4(0.973f, 0.443f, 0.443f, 1.0f)
                                       : ImVec4(0.376f, 0.647f, 0.980f, 1.0f),
                               "%s", isError ? "Não deu para exportar" : "Pronto!");
            ImGui::Spacing();
            ImGui::TextWrapped("%s", m_ExportStatus.c_str());
            if (isError) {
                ImGui::Spacing();
                ImGui::TextDisabled("Log do terminal interno:");
                ImGui::BeginChild("##SharpTerminalLog",
                                  ImVec2(0, 200.0f * scale), true);
                {
                    std::lock_guard<std::mutex> lock(m_TerminalMutex);
                    ImGui::TextUnformatted(m_TerminalLog.c_str());
                }
                ImGui::EndChild();
            }
            ImGui::Spacing();
            if (ImGui::Button("Fechar", ImVec2(-1.0f, 46.0f * scale))) {
                m_ExportStep = 0;
                m_ShowExportHub = false;
            }
        }
        ImGui::End();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
}

void EditorView::RenderUnsavedFilesList(float scale) {
    const auto newFiles = m_Functions.GetNewUnsavedFiles();
    const auto modFiles = m_Functions.GetModifiedUnsavedFiles();
    if (newFiles.empty() && modFiles.empty()) return;

    ImGui::Spacing();
    float listH = std::min(140.0f * scale, ImGui::GetTextLineHeightWithSpacing() *
                           static_cast<float>(newFiles.size() + modFiles.size() + 1));
    ImGui::BeginChild("##UnsavedFilesList", ImVec2(0.0f, listH), true);
    for (const auto& f : newFiles) {
        ImGui::TextColored(ImVec4(0.25f, 0.80f, 0.45f, 1.0f), "[Novo]");
        ImGui::SameLine();
        ImGui::TextUnformatted(f.c_str());
    }
    for (const auto& f : modFiles) {
        ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.20f, 1.0f), "[Modificado]");
        ImGui::SameLine();
        ImGui::TextUnformatted(f.c_str());
    }
    ImGui::EndChild();
}

void EditorView::RenderRestartConfirmModal(float scale) {
    if (m_ShowRestartConfirmModal) {
        ImGui::OpenPopup("Reiniciar Editor");
    }

    ImGuiIO& io = ImGui::GetIO();
    float modalW = std::min(460.0f * scale, io.DisplaySize.x * 0.92f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, io.DisplaySize.y * 0.8f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.102f, 0.125f, 0.173f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale, 14.0f * scale));

    if (ImGui::BeginPopupModal("Reiniciar Editor", &m_ShowRestartConfirmModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Reiniciar Editor");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextWrapped("Existem arquivos novos e modificados que ainda não foram salvos. Deseja salvar antes de reiniciar?");
        if (!m_SaveError.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_SaveError.c_str());
        }
        RenderUnsavedFilesList(scale);
        ImGui::Spacing();
        ImGui::TextDisabled("Sim: salva os arquivos na pasta do projeto em Sharp Projects e reinicia.");
        ImGui::TextDisabled("Não: apenas reinicia, sem salvar nada.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * scale, ImGui::GetFrameHeight() * 1.45f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX * 2.0f) / 3.0f;

        // Button: Sim -> salva e reinicia
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
        if (ImGui::Button("Sim", ImVec2(btnW, btnH))) {
            RestartEditor(true);
            if (!m_ShowRestartConfirmModal) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(3);

        // Button: Não -> não salva e reinicia
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.15f, 0.18f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Não", ImVec2(btnW, btnH))) {
            RestartEditor(false);
            if (!m_ShowRestartConfirmModal) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(2);

        // Button: Cancelar -> fecha modal sem reiniciar
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowRestartConfirmModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderExitConfirmModal(float scale) {
    if (m_ShowExitConfirmModal) {
        ImGui::OpenPopup("Sair do Editor");
    }

    ImGuiIO& io = ImGui::GetIO();
    float modalW = std::min(460.0f * scale, io.DisplaySize.x * 0.92f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, io.DisplaySize.y * 0.8f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.102f, 0.125f, 0.173f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.341f, 0.420f, 0.541f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale, 14.0f * scale));

    if (ImGui::BeginPopupModal("Sair do Editor", &m_ShowExitConfirmModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Sair do Editor");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextWrapped("Existem arquivos novos e modificados que ainda não foram salvos. Deseja salvar antes de sair?");
        if (!m_SaveError.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_SaveError.c_str());
        }
        RenderUnsavedFilesList(scale);
        ImGui::Spacing();
        ImGui::TextDisabled("Sim: salva os arquivos na pasta do projeto em Sharp Projects e volta para a página principal.");
        ImGui::TextDisabled("Não: apenas sai para a página principal, sem salvar nada.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * scale, ImGui::GetFrameHeight() * 1.45f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX * 2.0f) / 3.0f;

        // Button: Sim -> salva e fecha indo para o Hub
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.075f, 0.090f, 0.122f, 1.0f));
        if (ImGui::Button("Sim", ImVec2(btnW, btnH))) {
            m_ShowExitConfirmModal = false;
            ImGui::CloseCurrentPopup();
            CloseProject(true);
        }
        ImGui::PopStyleColor(3);

        // Button: Não -> não salva e fecha indo para o Hub
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.15f, 0.18f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Não", ImVec2(btnW, btnH))) {
            m_ShowExitConfirmModal = false;
            ImGui::CloseCurrentPopup();
            CloseProject(false);
        }
        ImGui::PopStyleColor(2);

        // Button: Cancelar -> fecha modal permanecendo no editor
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowExitConfirmModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderSelectMainSceneModal(float scale) {
    constexpr const char* kPopupId = "Selecionar Cena Principal";

    if (m_ShowSelectMainSceneModal) {
        ImGui::OpenPopup(kPopupId);
    }

    ImGuiIO& io = ImGui::GetIO();
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(320.0f * scale, 0.0f), ImVec2(io.DisplaySize.x * 0.92f, io.DisplaySize.y * 0.85f));

    // Safe flags for Android: AlwaysAutoResize + NoMove
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove;

    // Sharp Engine dark theme: #0d1117 background, #21262d borders, #00b4d8 accents.
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.075f, 0.090f, 0.122f, 0.99f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * scale, 16.0f * scale));

    if (ImGui::BeginPopupModal(kPopupId, &m_ShowSelectMainSceneModal, flags)) {
        ImGui::TextColored(ImVec4(0.145f, 0.388f, 0.922f, 1.0f), "Selecionar Cena Principal");
        ImGui::Spacing();
        ImGui::TextWrapped("Selecione qual cena será executada como a cena inicial do projeto.");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const std::vector<std::string> scenes = m_Functions.GetAvailableScenes();
        const std::string currentScene = NormalizeScenePath(m_Functions.GetCurrentScenePath());
        const bool currentUnsaved = m_Functions.IsCurrentSceneUnsaved();

        if (scenes.empty()) {
            ImGui::TextDisabled("Nenhuma cena .shcn criada ainda.");
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            float btnH = std::max(42.0f * scale, ImGui::GetFrameHeight() * 1.45f);
            float spacingX = ImGui::GetStyle().ItemSpacing.x;
            float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

            // Quick create: Cena 2D
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
            if (ImGui::Button("Criar Cena 2D", ImVec2(btnW, btnH))) {
                m_Functions.CreateNewScene2D();
                SetWorkspaceMode(WorkspaceMode::Mode2D);
                SetModified(true);
                // The new scene will now be available in GetAvailableScenes()
            }
            ImGui::PopStyleColor(4);

            ImGui::SameLine();

            // Quick create: Cena 3D
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.153f, 0.200f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
            if (ImGui::Button("Criar Cena 3D", ImVec2(btnW, btnH))) {
                m_Functions.CreateNewScene3D();
                SetWorkspaceMode(WorkspaceMode::Mode3D);
                SetModified(true);
                // The new scene will now be available in GetAvailableScenes()
            }
            ImGui::PopStyleColor(4);
        } else {
            ImGui::BeginChild("##MainSceneCards", ImVec2(0.0f, 0.0f), false,
                              ImGuiWindowFlags_AlwaysVerticalScrollbar);

            ImDrawList* dl = ImGui::GetWindowDrawList();
            float cardH = std::max(56.0f * scale, ImGui::GetFrameHeight() * 2.0f);

            int index = 0;
            for (const auto& scene : scenes) {
                std::string normalizedScene = NormalizeScenePath(scene);
                bool isCurrentScene = (normalizedScene == currentScene);
                bool showMemoryTag = isCurrentScene && currentUnsaved;

                // File name for the card title
                std::string fileName = normalizedScene;
                size_t slashPos = fileName.find_last_of('/');
                if (slashPos != std::string::npos) {
                    fileName = fileName.substr(slashPos + 1);
                }

                ImGui::PushID(index++);
                ImVec2 cardPos = ImGui::GetCursorScreenPos();
                float cardW = ImGui::GetContentRegionAvail().x;
                ImVec2 cardMin = cardPos;
                ImVec2 cardMax(cardPos.x + cardW, cardPos.y + cardH);

                bool clicked = ImGui::InvisibleButton("##MainSceneCard", ImVec2(cardW, cardH));
                bool hovered = ImGui::IsItemHovered();
                bool active = ImGui::IsItemActive();
                bool highlighted = hovered || active;

                ImU32 bgCol = active ? IM_COL32(30, 41, 55, 255)
                                     : (hovered ? IM_COL32(26, 35, 47, 255)
                                                : IM_COL32(18, 22, 28, 255));
                ImU32 borderCol = highlighted ? IM_COL32(37, 99, 235, 255)
                                              : IM_COL32(33, 38, 45, 255);
                dl->AddRectFilled(cardMin, cardMax, bgCol, 8.0f * scale);
                dl->AddRect(cardMin, cardMax, borderCol, 8.0f * scale, 0,
                            highlighted ? 1.6f * scale : 1.0f * scale);

                // Scene icon on the left
                float iconSize = 32.0f * scale;
                float iconX = cardPos.x + 14.0f * scale;
                float iconY = cardPos.y + (cardH - iconSize) * 0.5f;
                dl->AddRectFilled(ImVec2(iconX, iconY),
                                  ImVec2(iconX + iconSize, iconY + iconSize),
                                  IM_COL32(0, 55, 72, 255), 6.0f * scale);
                dl->AddTriangleFilled(
                    ImVec2(iconX + iconSize * 0.36f, iconY + iconSize * 0.28f),
                    ImVec2(iconX + iconSize * 0.36f, iconY + iconSize * 0.72f),
                    ImVec2(iconX + iconSize * 0.72f, iconY + iconSize * 0.50f),
                    IM_COL32(37, 99, 235, 255)
                );

                // Tag width reserved on the right side
                float tagReserveW = 0.0f;
                const char* memoryTag = "[Em Memória]";
                ImVec2 tagSize = ImGui::CalcTextSize(memoryTag);
                if (showMemoryTag) {
                    tagReserveW = tagSize.x + 24.0f * scale;
                }

                float textX = iconX + iconSize + 12.0f * scale;
                float textMaxX = cardMax.x - 12.0f * scale - tagReserveW;
                float availableTextW = std::max(20.0f * scale, textMaxX - textX);

                // Title (truncated when needed)
                std::string displayTitle = fileName;
                if (ImGui::CalcTextSize(displayTitle.c_str()).x > availableTextW) {
                    while (displayTitle.size() > 3 &&
                           ImGui::CalcTextSize(displayTitle.c_str()).x > availableTextW) {
                        displayTitle.pop_back();
                    }
                    displayTitle += "..";
                }
                ImVec2 nameSize = ImGui::CalcTextSize(displayTitle.c_str());
                float titleY = cardPos.y + (cardH - (nameSize.y + 4.0f * scale)) * 0.5f;
                dl->AddText(ImVec2(textX, titleY), IM_COL32(230, 235, 240, 255),
                            displayTitle.c_str());

                // Relative path below the title
                dl->AddText(ImVec2(textX, titleY + nameSize.y + 2.0f * scale),
                            IM_COL32(196, 208, 224, 255), normalizedScene.c_str());

                if (showMemoryTag) {
                    float tagPadX = 8.0f * scale;
                    float tagPadY = 3.0f * scale;
                    float tagW = tagSize.x + tagPadX * 2.0f;
                    float tagH = tagSize.y + tagPadY * 2.0f;
                    float tagX = cardMax.x - tagW - 12.0f * scale;
                    float tagY = cardPos.y + (cardH - tagH) * 0.5f;
                    dl->AddRectFilled(ImVec2(tagX, tagY),
                                      ImVec2(tagX + tagW, tagY + tagH),
                                      IM_COL32(0, 90, 110, 190), 6.0f * scale);
                    dl->AddText(ImVec2(tagX + tagPadX, tagY + tagPadY),
                                IM_COL32(0, 200, 230, 255), memoryTag);
                }

                ImGui::PopID();

                if (clicked) {
                    SelectMainScene(normalizedScene);
                    ImGui::CloseCurrentPopup();
                    ImGui::EndChild();
                    ImGui::EndPopup();
                    ImGui::PopStyleVar(2);
                    ImGui::PopStyleColor(2);
                    return;
                }

                ImGui::Spacing();
            }

            ImGui::EndChild();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * scale, ImGui::GetFrameHeight() * 1.45f);
        if (ImGui::Button("Cancelar", ImVec2(-1.0f, btnH))) {
            m_ShowSelectMainSceneModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

} // namespace Sharp::Interface
