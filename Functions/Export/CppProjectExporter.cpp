#include "CppProjectExporter.hpp"

#include "Functions/Editor/EditorProject.hpp"
#include "Engine/Scripting/ShScripts/Compiler/CppTranspiler.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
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

struct SceneNodeData {
    uint32_t id = 0;
    uint32_t parentId = 0;
    std::string type;
    std::string name;
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
    bool visible = true;
    bool hasCollision = false;
    bool isRigidBody = false;
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int bodyType = 1;
    float mass = 1.0f;
    float friction = 0.5f;
    float bounce = 0.0f;
    int collisionShape = 0;
    std::string texturePath;
    std::string meshPath;
    std::string scriptPath;
    bool hasSky = false;
    bool skyEnabled = true;
    float skySunDirection[3] = {0.42f, 0.66f, 0.36f};
    float skyTurbidity = 2.4f;
    float skyRayleigh = 1.8f;
    float skyMie = 0.0045f;
    float skyMieDirectionalG = 0.82f;
    float skyExposure = 0.55f;
    float skySunIntensity = 3.0f;
    float skySunDiscIntensity = 3.5f;
    float skyAmbientIntensity = 0.12f;
    bool skyEnableSunDisc = true;
    bool skyEnableClouds = true;
    float skyCloudCoverage = 0.44f;
    float skyCloudSharpness = 1.25f;
    float skyCloudAltitude = 1200.0f;
    float skyCloudScale = 0.00042f;
    float skyCloudSpeed = 0.0045f;
    float skyCloudOpacity = 0.92f;
    int skyCloudQuality = 1;
    bool skyEnableStars = true;
    float skyStarIntensity = 0.0f;
    float skyZenithColor[4] = {0.06f, 0.22f, 0.72f, 1.0f};
    float skyHorizonColor[4] = {0.66f, 0.80f, 0.94f, 1.0f};
    float skyGroundColor[4] = {0.10f, 0.13f, 0.09f, 1.0f};
};

struct SceneData {
    std::vector<SceneNodeData> nodes;
    std::size_t rootIndex = 0;
};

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

bool ParseScene(std::istream& input, SceneData& scene, std::string& error) {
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
                    ReadFlag(row, node.skyEnableClouds) &&
                    ReadFloat(row, node.skyCloudCoverage) &&
                    ReadFloat(row, node.skyCloudSharpness) &&
                    ReadFloat(row, node.skyCloudAltitude) &&
                    ReadFloat(row, node.skyCloudScale) &&
                    ReadFloat(row, node.skyCloudSpeed) &&
                    ReadFloat(row, node.skyCloudOpacity) &&
                    ReadFlag(row, node.skyEnableStars) &&
                    ReadFloat(row, node.skyStarIntensity);
            for (float& value : node.skyZenithColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyHorizonColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyGroundColor) valid = valid && ReadFloat(row, value);
            if (valid && !(row >> node.skyCloudQuality)) node.skyCloudQuality = 1;
            node.skyCloudQuality = std::clamp(node.skyCloudQuality, 0, 2);
            node.hasSky = true;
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
                {"skyCloudCoverage", node.skyCloudCoverage}, {"skyCloudSharpness", node.skyCloudSharpness},
                {"skyCloudAltitude", node.skyCloudAltitude}, {"skyCloudScale", node.skyCloudScale},
                {"skyCloudSpeed", node.skyCloudSpeed}, {"skyCloudOpacity", node.skyCloudOpacity},
                {"skyStarIntensity", node.skyStarIntensity}
            };
            for (const auto& property : skyFloats) {
                output << "        nodes[" << i << "]->" << property.first << " = "
                       << FloatLiteral(property.second) << ";\n";
            }
            const std::pair<const char*, bool> skyBools[] = {
                {"skyEnableSunDisc", node.skyEnableSunDisc},
                {"skyEnableClouds", node.skyEnableClouds},
                {"skyEnableStars", node.skyEnableStars}
            };
            for (const auto& property : skyBools) {
                output << "        nodes[" << i << "]->" << property.first << " = "
                       << (property.second ? "true" : "false") << ";\n";
            }
            output << "        nodes[" << i << "]->skyCloudQuality = " << node.skyCloudQuality << ";\n";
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

} // namespace

bool CppProjectExporter::ExportProject(
    const std::string& projectPath,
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
            (entry.path().extension() == ".sharp" || entry.path().extension() == ".shscripts")) {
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
        if (!ParseScene(input, scene, error)) {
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
    const fs::path outputDir = root / "Export";
    fs::create_directories(outputDir, ec);
    if (ec) {
        SetError(outError, "Não foi possível criar a pasta Export do projeto.");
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

    const fs::path headerPath = outputDir / "GeneratedProject.hpp";
    std::ofstream headerOutput(headerPath, std::ios::binary | std::ios::trunc);
    if (!headerOutput.is_open()) {
        SetError(outError, "Não foi possível gravar Export/GeneratedProject.hpp.");
        return false;
    }
    headerOutput << header.str();
    if (!headerOutput) {
        SetError(outError, "Falha ao gravar Export/GeneratedProject.hpp.");
        return false;
    }

    const fs::path sourcePath = outputDir / "GeneratedProject.cpp";
    std::ofstream sourceOutput(sourcePath, std::ios::binary | std::ios::trunc);
    if (!sourceOutput.is_open()) {
        SetError(outError, "Não foi possível gravar Export/GeneratedProject.cpp.");
        return false;
    }
    sourceOutput << "#include \"GeneratedProject.hpp\"\n\n" << generated.str();
    if (!sourceOutput) {
        SetError(outError, "Falha ao gravar Export/GeneratedProject.cpp.");
        return false;
    }
    if (outError) outError->clear();
    return true;
}

} // namespace Sharp::Functions
