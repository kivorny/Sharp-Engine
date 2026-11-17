// ============================================================
//  OBJLoader.cpp — parser .obj puro C++/STL
//  Sem libs externas conforme restrição do projeto.
// ============================================================

#include "Engine/3D/Loaders/OBJLoader.hpp"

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

struct VertKey {
    int v, vt, vn;
    bool operator==(const VertKey& o) const noexcept {
        return v == o.v && vt == o.vt && vn == o.vn;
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
        mix(k.v); mix(k.vt); mix(k.vn);
        return h;
    }
};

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

    // Faces como lista de FaceIndex (cada face tem 3+ vértices)
    std::vector<std::vector<FaceIndex>> faces;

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
                faces.push_back(std::move(face));
            }
        }
        // ── o / g / s / mtllib / usemtl → ignorados ──────────
        // (já tratados por não entrar em nenhum branch acima)
    }

    if (positions.empty()) {
        result.errorMessage = "Arquivo OBJ sem vertices: " + filePath;
        return result;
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

    auto getOrAdd = [&](const FaceIndex& fi) -> uint32_t {
        // Resolve para 0-based
        int iv  = ResolveIndex(fi.v,  nPos);
        int ivn = hasNormals ? ResolveIndex(fi.vn, nNrm) : -1;
        int ivt = hasUVs     ? ResolveIndex(fi.vt, nUV)  : -1;

        VertKey key{ iv, ivt, ivn };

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

        vert.color = 0xFFFFFFFF;

        uint32_t idx = static_cast<uint32_t>(vertices.size());
        vertices.push_back(vert);
        cache[key] = idx;
        return idx;
    };

    // Fan-triangulation: f v0 v1 v2 v3... → (v0,v1,v2), (v0,v2,v3), ...
    for (const auto& face : faces) {
        uint32_t i0 = getOrAdd(face[0]);
        for (size_t k = 1; k + 1 < face.size(); ++k) {
            uint32_t ik  = getOrAdd(face[k]);
            uint32_t ik1 = getOrAdd(face[k + 1]);
            indices.push_back(i0);
            indices.push_back(ik);
            indices.push_back(ik1);
        }
    }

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
    return MakeLoadError("Formato 3D nao possui um loader integrado: " + extension);
}

} // namespace Sharp::Loaders
