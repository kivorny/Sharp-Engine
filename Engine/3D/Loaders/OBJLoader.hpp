#pragma once

// ============================================================
//  Loaders 3D — carrega arquivos OBJ, STL, PLY e glTF em Mesh3D.
//  Pure C++ / STL — zero dependências externas.
//
//  Suporte:
//    v   posições
//    vn  normais
//    vt  coordenadas UV
//    f   faces triangulares e quads (fan-triangulation)
//    o / g  objetos / grupos → viram "partes" da malha (OBJResult::parts):
//             cada parte é um trecho contíguo do buffer de índices com
//             o nome do objeto/grupo. Quando o arquivo não tem `o` nem
//             `g`, as faces são separadas pelo material (usemtl); sem
//             material, há uma única parte com o nome do arquivo.
//             O .obj NÃO tem ossos/armature: se um grupo se chamar
//             "armature", "bone", "esqueleto" etc., o editor mostra o
//             filho como "Esqueleto", mas é só o nome; animação e rig
//             não são importados pelos loaders atuais.
//    mtllib / usemtl  → materiais .mtl (cores, opacidade e mapas PBR)
//    # comentários
//
//  Kd continua sendo aplicada na cor por vértice. map_Kd, map_Pm e
//  map_Pr são carregados para os canais PBR correspondentes; os caminhos
//  dos mapas são resolvidos em relação ao arquivo .mtl.
//
//  Se o arquivo não tiver normais (vn) elas são calculadas
//  automaticamente por face (flat shading).
//  Tangentes e bitangentes são sempre recalculadas via
//  Mesh3D::CalculateTangents().
// ============================================================

#include "Engine/3D/Geometry/Mesh3D.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include <string>
#include <vector>
#include <memory>

namespace Sharp::Loaders {

// Um material do arquivo .mtl referenciado pelo .obj.
struct OBJMaterial {
    std::string name;
    float diffuse[3]  = {1.0f, 1.0f, 1.0f};  // Kd
    float ambient[3]  = {0.2f, 0.2f, 0.2f};  // Ka
    float specular[3] = {0.0f, 0.0f, 0.0f};  // Ks
    float shininess   = 0.0f;                 // Ns
    float opacity     = 1.0f;                 // d (ou 1 - Tr)
    float metallic    = 0.0f;                 // Pm
    float roughness   = 0.85f;                // Pr
    // Arquivos dos mapas como escritos no .mtl e caminhos resolvidos.
    std::string diffuseTextureFile;
    std::string metallicTextureFile;
    std::string roughnessTextureFile;
    std::string diffuseTexturePath;
    std::string metallicTexturePath;
    std::string roughnessTexturePath;
    bool hasDiffuseTexture = false;
    bool hasMetallicTexture = false;
    bool hasRoughnessTexture = false;
    std::shared_ptr<Renderer::Texture2D> diffuseTexture;
    std::shared_ptr<Renderer::Texture2D> metallicTexture;
    std::shared_ptr<Renderer::Texture2D> roughnessTexture;
};

// Uma parte do modelo: trecho contíguo de `mesh.indices` com o nome
// do objeto/grupo (ou do material) de onde as faces vieram. Os nomes
// estão na ordem em que aparecem no arquivo; `indexStart`/`indexCount`
// são contados em índices. Sem `o`/`g`/`usemtl`, há uma única parte.
struct OBJPart {
    std::string name;
    size_t indexStart = 0;
    size_t indexCount = 0;
};

struct OBJMaterialRange {
    size_t indexStart = 0;
    size_t indexCount = 0;
    int materialIndex = -1;
};

struct OBJResult {
    Geometry::Mesh3D mesh;
    bool  success = false;
    std::string errorMessage;
    // Partes do modelo, na ordem do arquivo (vazia só quando falha).
    // `mesh.parts` carrega a mesma lista, para a viewport desenhar
    // cada parte separadamente sem precisar recarregar o arquivo.
    std::vector<OBJPart> parts;
    // Intervalos contíguos por material, permitindo desenhar grupos que
    // contenham mais de um usemtl sem perder a hierarquia de partes.
    std::vector<OBJMaterialRange> materialRanges;
    // Materiais do .mtl, na ordem em que foram definidos (vazio
    // quando o .obj não referencia nenhum mtllib).
    std::vector<OBJMaterial> materials;
    // Aviso não-fatal sobre materiais (ex.: .mtl ou textura não
    // encontrada). A malha carrega mesmo com aviso.
    std::string materialWarning;
    // Textura difusa do primeiro material que referencia uma,
    // resolvida em relação à pasta do .obj ("" quando não há).
    std::string diffuseTexturePath;
    bool diffuseTextureExists = false;
};

// Carrega um arquivo .obj do disco e retorna um Mesh3D pronto.
// Em caso de erro, result.success == false e errorMessage descreve o problema.
OBJResult LoadOBJ(const std::string& filePath);

// Conveniência: lança std::runtime_error em caso de falha.
Geometry::Mesh3D LoadOBJOrThrow(const std::string& filePath);

OBJResult LoadSTL(const std::string& filePath);
OBJResult LoadPLY(const std::string& filePath);
OBJResult LoadGLTF(const std::string& filePath);
OBJResult Load3DModel(const std::string& filePath);

} // namespace Sharp::Loaders

namespace Sharp {
    using Loaders::LoadOBJ;
    using Loaders::LoadOBJOrThrow;
    using Loaders::LoadSTL;
    using Loaders::LoadPLY;
    using Loaders::Load3DModel;
    using Loaders::OBJMaterial;
    using Loaders::OBJResult;
}
