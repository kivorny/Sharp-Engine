#pragma once

// ============================================================
//  OBJLoader — carrega arquivos .obj em Mesh3D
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
//             filho como "Esqueleto", mas é só o nome — esqueleto de
//             verdade (com animação) só virá com um loader de formato
//             que tenha ossos (FBX/GLTF, fora deste escopo).
//    mtllib / usemtl  → materiais .mtl (cor difusa Kd, ambiente Ka,
//                       especular Ks, brilho Ns, opacidade d e map_Kd)
//    # comentários
//
//  Cor de material: a cor difusa (Kd) de cada material é aplicada
//  na cor por vértice da malha, então ela aparece tanto na prévia
//  quanto na viewport — os renderizadores multiplicam a cor do
//  vértice pelo albedo do material e não amostram texturas.
//  A textura difusa (map_Kd) é apenas localizada e validada:
//  o caminho resolvido vai em OBJResult::diffuseTexturePath e a
//  prévia avisa quando ela existe ou quando o arquivo não foi
//  encontrado. Amostragem de textura por pixel ainda não existe
//  nos renderizadores e fica como trabalho futuro.
//
//  Se o arquivo não tiver normais (vn) elas são calculadas
//  automaticamente por face (flat shading).
//  Tangentes e bitangentes são sempre recalculadas via
//  Mesh3D::CalculateTangents().
// ============================================================

#include "Engine/3D/Geometry/Mesh3D.hpp"
#include <string>
#include <vector>

namespace Sharp::Loaders {

// Um material do arquivo .mtl referenciado pelo .obj.
struct OBJMaterial {
    std::string name;
    float diffuse[3]  = {1.0f, 1.0f, 1.0f};  // Kd
    float ambient[3]  = {0.2f, 0.2f, 0.2f};  // Ka
    float specular[3] = {0.0f, 0.0f, 0.0f};  // Ks
    float shininess   = 0.0f;                 // Ns
    float opacity     = 1.0f;                 // d (ou 1 - Tr)
    // Arquivo da textura difusa (map_Kd) como escrito no .mtl,
    // relativo à pasta do .mtl. "" quando não há textura.
    std::string diffuseTextureFile;
    bool hasDiffuseTexture = false;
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

struct OBJResult {
    Geometry::Mesh3D mesh;
    bool  success = false;
    std::string errorMessage;
    // Partes do modelo, na ordem do arquivo (vazia só quando falha).
    // `mesh.parts` carrega a mesma lista, para a viewport desenhar
    // cada parte separadamente sem precisar recarregar o arquivo.
    std::vector<OBJPart> parts;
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
