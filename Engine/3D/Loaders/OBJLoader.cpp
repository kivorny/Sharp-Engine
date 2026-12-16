// ============================================================
//  OBJLoader.cpp — parser .obj puro C++/STL
//  Sem libs externas conforme restrição do projeto.
// ============================================================

#include "Engine/3D/Loaders/OBJLoader.hpp"
#include "Engine/3D/Loaders/GLTFLoader.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <stdexcept>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <iomanip>

namespace Sharp::Loaders {

// ── Tipos internos ────────────────────────────────────────────

// Índice de face OBJ: v / vt / vn  (0 = não presente)
struct FaceIndex {
    int v  = 0;   // 1-based, 0 = ausente
    int vt = 0;
    int vn = 0;
};

// ── Helpers de parsing ────────────────────────────────────────

static void SkipSpaces(const char*& p) {
    while (*p == ' ' || *p == '\t') ++p;
}

static float ParseFloat(const char*& p) {
    char* end = nullptr;
    float v = std::strtof(p, &end);
    p = end;
    return v;
}

static int ParseInt(const char*& p) {
    char* end = nullptr;
    long v = std::strtol(p, &end, 10);
    p = end;
    return static_cast<int>(v);
}

// Converte índice OBJ (pode ser negativo = relativo ao fim) para 0-based
static int ResolveIndex(int idx, int total) {
    if (idx == 0) return -1;      // ausente
    if (idx < 0)  return total + idx;
    return idx - 1;
}

// Parseia "v[/vt[/vn]]" ou "v//vn"
static FaceIndex ParseFaceToken(const char*& p) {
    FaceIndex fi;
    fi.v  = ParseInt(p);
    if (*p == '/') {
        ++p;
        if (*p != '/') fi.vt = ParseInt(p);
        if (*p == '/') { ++p; fi.vn = ParseInt(p); }
    }
    return fi;
}

// ── Chave para deduplicação de vértices ──────────────────────
// `mat` é o índice do material da face: o mesmo vértice OBJ com
// materiais diferentes vira vértices distintos, para que a cor
// difusa (Kd) de cada material seja aplicada por face.

struct VertKey {
    int v, vt, vn, mat;
    bool operator==(const VertKey& o) const noexcept {
        return v == o.v && vt == o.vt && vn == o.vn && mat == o.mat;
    }
};

struct VertKeyHash {
    size_t operator()(const VertKey& k) const noexcept {
        // FNV-1a-like combine
        size_t h = 2166136261u;
        auto mix = [&](int x) {
            h ^= static_cast<size_t>(x + 0x9e3779b9);
            h = (h << 6) | (h >> 26);
            h *= 16777619u;
        };
        mix(k.v); mix(k.vt); mix(k.vn); mix(k.mat);
        return h;
    }
};

// ── Leitura de .mtl ───────────────────────────────────────────

static std::string TrimCopy(const std::string& s) {
    const size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::string();
    const size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

static std::string WithoutInlineComment(const std::string& line) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"') quoted = !quoted;
        else if (line[i] == '#' && !quoted) return line.substr(0, i);
    }
    return line;
}

// Pasta de um caminho ("Assets/3D/modelo.obj" → "Assets/3D/"), "" sem pasta.
static std::string DirectoryOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) return std::string();
    return path.substr(0, slash + 1);
}

// Nome do arquivo sem pasta e sem extensão ("Assets/3D/sasuke.obj" → "sasuke").
static std::string FileStem(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base.resize(dot);
    return base;
}

static std::string ResolveRelativePath(const std::string& directory,
                                       const std::string& path) {
    std::filesystem::path resolved(path);
    if (resolved.is_relative()) resolved = std::filesystem::path(directory) / resolved;
    return resolved.lexically_normal().string();
}

static std::string ParseMapFilename(const std::string& value) {
    std::istringstream stream(value);
    stream >> std::ws;
    if (stream.peek() == '"') {
        std::string filename;
        stream >> std::quoted(filename);
        return filename;
    }

    std::string option;
    while (true) {
        stream >> std::ws;
        const auto optionPosition = stream.tellg();
        if (!(stream >> option)) break;
        if (option.empty() || option.front() != '-') {
            stream.clear();
            stream.seekg(optionPosition);
            std::string filename;
            std::getline(stream, filename);
            filename = TrimCopy(filename);
            if (filename.size() >= 2 && filename.front() == '"' &&
                filename.back() == '"') {
                filename = filename.substr(1, filename.size() - 2);
            }
            return filename;
        }

        int argumentCount = 1;
        bool numericArguments = false;
        if (option == "-s" || option == "-o" || option == "-t") {
            argumentCount = 3;
            numericArguments = true;
        } else if (option == "-mm") {
            argumentCount = 2;
            numericArguments = true;
        }

        for (int i = 0; i < argumentCount; ++i) {
            const auto position = stream.tellg();
            std::string argument;
            if (!(stream >> argument)) break;
            if (numericArguments) {
                char* end = nullptr;
                std::strtof(argument.c_str(), &end);
                if (end == argument.c_str() || *end != '\0') {
                    stream.clear();
                    stream.seekg(position);
                    break;
                }
            }
        }
    }
    return {};
}

struct MTLData {
    std::vector<OBJMaterial> list;                 // na ordem definida no .mtl
    std::unordered_map<std::string, size_t> byName;
    bool found = false;
};

static bool ParseFloats(std::istringstream& stream, float* out, int count) {
    for (int i = 0; i < count; ++i) {
        if (!(stream >> out[i])) return false;
    }
    return true;
}

static std::shared_ptr<Renderer::Texture2D> LoadMTLTexture(
    const std::string& path) {
    auto texture = Renderer::Texture2D::LoadFromFile(path);
    if (!texture || !texture->IsValid()) return texture;

    const int32_t width = texture->GetWidth();
    const int32_t height = texture->GetHeight();
    const size_t rowSize = static_cast<size_t>(width) * 4;
    std::vector<uint8_t> pixels = texture->GetPixelBuffer();
    for (int32_t y = 0; y < height / 2; ++y) {
        const size_t top = static_cast<size_t>(y) * rowSize;
        const size_t bottom = static_cast<size_t>(height - 1 - y) * rowSize;
        for (size_t x = 0; x < rowSize; ++x) {
            std::swap(pixels[top + x], pixels[bottom + x]);
        }
    }
    return std::make_shared<Renderer::Texture2D>(
        width, height, std::move(pixels));
}

static void SetMap(OBJMaterial& material, const std::string& keyword,
                  const std::string& filename, const std::string& mtlDirectory) {
    if (filename.empty()) return;
    const std::string resolved = ResolveRelativePath(mtlDirectory, filename);
    auto texture = LoadMTLTexture(resolved);
    if (keyword == "map_Kd") {
        material.diffuseTextureFile = filename;
        material.diffuseTexturePath = resolved;
        material.hasDiffuseTexture = true;
        material.diffuseTexture = std::move(texture);
    } else if (keyword == "map_Pm") {
        material.metallicTextureFile = filename;
        material.metallicTexturePath = resolved;
        material.hasMetallicTexture = true;
        material.metallicTexture = std::move(texture);
    } else {
        material.roughnessTextureFile = filename;
        material.roughnessTexturePath = resolved;
        material.hasRoughnessTexture = true;
        material.roughnessTexture = std::move(texture);
    }
}

// Lê um .mtl. Arquivo ausente só marca found=false.
static MTLData LoadMTLFile(const std::string& path) {
    MTLData data;
    std::ifstream file(path);
    if (!file.is_open()) return data;
    data.found = true;

    std::string line;
    OBJMaterial* current = nullptr;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = WithoutInlineComment(line);
        std::istringstream stream(line);
        std::string keyword;
        if (!(stream >> keyword)) continue;
        if (keyword[0] == '#') continue;

        if (keyword == "newmtl") {
            std::string name;
            std::getline(stream, name);
            name = TrimCopy(name);
            if (name.empty()) { current = nullptr; continue; }
            auto it = data.byName.find(name);
            if (it != data.byName.end()) {
                current = &data.list[it->second];
            } else {
                OBJMaterial mat;
                mat.name = name;
                data.byName[name] = data.list.size();
                data.list.push_back(std::move(mat));
                current = &data.list.back();
            }
        } else if (current == nullptr) {
            continue;
        } else if (keyword == "Kd") {
            ParseFloats(stream, current->diffuse, 3);
        } else if (keyword == "Ka") {
            ParseFloats(stream, current->ambient, 3);
        } else if (keyword == "Ks") {
            ParseFloats(stream, current->specular, 3);
        } else if (keyword == "Ns") {
            stream >> current->shininess;
        } else if (keyword == "d") {
            stream >> current->opacity;
        } else if (keyword == "Tr") {
            float tr = 0.0f;
            if (stream >> tr) current->opacity = 1.0f - tr;
        } else if (keyword == "Pm") {
            stream >> current->metallic;
        } else if (keyword == "Pr") {
            stream >> current->roughness;
        } else if (keyword == "map_Kd" || keyword == "map_Pm" || keyword == "map_Pr") {
            std::string optionsAndFilename;
            std::getline(stream, optionsAndFilename);
            SetMap(*current, keyword, ParseMapFilename(optionsAndFilename),
                   DirectoryOf(path));
        }
    }
    return data;
}

static std::vector<std::string> ParseMaterialLibraries(const std::string& value) {
    std::vector<std::string> libraries;
    std::istringstream stream(value);
    std::string library;
    while (stream >> std::quoted(library)) {
        if (!library.empty()) libraries.push_back(library);
    }
    return libraries;
}

static void MergeMaterials(MTLData& destination, MTLData&& source) {
    destination.found = destination.found || source.found;
    for (auto& material : source.list) {
        const auto existing = destination.byName.find(material.name);
        if (existing == destination.byName.end()) {
            destination.byName.emplace(material.name, destination.list.size());
            destination.list.push_back(std::move(material));
        } else {
            destination.list[existing->second] = std::move(material);
        }
    }
}

static void AppendTextureWarning(std::string& warning, const char* channel,
                                 const std::string& path,
                                 const std::shared_ptr<Renderer::Texture2D>& texture) {
    if (path.empty() || (texture && texture->IsValid())) return;
    if (!warning.empty()) warning += " ";
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    warning += exists
        ? "Textura '" + path + "' invalida no canal " + channel + "."
        : "Textura '" + path + "' nao encontrada no canal " + channel + ".";
}

static uint32_t ColorFromRGB(float r, float g, float b, float a) {
    // Mesmo empacotamento de Renderer::Color::ToRGBA8():
    // byte 0 = R, byte 1 = G, byte 2 = B, byte 3 = A.
    auto byte = [](float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    const uint32_t ri = byte(r);
    const uint32_t gi = byte(g);
    const uint32_t bi = byte(b);
    const uint32_t ai = byte(a);
    return ri | (gi << 8) | (bi << 16) | (ai << 24);
}

// ── Cálculo de normais por face (flat shading) ────────────────

static void ComputeFlatNormals(std::vector<Geometry::Vertex3D>& verts,
                                const std::vector<uint32_t>&    idx)
{
    // Zera normais
    for (auto& v : verts) v.normal = {0,0,0};

    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        auto& a = verts[idx[i]];
        auto& b = verts[idx[i+1]];
        auto& c = verts[idx[i+2]];

        Math::Vector3 ab = b.position - a.position;
        Math::Vector3 ac = c.position - a.position;
        Math::Vector3 n  = ab.Cross(ac);   // não normalizado → área-ponderado

        a.normal += n;
        b.normal += n;
        c.normal += n;
    }

    for (auto& v : verts) v.normal = v.normal.Normalized();
}

// ── Implementação principal ───────────────────────────────────

OBJResult LoadOBJ(const std::string& filePath) {
    OBJResult result;

    std::ifstream file(filePath);
    if (!file.is_open()) {
        result.errorMessage = "Nao foi possivel abrir o arquivo: " + filePath;
        return result;
    }

    // Listas raw do OBJ
    std::vector<Math::Vector3> positions;
    std::vector<Math::Vector3> normals;
    std::vector<Math::Vector2> uvs;
    bool hasNormals = false;
    bool hasUVs     = false;

    // Faces como lista de FaceIndex (cada face tem 3+ vértices).
    // `material` é o nome do material ativo (usemtl) quando a face
    // foi lida; "" quando nenhum material estava ativo.
    // `partKey` é a parte da face: o grupo (`g`) mais recente, ou o
    // objeto (`o`) quando não há grupo, ou o material quando não há
    // nenhum dos dois ("": vira "Modelo" na hora de montar as partes).
    struct ObjFace {
        std::vector<FaceIndex> indices;
        std::string material;
        std::string partKey;
    };
    std::vector<ObjFace> faces;
    std::vector<std::string> mtlLibFiles;
    std::string currentMaterial;   // usemtl ativo
    std::string currentObject;     // `o` ativo ("" = nenhum)
    std::string currentGroup;      // `g` ativo ("" = nenhum)

    // Reservas iniciais razoáveis
    positions.reserve(1024);
    normals.reserve(1024);
    uvs.reserve(1024);
    faces.reserve(2048);

    std::string line;
    line.reserve(256);

    while (std::getline(file, line)) {
        // Remove \r (Windows line endings)
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = WithoutInlineComment(line);
        if (line.empty()) continue;

        const char* p = line.c_str();
        SkipSpaces(p);

        if (*p == '#' || *p == '\0') continue;

        // ── v ────────────────────────────────────────────────
        if (p[0] == 'v' && p[1] == ' ') {
            p += 2;
            float x = ParseFloat(p);
            SkipSpaces(p);
            float y = ParseFloat(p);
            SkipSpaces(p);
            float z = ParseFloat(p);
            positions.push_back({x, y, z});
        }
        // ── vn ───────────────────────────────────────────────
        else if (p[0] == 'v' && p[1] == 'n') {
            p += 2;
            SkipSpaces(p);
            float x = ParseFloat(p);
            SkipSpaces(p);
            float y = ParseFloat(p);
            SkipSpaces(p);
            float z = ParseFloat(p);
            normals.push_back(Math::Vector3(x, y, z).Normalized());
            hasNormals = true;
        }
        // ── vt ───────────────────────────────────────────────
        else if (p[0] == 'v' && p[1] == 't') {
            p += 2;
            SkipSpaces(p);
            float u = ParseFloat(p);
            SkipSpaces(p);
            float v = 0.0f;
            if (*p != '\0' && *p != '\n') v = ParseFloat(p);
            uvs.push_back({u, v});
            hasUVs = true;
        }
        // ── f ────────────────────────────────────────────────
        else if (p[0] == 'f' && (p[1] == ' ' || p[1] == '\t')) {
            p += 2;
            SkipSpaces(p);

            std::vector<FaceIndex> face;
            face.reserve(4);

            while (*p != '\0' && *p != '\n' && *p != '\r') {
                FaceIndex fi = ParseFaceToken(p);
                if (fi.v != 0) face.push_back(fi);
                SkipSpaces(p);
            }

            if (face.size() >= 3) {
                // Parte da face: grupo vence, depois objeto, depois
                // material — nessa ordem, para que um grupo com dois
                // materiais continue sendo uma única parte.
                std::string partKey = currentGroup;
                if (partKey.empty()) partKey = currentObject;
                if (partKey.empty()) partKey = currentMaterial;
                faces.push_back(ObjFace{std::move(face), currentMaterial, partKey});
            }
        }
        // ── o (objeto) ───────────────────────────────────────
        // Novo objeto: o grupo atual é zerado, porque os grupos
        // pertencem ao objeto em que foram declarados.
        else if (p[0] == 'o' && (p[1] == ' ' || p[1] == '\t' || p[1] == '\0')) {
            std::string name(p + 1);
            currentObject = TrimCopy(name);
            currentGroup.clear();
        }
        // ── g (grupo) ────────────────────────────────────────
        // `g` pode listar vários grupos; usa o resto da linha como
        // um único nome (ex.: "g Corpo Cabeca" vira "Corpo Cabeca").
        // Linha `g` vazia volta ao grupo padrão (sem nome).
        else if (p[0] == 'g' && (p[1] == ' ' || p[1] == '\t' || p[1] == '\0')) {
            std::string name(p + 1);
            currentGroup = TrimCopy(name);
        }
        // ── mtllib ───────────────────────────────────────────
        else if (std::strncmp(p, "mtllib", 6) == 0 && (p[6] == ' ' || p[6] == '\t')) {
            auto libraries = ParseMaterialLibraries(p + 7);
            mtlLibFiles.insert(mtlLibFiles.end(), libraries.begin(), libraries.end());
        }
        // ── usemtl ───────────────────────────────────────────
        else if (std::strncmp(p, "usemtl", 6) == 0 && (p[6] == ' ' || p[6] == '\t')) {
            std::string name(p + 7);
            currentMaterial = TrimCopy(name);
        }
        // ── s (smoothing) e resto → ignorados ────────────────
        // (não entram em nenhum branch acima)
    }

    if (positions.empty()) {
        result.errorMessage = "Arquivo OBJ sem vertices: " + filePath;
        return result;
    }

    // ── Materiais (.mtl) ──────────────────────────────────────
    // Carrega depois do parse do .obj porque o usemtl pode citar
    // um material definido em qualquer ponto do .mtl.
    MTLData mtl;
    const std::string objDirectory = DirectoryOf(filePath);
    for (const auto& library : mtlLibFiles) {
        const std::string mtlPath = ResolveRelativePath(objDirectory, library);
        MTLData loaded = LoadMTLFile(mtlPath);
        if (!loaded.found) {
            if (!result.materialWarning.empty()) result.materialWarning += " ";
            result.materialWarning += "Arquivo .mtl '" + mtlPath +
                "' nao encontrado.";
        }
        MergeMaterials(mtl, std::move(loaded));
    }
    result.materials = mtl.list;
    for (const auto& mat : result.materials) {
        if (result.diffuseTexturePath.empty() && mat.hasDiffuseTexture) {
            result.diffuseTexturePath = mat.diffuseTexturePath;
            result.diffuseTextureExists = mat.diffuseTexture &&
                                          mat.diffuseTexture->IsValid();
        }
        AppendTextureWarning(result.materialWarning, "Albedo",
                             mat.diffuseTexturePath, mat.diffuseTexture);
        AppendTextureWarning(result.materialWarning, "Metallic",
                             mat.metallicTexturePath, mat.metallicTexture);
        AppendTextureWarning(result.materialWarning, "Roughness",
                             mat.roughnessTexturePath, mat.roughnessTexture);
    }

    // ── Montagem de vértices deduplicados ─────────────────────

    std::vector<Geometry::Vertex3D> vertices;
    std::vector<uint32_t>           indices;
    vertices.reserve(faces.size() * 3);
    indices.reserve(faces.size() * 3);

    std::unordered_map<VertKey, uint32_t, VertKeyHash> cache;
    cache.reserve(faces.size() * 3);

    const int nPos = static_cast<int>(positions.size());
    const int nNrm = static_cast<int>(normals.size());
    const int nUV  = static_cast<int>(uvs.size());

    // Índice do material na lista do .mtl (-1 = sem material).
    auto materialIndex = [&](const std::string& name) -> int {
        if (name.empty()) return -1;
        auto it = mtl.byName.find(name);
        if (it == mtl.byName.end()) return -1;
        return static_cast<int>(it->second);
    };

    auto getOrAdd = [&](const FaceIndex& fi, int matIndex) -> uint32_t {
        // Resolve para 0-based
        int iv  = ResolveIndex(fi.v,  nPos);
        int ivn = hasNormals ? ResolveIndex(fi.vn, nNrm) : -1;
        int ivt = hasUVs     ? ResolveIndex(fi.vt, nUV)  : -1;

        VertKey key{ iv, ivt, ivn, matIndex };

        auto it = cache.find(key);
        if (it != cache.end()) return it->second;

        Geometry::Vertex3D vert;

        // Posição
        if (iv >= 0 && iv < nPos)
            vert.position = positions[static_cast<size_t>(iv)];

        // Normal
        if (ivn >= 0 && ivn < nNrm)
            vert.normal = normals[static_cast<size_t>(ivn)];

        // UV
        if (ivt >= 0 && ivt < nUV) {
            vert.uv.x = uvs[static_cast<size_t>(ivt)].x;
            vert.uv.y = uvs[static_cast<size_t>(ivt)].y;
        }

        // Cor difusa (Kd) do material da face. Sem material, branco:
        // a prévia e a viewport mostram o modelo com a luz do ambiente.
        if (matIndex >= 0 && matIndex < static_cast<int>(mtl.list.size())) {
            const OBJMaterial& mat = mtl.list[static_cast<size_t>(matIndex)];
            vert.color = ColorFromRGB(mat.diffuse[0], mat.diffuse[1],
                                      mat.diffuse[2], mat.opacity);
        } else {
            vert.color = 0xFFFFFFFF;
        }

        uint32_t idx = static_cast<uint32_t>(vertices.size());
        vertices.push_back(vert);
        cache[key] = idx;
        return idx;
    };

    // ── Separa as faces por parte ────────────────────────────
    // Agrupa por partKey preservando a ordem de primeira aparição
    // no arquivo, para que cada parte vire um trecho CONTÍGUO do
    // buffer de índices — é isso que permite desenhar uma parte
    // sozinha depois (filho "Objeto 3D" na cena).
    std::vector<std::string> partOrder;
    std::unordered_map<std::string, std::vector<const ObjFace*>> facesByPart;
    for (const auto& face : faces) {
        if (facesByPart.find(face.partKey) == facesByPart.end())
            partOrder.push_back(face.partKey);
        facesByPart[face.partKey].push_back(&face);
    }

    // Fan-triangulation: f v0 v1 v2 v3... → (v0,v1,v2), (v0,v2,v3), ...
    // Uma parte por vez, na ordem do arquivo.
    std::vector<OBJPart> parts;
    std::vector<OBJMaterialRange> materialRanges;
    for (const auto& key : partOrder) {
        OBJPart part;
        part.name = key.empty() ? "Modelo" : key;
        part.indexStart = indices.size();
        for (const ObjFace* face : facesByPart[key]) {
            const int matIndex = materialIndex(face->material);
            uint32_t i0 = getOrAdd(face->indices[0], matIndex);
            for (size_t k = 1; k + 1 < face->indices.size(); ++k) {
                uint32_t ik  = getOrAdd(face->indices[k], matIndex);
                uint32_t ik1 = getOrAdd(face->indices[k + 1], matIndex);
                for (const uint32_t index : {i0, ik, ik1}) {
                    if (materialRanges.empty() ||
                        materialRanges.back().materialIndex != matIndex ||
                        materialRanges.back().indexStart +
                            materialRanges.back().indexCount != indices.size()) {
                        materialRanges.push_back(
                            OBJMaterialRange{indices.size(), 0, matIndex});
                    }
                    indices.push_back(index);
                    ++materialRanges.back().indexCount;
                }
            }
        }
        part.indexCount = indices.size() - part.indexStart;
        parts.push_back(std::move(part));
    }
    result.parts = parts;
    result.materialRanges = std::move(materialRanges);

    if (indices.empty()) {
        result.errorMessage = "Nenhuma face valida no arquivo: " + filePath;
        return result;
    }

    // ── Normais automáticas (flat) se ausentes ────────────────
    if (!hasNormals) {
        ComputeFlatNormals(vertices, indices);
    }

    // ── Monta Mesh3D e calcula tangentes ─────────────────────
    result.mesh = Geometry::Mesh3D(std::move(vertices), std::move(indices));
    result.mesh.CalculateTangents();
    // A malha carrega a mesma lista de partes: a viewport desenha
    // cada filho com o seu trecho, sem recarregar o arquivo.
    for (const auto& part : result.parts) {
        result.mesh.parts.push_back(
            Geometry::Mesh3D::Part{part.name, part.indexStart, part.indexCount});
    }

    result.success = true;
    return result;
}

Geometry::Mesh3D LoadOBJOrThrow(const std::string& filePath) {
    OBJResult r = LoadOBJ(filePath);
    if (!r.success)
        throw std::runtime_error(r.errorMessage);
    return std::move(r.mesh);
}

static OBJResult MakeLoadError(const std::string& message) {
    OBJResult result;
    result.errorMessage = message;
    return result;
}

OBJResult LoadSTL(const std::string& filePath) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) return MakeLoadError("Nao foi possivel abrir o arquivo STL.");

    std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
    if (data.empty()) return MakeLoadError("Arquivo STL vazio.");

    std::vector<Geometry::Vertex3D> vertices;
    std::vector<uint32_t> indices;

    std::string head(reinterpret_cast<const char*>(data.data()),
                     std::min<size_t>(data.size(), 128));
    const bool likelyBinary = data.size() >= 84 && head.compare(0, 5, "solid") != 0;

    if (!likelyBinary) {
        std::string text(reinterpret_cast<const char*>(data.data()), data.size());
        std::istringstream stream(text);
        std::string word;
        while (stream >> word) {
            if (word != "vertex") continue;
            float x, y, z;
            if (!(stream >> x >> y >> z)) break;
            const uint32_t index = static_cast<uint32_t>(vertices.size());
            vertices.emplace_back(Math::Vector3(x, y, z),
                                  Math::Vector3(0.0f, 1.0f, 0.0f),
                                  Math::Vector2(0.0f, 0.0f));
            indices.push_back(index);
        }
    } else {
        if (data.size() < 84) return MakeLoadError("Arquivo STL binario incompleto.");
        uint32_t triangleCount = 0;
        std::memcpy(&triangleCount, data.data() + 80, sizeof(triangleCount));
        size_t offset = 84;
        for (uint32_t i = 0; i < triangleCount && offset + 50 <= data.size(); ++i, offset += 50) {
            float normal[3], points[9];
            std::memcpy(normal, data.data() + offset, sizeof(normal));
            std::memcpy(points, data.data() + offset + 12, sizeof(points));
            (void)normal;
            for (int j = 0; j < 3; ++j) {
                const uint32_t index = static_cast<uint32_t>(vertices.size());
                vertices.emplace_back(Math::Vector3(points[j * 3], points[j * 3 + 1], points[j * 3 + 2]),
                                      Math::Vector3(normal[0], normal[1], normal[2]),
                                      Math::Vector2(0.0f, 0.0f));
                indices.push_back(index);
            }
        }
    }

    if (indices.size() < 3) return MakeLoadError("Arquivo STL sem faces validas.");
    OBJResult result;
    result.mesh = Geometry::Mesh3D(std::move(vertices), std::move(indices));
    result.mesh.CalculateTangents();
    // STL não tem grupos: uma única parte com o nome do arquivo.
    result.parts.push_back(OBJPart{FileStem(filePath), 0, result.mesh.indices.size()});
    result.mesh.parts.push_back(
        Geometry::Mesh3D::Part{result.parts[0].name, 0, result.mesh.indices.size()});
    result.success = true;
    return result;
}

OBJResult LoadPLY(const std::string& filePath) {
    std::ifstream file(filePath);
    if (!file.is_open()) return MakeLoadError("Nao foi possivel abrir o arquivo PLY.");

    std::string line;
    bool inHeader = true;
    size_t vertexCount = 0;
    size_t faceCount = 0;
    if (!std::getline(file, line) || line.find("ply") == std::string::npos)
        return MakeLoadError("Formato PLY invalido.");

    while (std::getline(file, line)) {
        if (line.rfind("end_header", 0) == 0) { inHeader = false; break; }
        std::istringstream header(line);
        std::string a, b, c;
        header >> a >> b >> c;
        if (a == "element" && b == "vertex") vertexCount = std::stoull(c);
        if (a == "element" && b == "face") faceCount = std::stoull(c);
    }
    if (inHeader) return MakeLoadError("Cabecalho PLY incompleto.");

    std::vector<Geometry::Vertex3D> vertices;
    std::vector<uint32_t> indices;
    vertices.reserve(vertexCount);
    for (size_t i = 0; i < vertexCount && std::getline(file, line); ++i) {
        std::istringstream vertex(line);
        float x = 0.0f, y = 0.0f, z = 0.0f, nx = 0.0f, ny = 0.0f, nz = 0.0f;
        float u = 0.0f, v = 0.0f;
        vertex >> x >> y >> z;
        if (vertex >> nx) {
            vertex >> ny >> nz;
        }
        vertices.emplace_back(Math::Vector3(x, y, z),
                              Math::Vector3(nx, ny, nz),
                              Math::Vector2(u, v));
    }

    for (size_t i = 0; i < faceCount && std::getline(file, line); ++i) {
        std::istringstream face(line);
        int count = 0;
        face >> count;
        std::vector<uint32_t> faceIndices;
        for (int j = 0; j < count; ++j) {
            uint32_t index = 0;
            if (!(face >> index)) break;
            if (index < vertices.size()) faceIndices.push_back(index);
        }
        for (size_t j = 1; j + 1 < faceIndices.size(); ++j) {
            indices.push_back(faceIndices[0]);
            indices.push_back(faceIndices[j]);
            indices.push_back(faceIndices[j + 1]);
        }
    }

    if (vertices.empty() || indices.empty())
        return MakeLoadError("Arquivo PLY sem geometria valida.");
    OBJResult result;
    result.mesh = Geometry::Mesh3D(std::move(vertices), std::move(indices));
    result.mesh.CalculateTangents();
    // PLY não tem grupos: uma única parte com o nome do arquivo.
    result.parts.push_back(OBJPart{FileStem(filePath), 0, result.mesh.indices.size()});
    result.mesh.parts.push_back(
        Geometry::Mesh3D::Part{result.parts[0].name, 0, result.mesh.indices.size()});
    result.success = true;
    return result;
}

OBJResult Load3DModel(const std::string& filePath) {
    std::string extension;
    const size_t dot = filePath.rfind('.');
    if (dot != std::string::npos) {
        extension = filePath.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    }
    if (extension == ".obj") return LoadOBJ(filePath);
    if (extension == ".stl") return LoadSTL(filePath);
    if (extension == ".ply") return LoadPLY(filePath);
    if (extension == ".gltf" || extension == ".glb") return LoadGLTF(filePath);
    return MakeLoadError("Formato 3D nao possui um loader integrado: " + extension);
}

} // namespace Sharp::Loaders
