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
//    o / g  objetos / grupos → todos fundidos em uma única malha
//    mtllib / usemtl  → ignorados (use Material3D separado)
//    # comentários
//
//  Se o arquivo não tiver normais (vn) elas são calculadas
//  automaticamente por face (flat shading).
//  Tangentes e bitangentes são sempre recalculadas via
//  Mesh3D::CalculateTangents().
// ============================================================

#include "Engine/3D/Geometry/Mesh3D.hpp"
#include <string>

namespace Sharp::Loaders {

struct OBJResult {
    Geometry::Mesh3D mesh;
    bool  success = false;
    std::string errorMessage;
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
    using Loaders::OBJResult;
}
