#include "CppProjectExporter.hpp"

#include "Engine/Scene/SceneLoader.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include "Functions/Editor/EditorProject.hpp"
#include "Engine/Scripting/ShScripts/Compiler/CppTranspiler.hpp"
#include "Functions/Export/ZipArchive.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace Sharp::Functions {
namespace {

using Engine::Scene::SceneData;
using Engine::Scene::SceneNodeData;

bool ReadFloat(std::istream& input, float& value) {
    double parsed = 0.0;
    if (!(input >> parsed) || !std::isfinite(parsed) ||
        parsed > std::numeric_limits<float>::max() ||
        parsed < -std::numeric_limits<float>::max()) {
        return false;
    }
    value = static_cast<float>(parsed);
    return true;
}

bool ReadFlag(std::istream& input, bool& value) {
    int parsed = 0;
    if (!(input >> parsed) || (parsed != 0 && parsed != 1)) return false;
    value = parsed != 0;
    return true;
}

[[maybe_unused]] bool ParseSceneLegacy(std::istream& input, SceneData& scene, std::string& error) {
    std::string line;
    std::unordered_map<uint32_t, std::size_t> nodeIndices;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string tag;
        row >> tag;
        if (tag == "NODE") {
            SceneNodeData node;
            if (!(row >> node.id >> node.parentId >> node.type) || node.id == 0) {
                error = "Registro NODE inválido.";
                return false;
            }
            std::getline(row, node.name);
            const auto first = node.name.find_first_not_of(" \t");
            node.name = first == std::string::npos ? node.type : node.name.substr(first);
            node.hasSky = node.type == "Sky3D";
            if (!nodeIndices.emplace(node.id, scene.nodes.size()).second) {
                error = "A cena contém IDs de nó duplicados.";
                return false;
            }
            scene.nodes.push_back(std::move(node));
            continue;
        }
        if (scene.nodes.empty()) {
            error = "A cena contém propriedades antes do primeiro nó.";
            return false;
        }
        auto& node = scene.nodes.back();
        bool valid = true;
        if (tag == "TRANSFORM") {
            for (float& value : node.position) valid = valid && ReadFloat(row, value);
            for (float& value : node.rotation) valid = valid && ReadFloat(row, value);
            for (float& value : node.scale) valid = valid && ReadFloat(row, value);
        } else if (tag == "PROPERTIES") {
            valid = ReadFlag(row, node.visible) &&
                    ReadFlag(row, node.hasCollision) &&
                    ReadFlag(row, node.isRigidBody);
            for (float& value : node.color) valid = valid && ReadFloat(row, value);
        } else if (tag == "PHYSICS") {
            valid = static_cast<bool>(row >> node.bodyType) &&
                    ReadFloat(row, node.mass) &&
                    ReadFloat(row, node.friction) &&
                    ReadFloat(row, node.bounce) &&
                    static_cast<bool>(row >> node.collisionShape);
        } else if (tag == "VISUAL") {
            valid = static_cast<bool>(row >> node.texturePath >> node.meshPath);
            if (node.texturePath == "-") node.texturePath.clear();
            if (node.meshPath == "-") node.meshPath.clear();
        } else if (tag == "SCRIPT") {
            valid = static_cast<bool>(row >> node.scriptPath);
            if (node.scriptPath == "-") node.scriptPath.clear();
        } else if (tag == "SKY") {
            bool legacySkyFlag = false;
            float legacySkyValue = 0.0f;
            valid = ReadFlag(row, node.skyEnabled);
            for (float& value : node.skySunDirection) valid = valid && ReadFloat(row, value);
            valid = valid &&
                    ReadFloat(row, node.skyTurbidity) &&
                    ReadFloat(row, node.skyRayleigh) &&
                    ReadFloat(row, node.skyMie) &&
                    ReadFloat(row, node.skyMieDirectionalG) &&
                    ReadFloat(row, node.skyExposure) &&
                    ReadFloat(row, node.skySunIntensity) &&
                    ReadFloat(row, node.skySunDiscIntensity) &&
                    ReadFloat(row, node.skyAmbientIntensity) &&
                    ReadFlag(row, node.skyEnableSunDisc) &&
                    ReadFlag(row, legacySkyFlag) &&
                    ReadFloat(row, legacySkyValue) &&
                    ReadFloat(row, legacySkyValue) &&
                    ReadFloat(row, legacySkyValue) &&
                    ReadFloat(row, legacySkyValue) &&
                    ReadFloat(row, legacySkyValue) &&
                    ReadFloat(row, legacySkyValue) &&
                    ReadFlag(row, node.skyEnableStars) &&
                    ReadFloat(row, node.skyStarIntensity);
            for (float& value : node.skyZenithColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyHorizonColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyGroundColor) valid = valid && ReadFloat(row, value);

            node.hasSky = true;
        } else if (tag == "WATER" || tag == "LIGHT" || tag == "MESHPART" ||
                   tag == "ANIMACAO" || tag == "KEYFRAME" ||
                   tag == "SKY2") {
            // Records written by the editor for Water3D/Light3D/mesh parts
            // and the current sky format. The generated game reads the
            // scene files from assets, so export only needs to accept them.
            valid = true;
        } else {
            error = "Registro de cena desconhecido: " + tag;
            return false;
        }
        if (!valid) {
            error = "Registro " + tag + " inválido no nó " + std::to_string(node.id) + ".";
            return false;
        }
    }

    if (scene.nodes.empty()) {
        error = "A cena não contém nós.";
        return false;
    }

    std::size_t rootCount = 0;
    std::unordered_map<uint32_t, std::vector<std::size_t>> children;
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
        const auto parentId = scene.nodes[i].parentId;
        if (parentId == 0) {
            scene.rootIndex = i;
            ++rootCount;
        } else if (nodeIndices.find(parentId) == nodeIndices.end()) {
            error = "A cena referencia um nó pai inexistente.";
            return false;
        } else {
            children[parentId].push_back(i);
        }
    }
    if (rootCount != 1) {
        error = "A cena precisa ter exatamente um nó raiz.";
        return false;
    }

    std::vector<bool> visited(scene.nodes.size(), false);
    std::vector<std::size_t> pending{scene.rootIndex};
    std::size_t reached = 0;
    while (!pending.empty()) {
        const std::size_t index = pending.back();
        pending.pop_back();
        if (visited[index]) continue;
        visited[index] = true;
        ++reached;
        const auto childNodes = children.find(scene.nodes[index].id);
        if (childNodes != children.end()) {
            pending.insert(pending.end(), childNodes->second.begin(), childNodes->second.end());
        }
    }
    if (reached != scene.nodes.size()) {
        error = "A hierarquia da cena contém ciclos ou nós desconectados.";
        return false;
    }
    return true;
}

std::string EscapeCppString(const std::string& value) {
    std::ostringstream escaped;
    for (unsigned char ch : value) {
        switch (ch) {
            case '\\': escaped << "\\\\"; break;
            case '"': escaped << "\\\""; break;
            case '\n': escaped << "\\n"; break;
            case '\r': escaped << "\\r"; break;
            case '\t': escaped << "\\t"; break;
            default:
                if (ch < 32 || ch == 127) {
                    escaped << '\\'
                            << static_cast<char>('0' + ((ch >> 6) & 7))
                            << static_cast<char>('0' + ((ch >> 3) & 7))
                            << static_cast<char>('0' + (ch & 7));
                } else {
                    escaped << static_cast<char>(ch);
                }
                break;
        }
    }
    return escaped.str();
}

std::string FloatLiteral(float value) {
    std::ostringstream literal;
    literal << std::setprecision(std::numeric_limits<float>::max_digits10) << value;
    std::string result = literal.str();
    if (result.find_first_of(".eE") == std::string::npos) result += ".0";
    return result + 'f';
}

std::string SafeIdentifier(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (unsigned char ch : value) {
        result.push_back(std::isalnum(ch) || ch == '_' ? static_cast<char>(ch) : '_');
    }
    if (result.empty() || std::isdigit(static_cast<unsigned char>(result.front()))) {
        result.insert(result.begin(), '_');
    }
    return result;
}

void EmitScene(std::ostringstream& output, const std::string& functionName,
               const SceneData& scene) {
    output << "std::shared_ptr<Sharp::Functions::SceneNode> " << functionName << "() {\n"
           << "    std::vector<std::shared_ptr<Sharp::Functions::SceneNode>> nodes;\n"
           << "    nodes.reserve(" << scene.nodes.size() << ");\n";
    for (const auto& node : scene.nodes) {
        output << "    nodes.push_back(std::make_shared<Sharp::Functions::SceneNode>("
               << node.id << "u, \"" << EscapeCppString(node.name) << "\", \""
               << EscapeCppString(node.type) << "\"));\n";
    }
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
        const auto& node = scene.nodes[i];
        output << "    {\n";
        const char* arrays[] = {"position", "rotation", "scale", "color"};
        const float* values[] = {node.position, node.rotation, node.scale, node.color};
        const std::size_t sizes[] = {3, 3, 3, 4};
        for (std::size_t array = 0; array < 4; ++array) {
            for (std::size_t component = 0; component < sizes[array]; ++component) {
                output << "        nodes[" << i << "]->" << arrays[array] << "["
                       << component << "] = " << FloatLiteral(values[array][component]) << ";\n";
            }
        }
        output << "        nodes[" << i << "]->visible = " << (node.visible ? "true" : "false") << ";\n"
               << "        nodes[" << i << "]->hasCollision = "
               << (node.hasCollision ? "true" : "false") << ";\n"
               << "        nodes[" << i << "]->isRigidBody = "
               << (node.isRigidBody ? "true" : "false") << ";\n"
               << "        nodes[" << i << "]->bodyType = static_cast<Sharp::Functions::PhysicsBodyType>("
               << node.bodyType << ");\n"
               << "        nodes[" << i << "]->mass = " << FloatLiteral(node.mass) << ";\n"
               << "        nodes[" << i << "]->friction = " << FloatLiteral(node.friction) << ";\n"
               << "        nodes[" << i << "]->bounce = " << FloatLiteral(node.bounce) << ";\n"
               << "        nodes[" << i << "]->collisionShape = " << node.collisionShape << ";\n"
               << "        nodes[" << i << "]->texturePath = \"" << EscapeCppString(node.texturePath) << "\";\n"
               << "        nodes[" << i << "]->meshPath = \"" << EscapeCppString(node.meshPath) << "\";\n"
               << "        nodes[" << i << "]->scriptPath = \"" << EscapeCppString(node.scriptPath) << "\";\n"
               << "        nodes[" << i << "]->hasSkySettings = " << (node.hasSky ? "true" : "false") << ";\n";
        // Agua/luz/animacao/parte de mesh: sem isto o jogo
        // transpilado nascia sem esses dados (so o APK tinha).
        output << "        nodes[" << i << "]->meshPartIndex = " << node.meshPartIndex << ";\n";
        {
            const std::pair<const char*, const float*> waterColors[] = {
                {"waterColor", node.waterColor}, {"waterShallowColor", node.waterShallowColor},
                {"waterDeepColor", node.waterDeepColor}};
            for (const auto& color : waterColors)
                for (std::size_t c = 0; c < 4; ++c)
                    output << "        nodes[" << i << "]->" << color.first << "[" << c << "] = "
                           << FloatLiteral(color.second[c]) << ";\n";
            const std::pair<const char*, float> waterFloats[] = {
                {"waterWaveSpeed", node.waterWaveSpeed}, {"waterWaveHeight", node.waterWaveHeight},
                {"waterWaveScale", node.waterWaveScale}, {"waterChoppiness", node.waterChoppiness},
                {"waterSpecularIntensity", node.waterSpecularIntensity},
                {"waterFoamIntensity", node.waterFoamIntensity}, {"waterDensity", node.waterDensity},
                {"waterWidth", node.waterWidth}, {"waterLength", node.waterLength}};
            for (const auto& prop : waterFloats)
                output << "        nodes[" << i << "]->" << prop.first << " = "
                       << FloatLiteral(prop.second) << ";\n";
            for (std::size_t c = 0; c < 3; ++c)
                output << "        nodes[" << i << "]->waterFlow[" << c << "] = "
                       << FloatLiteral(node.waterFlow[c]) << ";\n";
            output << "        nodes[" << i << "]->waterFxQuality = " << node.waterFxQuality << ";\n"
                   << "        nodes[" << i << "]->waterRays = " << (node.waterRays ? "true" : "false") << ";\n"
                   << "        nodes[" << i << "]->waterCaustics = " << (node.waterCaustics ? "true" : "false") << ";\n"
                   << "        nodes[" << i << "]->lightType = " << node.lightType << ";\n"
                   << "        nodes[" << i << "]->lightIntensity = " << FloatLiteral(node.lightIntensity) << ";\n"
                   << "        nodes[" << i << "]->lightRange = " << FloatLiteral(node.lightRange) << ";\n"
                   << "        nodes[" << i << "]->lightConeAngle = " << FloatLiteral(node.lightConeAngle) << ";\n"
                   << "        nodes[" << i << "]->animDuration = " << FloatLiteral(node.animDuration) << ";\n"
                   << "        nodes[" << i << "]->animLoop = " << (node.animLoop ? "true" : "false") << ";\n"
                   << "        nodes[" << i << "]->animAutoplay = " << (node.animAutoplay ? "true" : "false") << ";\n";
            for (std::size_t c = 0; c < 3; ++c)
                output << "        nodes[" << i << "]->lightColor[" << c << "] = "
                       << FloatLiteral(node.lightColor[c]) << ";\n";
            for (const auto& key : node.animKeyframes) {
                output << "        nodes[" << i << "]->animKeyframes.push_back({"
                       << FloatLiteral(key.time) << ", {"
                       << FloatLiteral(key.position[0]) << ", " << FloatLiteral(key.position[1]) << ", " << FloatLiteral(key.position[2]) << "}, {"
                       << FloatLiteral(key.rotation[0]) << ", " << FloatLiteral(key.rotation[1]) << ", " << FloatLiteral(key.rotation[2]) << "}, {"
                       << FloatLiteral(key.scale[0]) << ", " << FloatLiteral(key.scale[1]) << ", " << FloatLiteral(key.scale[2]) << "}});\n";
            }
        }
        if (node.hasSky) {
            output << "        nodes[" << i << "]->skyEnabled = " << (node.skyEnabled ? "true" : "false") << ";\n";
            for (std::size_t component = 0; component < 3; ++component) {
                output << "        nodes[" << i << "]->skySunDirection[" << component << "] = "
                       << FloatLiteral(node.skySunDirection[component]) << ";\n";
            }
            const std::pair<const char*, float> skyFloats[] = {
                {"skyTurbidity", node.skyTurbidity}, {"skyRayleigh", node.skyRayleigh},
                {"skyMie", node.skyMie}, {"skyMieDirectionalG", node.skyMieDirectionalG},
                {"skyExposure", node.skyExposure}, {"skySunIntensity", node.skySunIntensity},
                {"skySunDiscIntensity", node.skySunDiscIntensity}, {"skyAmbientIntensity", node.skyAmbientIntensity},
                {"skyStarIntensity", node.skyStarIntensity},
                {"skySunDiscSize", node.skySunDiscSize}, {"skySunGlare", node.skySunGlare},
                {"skyGodRaysIntensity", node.skyGodRaysIntensity},
                {"skyShadowStrength", node.skyShadowStrength}
            };
            for (const auto& property : skyFloats) {
                output << "        nodes[" << i << "]->" << property.first << " = "
                       << FloatLiteral(property.second) << ";\n";
            }
            const std::pair<const char*, bool> skyBools[] = {
                {"skyEnableSunDisc", node.skyEnableSunDisc},
                {"skyEnableStars", node.skyEnableStars},
                {"skyEnableGodRays", node.skyEnableGodRays}
            };
            for (const auto& property : skyBools) {
                output << "        nodes[" << i << "]->" << property.first << " = "
                       << (property.second ? "true" : "false") << ";\n";
            }
            for (std::size_t c = 0; c < 3; ++c)
                output << "        nodes[" << i << "]->skySunColor[" << c << "] = "
                       << FloatLiteral(node.skySunColor[c]) << ";\n";
            const std::pair<const char*, const float*> skyColors[] = {
                {"skyZenithColor", node.skyZenithColor},
                {"skyHorizonColor", node.skyHorizonColor},
                {"skyGroundColor", node.skyGroundColor}
            };
            for (const auto& color : skyColors) {
                for (std::size_t component = 0; component < 4; ++component) {
                    output << "        nodes[" << i << "]->" << color.first << "["
                           << component << "] = " << FloatLiteral(color.second[component]) << ";\n";
                }
            }
        }
        output << "    }\n";
    }
    std::unordered_map<uint32_t, std::size_t> indices;
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) indices.emplace(scene.nodes[i].id, i);
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
        if (scene.nodes[i].parentId != 0) {
            output << "    nodes[" << indices.at(scene.nodes[i].parentId)
                   << "]->AddChild(nodes[" << i << "]);\n";
        }
    }
    output << "    return nodes[" << scene.rootIndex << "];\n"
           << "}\n\n";
}

void SetError(std::string* outError, const std::string& message) {
    if (outError) *outError = message;
}

bool IsWithinDirectory(const fs::path& directory, const fs::path& candidate) {
    const fs::path relative = candidate.lexically_relative(directory);
    if (relative.empty() || relative == ".") return true;
    return !relative.is_absolute() && *relative.begin() != "..";
}

std::string EscapeCMakeString(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char character : value) {
        if (character == '\\' || character == '"') escaped.push_back('\\');
        escaped.push_back(character);
    }
    return escaped;
}

bool WriteTextFile(const fs::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) return false;
    output << contents;
    return static_cast<bool>(output);
}

bool CopyProjectTree(const fs::path& source, const fs::path& destination,
                     std::string& error) {
    std::error_code ec;
    if (!fs::is_directory(source, ec)) {
        if (ec == std::errc::no_such_file_or_directory || !ec) return true;
        error = "Não foi possível acessar " + source.filename().string() + ".";
        return false;
    }
    for (fs::recursive_directory_iterator it(source, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) {
            error = "Não foi possível listar " + source.filename().string() + ".";
            return false;
        }
        if (it->is_symlink(ec)) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec) || ec) continue;
        const fs::path target = destination / it->path().lexically_relative(source);
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            error = "Não foi possível criar a estrutura de dados do jogo.";
            return false;
        }
        fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            error = "Não foi possível copiar o arquivo " +
                    it->path().filename().string() + " para os dados do jogo.";
            return false;
        }
    }
    if (ec) {
        error = "Não foi possível concluir a cópia dos dados do jogo.";
        return false;
    }
    return true;
}

bool ReadPlayerArtifact(const std::string& fileName, std::vector<uint8_t>& bytes,
                        fs::path& sourcePath) {
#if defined(__ANDROID__)
    if (Platform::AndroidAssetManager::ReadAsset("players/" + fileName, bytes)) return true;
#endif
    std::vector<fs::path> candidates;
    if (const char* assetDirectory = std::getenv("SHARP_PLAYER_ASSET_DIR")) {
        if (*assetDirectory) candidates.emplace_back(fs::path(assetDirectory) / fileName);
    }
    candidates.emplace_back(fs::current_path() / "assets" / "players" / fileName);
#if defined(SHARP_ENGINE_SOURCE_DIR) && !defined(__ANDROID__)
    candidates.emplace_back(fs::path(SHARP_ENGINE_SOURCE_DIR) / "assets" / "players" / fileName);
#endif
    for (const auto& candidate : candidates) {
        std::ifstream input(candidate, std::ios::binary);
        if (!input) continue;
        input.seekg(0, std::ios::end);
        const auto length = input.tellg();
        if (length <= 0) continue;
        bytes.resize(static_cast<std::size_t>(length));
        input.seekg(0, std::ios::beg);
        input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!input) {
            bytes.clear();
            continue;
        }
        sourcePath = candidate;
        return true;
    }
    return false;
}

bool WriteBinaryFile(const fs::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(output);
}

std::string BuildGameMain(
    const std::vector<std::string>& sceneFunctions,
    const std::vector<std::string>& scriptFunctions
) {
    std::ostringstream source;
    source << R"(#include "GeneratedProject.hpp"
#include "Engine/2D/Engine2D.hpp"
#include "Engine/2D/Renderer/SoftwareRenderer2D.hpp"
#include "Engine/Scripting/ShScripts/Runtime/ShRuntime.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

void RenderNode(
    Sharp::Renderer::SoftwareRenderer2D& renderer,
    const std::shared_ptr<Sharp::Functions::SceneNode>& node,
    float parentX = 0.0f,
    float parentY = 0.0f,
    float parentRotation = 0.0f,
    float parentScaleX = 1.0f,
    float parentScaleY = 1.0f
) {
    if (!node || !node->visible) return;
    const float x = parentX + node->position[0];
    const float y = parentY + node->position[1];
    const float rotation = parentRotation + node->rotation[2];
    const float scaleX = parentScaleX * node->scale[0];
    const float scaleY = parentScaleY * node->scale[1];
    if (node->type == "Sprite2D" || node->type == "Button" ||
        node->type == "Control" || node->type == "Label") {
        const Sharp::Renderer::Color color(
            node->color[0], node->color[1], node->color[2], node->color[3]);
        const Sharp::Math::Vector2 center(
            480.0f + x, 270.0f - y);
        const Sharp::Math::Vector2 size(
            std::max(1.0f, 64.0f * std::abs(scaleX)),
            std::max(1.0f, 64.0f * std::abs(scaleY)));
        renderer.DrawRotatedQuad(
            center, size, rotation * 0.01745329251994329577f, color);
    }
    for (const auto& child : node->children) {
        RenderNode(renderer, child, x, y, rotation, scaleX, scaleY);
    }
}

} // namespace

int main(int argc, char** argv) {
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--headless") headless = true;
    }

    Sharp::Renderer::WindowConfig config;
    config.title = "Sharp Engine Game";
    config.width = 960;
    config.height = 540;
    config.headless = headless;
    auto window = Sharp::Renderer::Window2D::Create(config);
    if (!window || !window->IsOpen()) {
        std::cerr << "Não foi possível abrir a janela do jogo.\n";
        return 1;
    }

    Sharp::Scripting::ShRuntime runtime;
    runtime.SetOutput([](const std::string& line) { std::cout << line << '\n'; });
)";
    for (const auto& functionName : scriptFunctions) {
        source << "    if (!Sharp::Scripting::Generated::" << functionName
               << "(runtime)) {\n"
               << "        std::cerr << \"Falha ao executar um script do projeto.\\n\";\n"
               << "        return 1;\n"
               << "    }\n";
    }
    source << R"(
    std::vector<std::shared_ptr<Sharp::Functions::SceneNode>> scenes;
)";
    for (const auto& functionName : sceneFunctions) {
        source << "    scenes.push_back(Sharp::GeneratedProject::"
               << functionName << "());\n";
    }
    source << R"(
    auto framebuffer = std::make_shared<Sharp::Renderer::Framebuffer>(
        window->GetWidth(), window->GetHeight(),
        Sharp::Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Sharp::Renderer::SoftwareRenderer2D renderer(framebuffer);
    while (window->IsOpen()) {
        if (!window->PollEvents()) break;
        renderer.Clear(Sharp::Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        if (!scenes.empty()) RenderNode(renderer, scenes.front());
        window->Present(*framebuffer);
        if (window->IsHeadless()) break;
    }
    window->Close();
    return 0;
}
)";
    return source.str();
}

std::string QuoteShellArgument(const std::string& argument) {
    std::string quoted = "'";
    for (char character : argument) {
        if (character == '\'') quoted += "'\\''";
        else quoted.push_back(character);
    }
    quoted.push_back('\'');
    return quoted;
}

} // namespace

bool CppProjectExporter::ExportProject(
    const std::string& projectPath,
    const std::string& outputDirectory,
    std::string* outError
) {
    std::error_code ec;
    const fs::path root = fs::absolute(projectPath, ec).lexically_normal();
    if (ec) {
        SetError(outError, "Não foi possível resolver a pasta do projeto.");
        return false;
    }
    if (!fs::is_directory(root, ec) || ec ||
        !fs::is_regular_file(root / "project.sharp", ec) || ec) {
        SetError(outError, "Selecione uma pasta válida de projeto Sharp Engine.");
        return false;
    }
    const fs::path outputDir = fs::absolute(outputDirectory, ec).lexically_normal();
    if (ec) {
        SetError(outError, "Não foi possível resolver a pasta de saída.");
        return false;
    }
    const fs::path canonicalRoot = fs::weakly_canonical(root, ec);
    if (ec) {
        SetError(outError, "Não foi possível resolver a pasta real do projeto.");
        return false;
    }
    const fs::path canonicalOutput = fs::weakly_canonical(outputDir, ec);
    if (ec) {
        SetError(outError, "Não foi possível resolver a pasta real de saída.");
        return false;
    }
    if (IsWithinDirectory(canonicalRoot, canonicalOutput)) {
        SetError(outError, "A pasta de saída precisa ficar fora da pasta do projeto.");
        return false;
    }

    std::vector<fs::path> sceneFiles;
    std::vector<fs::path> scriptFiles;
    for (const auto& entry : fs::recursive_directory_iterator(root / "Scenes", ec)) {
        if (ec) {
            SetError(outError, "Não foi possível listar as cenas do projeto.");
            return false;
        }
        if (entry.is_regular_file(ec) && entry.path().extension() == ".shcn") {
            sceneFiles.push_back(entry.path());
        }
        if (ec) {
            SetError(outError, "Não foi possível consultar os arquivos de cena.");
            return false;
        }
    }
    if (ec) {
        if (ec != std::errc::no_such_file_or_directory) {
            SetError(outError, "Não foi possível abrir a pasta Scenes do projeto.");
            return false;
        }
        ec.clear();
    }
    for (const auto& entry : fs::recursive_directory_iterator(root / "Scripts", ec)) {
        if (ec) {
            SetError(outError, "Não foi possível listar os scripts do projeto.");
            return false;
        }
        if (entry.is_regular_file(ec) &&
            entry.path().extension() == ".shscripts") {
            scriptFiles.push_back(entry.path());
        }
        if (ec) {
            SetError(outError, "Não foi possível consultar os arquivos de script.");
            return false;
        }
    }
    if (ec && ec != std::errc::no_such_file_or_directory) {
        SetError(outError, "Não foi possível abrir a pasta Scripts do projeto.");
        return false;
    }

    std::sort(sceneFiles.begin(), sceneFiles.end());
    std::ifstream projectConfig(root / "project.sharp");
    if (!projectConfig.is_open()) {
        SetError(outError, "Não foi possível ler project.sharp para localizar a cena principal.");
        return false;
    }
    std::string mainScenePath;
    std::string configLine;
    constexpr const char* mainSceneKey = "mainScene=";
    while (std::getline(projectConfig, configLine)) {
        if (!configLine.empty() && configLine.back() == '\r') configLine.pop_back();
        if (configLine.compare(0, std::char_traits<char>::length(mainSceneKey), mainSceneKey) == 0) {
            mainScenePath = configLine.substr(std::char_traits<char>::length(mainSceneKey));
            std::replace(mainScenePath.begin(), mainScenePath.end(), '\\', '/');
            break;
        }
    }
    if (!mainScenePath.empty()) {
        const auto mainScene = std::find_if(sceneFiles.begin(), sceneFiles.end(),
            [&](const fs::path& path) {
                return fs::relative(path, root).generic_string() == mainScenePath;
            });
        if (mainScene != sceneFiles.end()) {
            std::rotate(sceneFiles.begin(), mainScene, std::next(mainScene));
        }
    }
    std::sort(scriptFiles.begin(), scriptFiles.end());
    std::vector<std::string> sceneFunctions;
    std::vector<std::string> scriptFunctions;
    std::ostringstream generated;
    generated << "namespace Sharp::GeneratedProject {\n\n";

    std::size_t index = 0;
    for (const auto& path : sceneFiles) {
        std::ifstream input(path);
        if (!input.is_open()) {
            SetError(outError, "Não foi possível abrir a cena: " +
                               fs::relative(path, root).generic_string());
            return false;
        }
        SceneData scene;
        std::string error;
        if (!Engine::Scene::ParseScene(input, scene, error)) {
            SetError(outError, fs::relative(path, root).generic_string() + ": " + error);
            return false;
        }
        const std::string functionName = "CreateScene_" + std::to_string(index++) + "_" +
                                         SafeIdentifier(path.stem().string());
        sceneFunctions.push_back(functionName);
        EmitScene(generated, functionName, scene);
    }

    generated << "} // namespace Sharp::GeneratedProject\n\n";
    index = 0;
    Scripting::CppTranspiler transpiler;
    for (const auto& path : scriptFiles) {
        std::ifstream input(path, std::ios::binary);
        if (!input.is_open()) {
            SetError(outError, "Não foi possível abrir o script: " +
                               fs::relative(path, root).generic_string());
            return false;
        }
        const std::string source((std::istreambuf_iterator<char>(input)),
                                 std::istreambuf_iterator<char>());
        const std::string relativePath = fs::relative(path, root).generic_string();
        const std::string functionName = "RunScript_" + std::to_string(index++) + "_" +
                                         SafeIdentifier(path.stem().string());
        scriptFunctions.push_back(functionName);
        const auto result = transpiler.Transpile(source, relativePath, functionName);
        if (!result.Success) {
            std::ostringstream message;
            message << relativePath;
            for (const auto& diagnostic : result.Diagnostics) message << '\n' << diagnostic;
            SetError(outError, message.str());
            return false;
        }
        generated << result.Source << '\n';
    }
    fs::create_directories(outputDir, ec);
    if (ec) {
        SetError(outError, "Não foi possível criar a pasta externa de saída.");
        return false;
    }
    std::ostringstream header;
    header << "#pragma once\n"
           << "#include \"Functions/Editor/EditorProject.hpp\"\n"
           << "#include \"Engine/Scripting/ShScripts/ShScripts.hpp\"\n"
           << "#include <memory>\n\n"
           << "namespace Sharp::GeneratedProject {\n";
    for (const auto& functionName : sceneFunctions) {
        header << "std::shared_ptr<Sharp::Functions::SceneNode> " << functionName << "();\n";
    }
    header << "}\n\nnamespace Sharp::Scripting::Generated {\n";
    for (const auto& functionName : scriptFunctions) {
        header << "bool " << functionName << "(Sharp::Scripting::ShRuntime& runtime);\n";
    }
    header << "}\n";

    if (!WriteTextFile(outputDir / "GeneratedProject.hpp", header.str())) {
        SetError(outError, "Não foi possível gravar GeneratedProject.hpp na pasta de saída.");
        return false;
    }

    if (!WriteTextFile(
            outputDir / "GeneratedProject.cpp",
            "#include \"GeneratedProject.hpp\"\n\n" + generated.str())) {
        SetError(outError, "Não foi possível gravar GeneratedProject.cpp na pasta de saída.");
        return false;
    }

#if defined(SHARP_ENGINE_SOURCE_DIR)
    const fs::path engineRoot = fs::path(SHARP_ENGINE_SOURCE_DIR);
#else
    const fs::path engineRoot = fs::current_path();
#endif
    std::ostringstream cmake;
    cmake << "cmake_minimum_required(VERSION 3.16)\n"
          << "project(SharpGeneratedGame LANGUAGES C CXX)\n"
          << "set(CMAKE_CXX_STANDARD 20)\n"
          << "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
          << "set(CMAKE_RUNTIME_OUTPUT_DIRECTORY \"${CMAKE_BINARY_DIR}/package\")\n"
          << "add_subdirectory(\"" << EscapeCMakeString(engineRoot.generic_string())
          << "\" \"${CMAKE_BINARY_DIR}/sharp-engine\")\n"
          << "add_executable(SharpGeneratedGame main.cpp GeneratedProject.cpp)\n"
          << "target_link_libraries(SharpGeneratedGame PRIVATE Engine2D Engine3D Functions ShScripts)\n"
          << "target_include_directories(SharpGeneratedGame PRIVATE \""
          << EscapeCMakeString(engineRoot.generic_string()) << "\")\n"
          << "if(EXISTS \"${CMAKE_CURRENT_SOURCE_DIR}/Assets\")\n"
          << "    file(COPY \"${CMAKE_CURRENT_SOURCE_DIR}/Assets\" DESTINATION \"${CMAKE_BINARY_DIR}/package\")\n"
          << "endif()\n";
    if (!WriteTextFile(outputDir / "CMakeLists.txt", cmake.str()) ||
        !WriteTextFile(outputDir / "main.cpp", BuildGameMain(sceneFunctions, scriptFunctions))) {
        SetError(outError, "Não foi possível gravar os arquivos de build do jogo.");
        return false;
    }

    const fs::path projectAssets = root / "Assets";
    if (fs::is_directory(projectAssets, ec) && !ec) {
        fs::copy(projectAssets, outputDir / "Assets",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) {
            SetError(outError, "Não foi possível copiar os assets para a pasta externa de saída.");
            return false;
        }
    }
    if (outError) outError->clear();
    return true;
}


// ---- Android: transpiled C++ -> complete Android project (APK/AAB) ----
// The engine transpiles scenes + .shscripts to C++ (GeneratedProject.cpp).
// Compiling that C++ into an APK/AAB needs the Android NDK + Gradle, which
// do not run on the phone, so the export assembles the full Android project
// (manifest with the app identity/permissions, Gradle, CMake compiling the
// generated code with the engine libs, assets, icon) and zips it. The
// build-game GitHub Actions workflow compiles that zip into APK or AAB.
struct AndroidIdentity {
    std::string appName;
    std::string packageName;
    std::string versionName = "1.0.0";
    int versionCode = 1;
    std::vector<std::string> permissions;
};

std::string XmlEscape(const std::string& value) {
    std::string out;
    for (char c : value) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += c;
        }
    }
    return out;
}

AndroidIdentity ReadAndroidIdentity(const fs::path& root, const std::string& fallbackName) {
    AndroidIdentity id;
    id.appName = fallbackName;
    std::ifstream input(root / "project.sharp");
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "appName" && !value.empty()) id.appName = value;
        else if (key == "name" && id.appName == fallbackName && !value.empty()) id.appName = value;
        else if (key == "packageName") id.packageName = value;
        else if (key == "versionName" && !value.empty()) id.versionName = value;
        else if (key == "versionCode") {
            try { id.versionCode = std::max(1, std::stoi(value)); } catch (...) {}
        } else if (key == "permissions") {
            std::stringstream stream(value);
            std::string item;
            while (std::getline(stream, item, ',')) {
                if (!item.empty()) id.permissions.push_back(item);
            }
        }
    }
    if (id.packageName.empty()) {
        std::string slug;
        for (char c : fallbackName) {
            if (std::isalnum(static_cast<unsigned char>(c))) {
                slug += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }
        if (slug.empty()) slug = "jogo";
        id.packageName = "com.kivorny." + slug;
    }
    return id;
}

bool WriteAndroidProject(const fs::path& root, const fs::path& outputDir,
                         const AndroidIdentity& id, std::string* outError) {
    std::error_code ec;
    const fs::path app = outputDir / "app";
    const fs::path mainDir = app / "src" / "main";
    fs::create_directories(mainDir / "cpp", ec);
    fs::create_directories(mainDir / "assets" / "game", ec);
    fs::create_directories(mainDir / "res" / "mipmap-xxxhdpi", ec);
    if (ec) { SetError(outError, "Não foi possível criar o projeto Android."); return false; }

    // Transpile scenes + .shscripts to C++ into app/src/main/cpp.
    std::string genError;
    if (!CppProjectExporter::ExportProject(root.string(), (mainDir / "cpp").string(), &genError)) {
        SetError(outError, genError);
        return false;
    }

    std::ostringstream manifest;
    manifest << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
             << "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">\n"
             << "    <uses-feature android:glEsVersion=\"0x00030000\" android:required=\"true\" />\n";
    for (const auto& perm : id.permissions) {
        manifest << "    <uses-permission android:name=\"" << XmlEscape(perm) << "\" />\n";
    }
    manifest << "    <application android:label=\"" << XmlEscape(id.appName)
             << "\" android:icon=\"@mipmap/ic_launcher\""
             << " android:theme=\"@android:style/Theme.NoTitleBar.Fullscreen\""
             << " android:hardwareAccelerated=\"true\" android:hasCode=\"true\">\n"
             << "        <activity android:name=\"android.app.NativeActivity\""
             << " android:exported=\"true\" android:screenOrientation=\"landscape\""
             << " android:configChanges=\"orientation|keyboardHidden|screenSize\">\n"
             << "            <meta-data android:name=\"android.app.lib_name\""
             << " android:value=\"sharp_engine\" />\n"
             << "            <intent-filter>\n"
             << "                <action android:name=\"android.intent.action.MAIN\" />\n"
             << "                <category android:name=\"android.intent.category.LAUNCHER\" />\n"
             << "            </intent-filter>\n"
             << "        </activity>\n"
             << "    </application>\n</manifest>\n";
    if (!WriteTextFile(mainDir / "AndroidManifest.xml", manifest.str())) {
        SetError(outError, "Não foi possível gravar o AndroidManifest.xml.");
        return false;
    }

    std::ostringstream gradle;
    gradle << "plugins { id 'com.android.application' }\n"
           << "android {\n"
           << "    namespace '" << id.packageName << "'\n"
           << "    compileSdk 34\n"
           << "    defaultConfig {\n"
           << "        applicationId \"" << id.packageName << "\"\n"
           << "        minSdk 21\n        targetSdk 34\n"
           << "        versionCode " << id.versionCode << "\n"
           << "        versionName \"" << id.versionName << "\"\n"
           << "        ndk { abiFilters 'arm64-v8a' }\n"
           << "        externalNativeBuild { cmake { cppFlags \"-std=c++20 -O2\""
           << " arguments \"-DANDROID_STL=c++_static\" } }\n"
           << "    }\n"
           << "    externalNativeBuild { cmake { path \"src/main/cpp/CMakeLists.txt\""
           << " version \"3.22.1+\" } }\n"
           << "    buildTypes { release { minifyEnabled false } }\n"
           << "}\n";
    if (!WriteTextFile(app / "build.gradle", gradle.str()) ||
        !WriteTextFile(outputDir / "settings.gradle",
                       "rootProject.name = 'SharpGame'\ninclude ':app'\n") ||
        !WriteTextFile(outputDir / "build.gradle",
                       "plugins { id 'com.android.application' version '8.5.2' apply false }\n") ||
        !WriteTextFile(outputDir / "gradle.properties",
                       "android.useAndroidX=true\norg.gradle.jvmargs=-Xmx2g\n")) {
        SetError(outError, "Não foi possível gravar os arquivos Gradle.");
        return false;
    }

    // CMake: engine libs + transpiled game code in the sharp_engine library.
    const std::string cmake =
        "cmake_minimum_required(VERSION 3.16)\n"
        "project(SharpGame LANGUAGES C CXX)\n"
        "set(CMAKE_CXX_STANDARD 20)\n"
        "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
        "if(NOT DEFINED SHARP_ENGINE_DIR)\n"
        "    set(SHARP_ENGINE_DIR \"$ENV{SHARP_ENGINE_DIR}\")\n"
        "endif()\n"
        "add_subdirectory(\"${SHARP_ENGINE_DIR}\" \"${CMAKE_BINARY_DIR}/sharp-engine\")\n"
        "target_sources(sharp_engine PRIVATE\n"
        "    \"${CMAKE_CURRENT_SOURCE_DIR}/GeneratedProject.cpp\")\n"
        "target_compile_definitions(sharp_engine PRIVATE SHARP_GENERATED_GAME=1)\n"
        "target_include_directories(sharp_engine PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}\")\n";
    if (!WriteTextFile(mainDir / "cpp" / "CMakeLists.txt", cmake)) {
        SetError(outError, "Não foi possível gravar o CMakeLists.txt do jogo.");
        return false;
    }

    // Game data + icon.
    fs::copy_file(root / "project.sharp", mainDir / "assets" / "game" / "project.sharp",
                  fs::copy_options::overwrite_existing, ec);
    for (const char* folder : {"Scenes", "Scripts", "Assets"}) {
        std::string copyError;
        if (fs::is_directory(root / folder, ec)) {
            if (!CopyProjectTree(root / folder, mainDir / "assets" / "game" / folder, copyError)) {
                SetError(outError, copyError);
                return false;
            }
        }
    }
    if (fs::is_regular_file(root / "icon.png", ec)) {
        fs::copy_file(root / "icon.png", mainDir / "res" / "mipmap-xxxhdpi" / "ic_launcher.png",
                      fs::copy_options::overwrite_existing, ec);
    }
    WriteTextFile(outputDir / "build-android.sh", R"SHARP_SH(#!/data/data/com.termux/files/usr/bin/bash
# Sharp Engine - compila o jogo exportado em APK/AAB no proprio celular (Termux)
# Uso: bash build-android.sh [apk|aab]
set -e
FORMATO="${1:-apk}"
cd "$(dirname "$0")"

echo "== Sharp Engine: build Android no aparelho =="
for cmd in clang++ aapt2 apksigner zipalign zip; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    echo "Falta $cmd. Instala com: pkg install clang aapt2 apksigner zipalign zip"
    exit 1
  fi
done

# Codigo da Engine (libs + AndroidWindow) - clona se nao tiver
ENGINE_DIR="${SHARP_ENGINE_DIR:-$HOME/Sharp-Engine}"
if [ ! -d "$ENGINE_DIR/Engine" ]; then
  echo "Baixando o codigo da Sharp Engine..."
  git clone --depth 1 https://github.com/kivorny/Sharp-Engine.git "$ENGINE_DIR"
fi

mkdir -p build/lib/arm64-v8a build/obj
echo "== Compilando C++ transpilado + Engine (arm64) =="
# Fontes da Engine + codigo gerado do jogo
find "$ENGINE_DIR/Engine" "$ENGINE_DIR/Functions" "$ENGINE_DIR/Interface" \
  -name '*.cpp' > build/sources.txt
echo "app/src/main/cpp/GeneratedProject.cpp" >> build/sources.txt
echo "$ENGINE_DIR/Platform/Android/AndroidWindow.cpp" >> build/sources.txt

clang++ -std=c++20 -O2 -fPIC -shared \
  -DSHARP_GENERATED_GAME=1 \
  -I"$ENGINE_DIR" -Iapp/src/main/cpp \
  -I"$ENGINE_DIR/Interface/ThirdParty/imgui" \
  -I"$ENGINE_DIR/Interface/ThirdParty/imgui/backends" \
  @build/sources.txt \
  -o build/lib/arm64-v8a/libsharp_engine.so \
  -lEGL -lGLESv3 -landroid -llog -lm -ldl

echo "== Empacotando APK =="
aapt2 compile --dir app/src/main/res -o build/res.zip 2>/dev/null || true
aapt2 link -o build/jogo-unsigned.apk \
  -I "$PREFIX/share/aapt2/android.jar" \
  --manifest app/src/main/AndroidManifest.xml \
  build/res.zip 2>/dev/null || \
aapt2 link -o build/jogo-unsigned.apk \
  --manifest app/src/main/AndroidManifest.xml

cd build
zip -q -r jogo-unsigned.apk lib
cd ..
if [ -d app/src/main/assets ]; then
  (cd app/src/main && zip -q -r ../../../build/jogo-unsigned.apk assets)
fi

zipalign -f 4 build/jogo-unsigned.apk build/jogo-aligned.apk

# Assinatura local: keystore gerada no aparelho, senha aleatoria guardada
# num arquivo local (nunca no codigo). Faz backup dos dois arquivos.
if [ ! -f sharp-game.keystore ]; then
  if [ -z "$SHARP_GAME_KEYSTORE_PASSWORD" ]; then
    SHARP_GAME_KEYSTORE_PASSWORD=$(head -c 24 /dev/urandom | od -An -tx1 | tr -d ' \n')
    printf '%s' "$SHARP_GAME_KEYSTORE_PASSWORD" > .sharp-keystore-password
    chmod 600 .sharp-keystore-password
  fi
  keytool -genkeypair -keystore sharp-game.keystore -alias sharp-game \
    -keyalg RSA -keysize 2048 -validity 10000 \
    -storepass "$SHARP_GAME_KEYSTORE_PASSWORD" \
    -keypass "$SHARP_GAME_KEYSTORE_PASSWORD" \
    -dname "CN=Sharp Engine Game" 2>/dev/null || \
  echo "keytool nao encontrado: instala com pkg install openjdk-17"
elif [ -z "$SHARP_GAME_KEYSTORE_PASSWORD" ] && [ -f .sharp-keystore-password ]; then
  SHARP_GAME_KEYSTORE_PASSWORD=$(cat .sharp-keystore-password)
fi
apksigner sign --ks sharp-game.keystore \
  --ks-pass "pass:$SHARP_GAME_KEYSTORE_PASSWORD" \
  --key-pass "pass:$SHARP_GAME_KEYSTORE_PASSWORD" \
  --out jogo.apk build/jogo-aligned.apk

echo "APK pronto: $(pwd)/jogo.apk"

if [ "$FORMATO" = "aab" ]; then
  if command -v bundletool >/dev/null 2>&1; then
    echo "== Gerando AAB =="
    mkdir -p build/bundle/base/lib/arm64-v8a build/bundle/base/manifest
    cp build/lib/arm64-v8a/libsharp_engine.so build/bundle/base/lib/arm64-v8a/
    cp app/src/main/AndroidManifest.xml build/bundle/base/manifest/
    (cd build/bundle && zip -q -r ../base.zip base)
    bundletool build-bundle --modules=build/base.zip --output=jogo.aab \
      --ks=sharp-game.keystore \
      --ks-pass="pass:$SHARP_GAME_KEYSTORE_PASSWORD" \
      --ks-key-alias=sharp-game \
      --key-pass="pass:$SHARP_GAME_KEYSTORE_PASSWORD"
    echo "AAB pronto: $(pwd)/jogo.aab"
  else
    echo "bundletool nao encontrado (pkg install bundletool) - APK gerado mesmo assim."
  fi
fi
)SHARP_SH");
    WriteTextFile(outputDir / "LEIA-ME.txt",
        "Projeto Android gerado pela Sharp Engine.\n"
        "O codigo transpilado das cenas e dos .shscripts esta em app/src/main/cpp/GeneratedProject.cpp.\n"
        "Para virar APK/AAB no proprio celular (Termux):\n"
        "  pkg install clang aapt2 apksigner zipalign zip git openjdk-17\n"
        "  bash build-android.sh apk   (ou aab)\n"
        "Tambem da pra compilar com o workflow build-game do repositorio da Engine.\n");
    return true;
}

bool CppProjectExporter::BuildProject(
    const std::string& projectPath,
    ExportPlatform platform,
    const std::string& outputDirectory,
    std::string* outApplicationPath,
    std::string* outError
) {
    std::error_code ec;
    const fs::path root = fs::absolute(projectPath, ec).lexically_normal();
    if (ec || !fs::is_directory(root, ec) ||
        !fs::is_regular_file(root / "project.sharp", ec) || ec) {
        SetError(outError, "Selecione uma pasta válida de projeto Sharp Engine.");
        return false;
    }

    const fs::path outputDir = fs::absolute(outputDirectory, ec).lexically_normal();
    if (ec) {
        SetError(outError, "Não foi possível resolver a pasta de saída.");
        return false;
    }
    if (IsWithinDirectory(root, outputDir)) {
        SetError(outError, "A pasta de saída precisa ficar fora da pasta do projeto.");
        return false;
    }
    fs::create_directories(outputDir, ec);
    if (ec) {
        SetError(outError, "Não foi possível criar a pasta de saída do aplicativo.");
        return false;
    }
    const auto failExport = [&](const std::string& message) {
        WriteTextFile(outputDir / "export.log", message + "\n");
        SetError(outError, message);
        return false;
    };

    const std::string projectName = root.filename().string();
    const char* playerName = nullptr;
    std::string applicationName;
    if (platform == ExportPlatform::Linux) {
        playerName = "SharpPlayer-linux-x86_64";
        applicationName = projectName;
    } else if (platform == ExportPlatform::Windows) {
        playerName = "SharpPlayer-windows-x64.exe";
        applicationName = projectName + ".exe";
    } else {
        // Android: transpile scenes + .shscripts to C++ and assemble the
        // complete Android project; the build-game workflow compiles it
        // into APK (assembleRelease) or AAB (bundleRelease).
        const AndroidIdentity identity = ReadAndroidIdentity(root, projectName);
        const fs::path androidDir = outputDir / "android";
        fs::create_directories(androidDir, ec);
        std::string androidError;
        if (!WriteAndroidProject(root, androidDir, identity, &androidError)) {
            return failExport(androidError);
        }
        const fs::path zipPath = outputDir / (projectName + "-android.zip");
        std::string zipError;
        if (!CreateZipFromDirectory(androidDir.string(), zipPath.string(), &zipError)) {
            return failExport("Não foi possível criar o pacote Android: " + zipError);
        }
        WriteTextFile(outputDir / "export.log",
            "Exportação Android concluída.\nProjeto Android: " + zipPath.string() +
            "\nCompile o zip com o workflow build-game para gerar o APK ou AAB.\n");
        if (outApplicationPath) *outApplicationPath = zipPath.string();
        if (outError) outError->clear();
        return true;
    }

    std::vector<uint8_t> playerBytes;
    fs::path playerSource;
    if (!ReadPlayerArtifact(playerName, playerBytes, playerSource)) {
        return failExport("Player pré-compilado ausente: " + std::string(playerName) +
            ". Inclua o artefato em assets/players/ ou defina SHARP_PLAYER_ASSET_DIR.");
    }

    const fs::path gameDir = outputDir / "game";
    fs::create_directories(gameDir, ec);
    if (ec) {
        return failExport("Não foi possível criar a pasta de dados do jogo.");
    }
    fs::copy_file(root / "project.sharp", gameDir / "project.sharp",
                  fs::copy_options::overwrite_existing, ec);
    if (ec) {
        return failExport("Não foi possível copiar project.sharp para os dados do jogo.");
    }
    for (const char* folder : {"Scenes", "Scripts", "Assets"}) {
        std::string copyError;
        if (!CopyProjectTree(root / folder, gameDir / folder, copyError)) {
            return failExport(copyError);
        }
    }

    const fs::path applicationPath = outputDir / applicationName;
    if (!WriteBinaryFile(applicationPath, playerBytes)) {
        return failExport("Não foi possível gravar o player pré-compilado na pasta de saída.");
    }
    if (platform == ExportPlatform::Linux) {
        fs::permissions(applicationPath,
            fs::perms::owner_read | fs::perms::owner_write | fs::perms::owner_exec |
            fs::perms::group_read | fs::perms::group_exec |
            fs::perms::others_read | fs::perms::others_exec,
            fs::perm_options::replace, ec);
        if (ec) {
            return failExport("Não foi possível marcar o player Linux como executável.");
        }
        if (!WriteTextFile(outputDir / "run.sh",
                "#!/bin/sh\ncd \"$(dirname \"$0\")\"\nexec " +
                QuoteShellArgument("./" + applicationName) + " \"$@\"\n")) {
            return failExport("Não foi possível gravar run.sh.");
        }
        fs::permissions(outputDir / "run.sh",
            fs::perms::owner_read | fs::perms::owner_write | fs::perms::owner_exec |
            fs::perms::group_read | fs::perms::group_exec |
            fs::perms::others_read | fs::perms::others_exec,
            fs::perm_options::replace, ec);
        if (ec) {
            return failExport("Não foi possível tornar run.sh executável.");
        }
    } else {
        std::error_code sourceError;
        const fs::path dependencyDirectory = playerSource.parent_path();
        if (!dependencyDirectory.empty() && fs::is_directory(dependencyDirectory, sourceError)) {
            for (fs::directory_iterator it(dependencyDirectory, sourceError), end;
                 it != end && !sourceError; it.increment(sourceError)) {
                if (it->is_regular_file(sourceError) && it->path().extension() == ".dll") {
                    fs::copy_file(it->path(), outputDir / it->path().filename(),
                                  fs::copy_options::overwrite_existing, ec);
                    if (ec) {
                        return failExport("Não foi possível copiar uma DLL do player Windows.");
                    }
                }
            }
            if (sourceError) {
                return failExport("Não foi possível listar as dependências do player Windows.");
            }
        }
    }

    const fs::path archivePath = outputDir.parent_path() /
        (outputDir.filename().string() + ".zip");
    std::string zipError;
    if (!CreateZipFromDirectory(outputDir.string(), archivePath.string(), &zipError)) {
        return failExport("Não foi possível criar o pacote ZIP: " + zipError);
    }
    WriteTextFile(outputDir / "export.log",
        "Exportação concluída.\nAplicativo: " + applicationPath.string() +
        "\nPacote: " + archivePath.string() + "\n");
    if (outApplicationPath) *outApplicationPath = applicationPath.string();
    if (outError) outError->clear();
    return true;
}

} // namespace Sharp::Functions
