#include "Engine/Scene/SceneLoader.hpp"
#include "Functions/Export/ApkPackager.hpp"
#include "Functions/Export/ZipArchive.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

int main() {
    std::istringstream input(
        "NODE 1 0 Cena3D Principal\n"
        "TRANSFORM 0 0 0 0 0 0 1 1 1\n"
        "PROPERTIES 1 0 0 1 1 1 1\n"
        "PHYSICS 1 1 0.5 0 0\n"
        "VISUAL - -\n"
        "SCRIPT -\n"
        "NODE 2 1 Sky3D Sky\n"
        "TRANSFORM 0 0 0 0 0 0 1 1 1\n"
        "PROPERTIES 1 0 0 1 1 1 1\n"
        "PHYSICS 1 1 0.5 0 0\n"
        "VISUAL - -\n"
        "SCRIPT -\n"
        "SKY 1 0.42 0.66 0.36 2.4 1.8 0.0045 0.82 0.55 3 3.5 0.12 "
        "1 1 0.44 1.25 1200 0.00042 0.0045 0.92 1 0 "
        "0.06 0.22 0.72 1 0.66 0.80 0.94 1 0.10 0.13 0.09 1 1\n"
        "NODE 3 2 CloudVolume3D LegacyNode\n"
    );
    Sharp::Engine::Scene::SceneData scene;
    std::string error;
    assert(Sharp::Engine::Scene::ParseScene(input, scene, error));
    assert(scene.nodes.size() == 2);
    assert(scene.rootIndex == 0);
    assert(scene.nodes[0].name == "Principal");
    assert(scene.nodes[1].type == "Sky3D");
    assert(scene.nodes[1].hasSky);
    assert(scene.nodes[1].skyEnableStars);

    std::istringstream modernSky(
        "NODE 1 0 Sky3D ModernSky\n"
        "SKY2 1 0.42 0.66 0.36 2.4 1.8 0.0045 0.82 0.55 3 3.5 0.12 "
        "1 1 0.4 0.06 0.22 0.72 1 0.66 0.80 0.94 1 "
        "0.36 0.43 0.52 0.55 0.045 1.3 1 0.45 1 1 1 1\n");
    assert(Sharp::Engine::Scene::ParseScene(modernSky, scene, error));
    assert(scene.nodes.size() == 1);
    assert(std::abs(scene.nodes[0].skySunGlare - 1.3f) < 0.001f);
    assert(std::abs(scene.nodes[0].skyStarIntensity - 0.4f) < 0.001f);

    std::istringstream invalid("NODE 1 2 Sprite2D Orphan\n");
    assert(!Sharp::Engine::Scene::ParseScene(invalid, scene, error));
    assert(error.find("pai inexistente") != std::string::npos);

    const std::filesystem::path tempRoot = "tests/temp_export_zip";
    std::filesystem::remove_all(tempRoot);
    std::filesystem::create_directories(tempRoot / "game" / "Scenes");
    {
        std::ofstream gameFile(tempRoot / "game" / "Scenes" / "main.shcn", std::ios::binary);
        gameFile << "scene data";
        assert(gameFile.good());
    }
    assert(Sharp::Functions::CreateZipFromDirectory(
        tempRoot.string(), (tempRoot.parent_path() / "export-test.zip").string(), &error));
    {
        std::ifstream zip(tempRoot.parent_path() / "export-test.zip", std::ios::binary);
        std::vector<unsigned char> signature(4);
        zip.read(reinterpret_cast<char*>(signature.data()), 4);
        assert(signature == std::vector<unsigned char>({0x50, 0x4b, 0x03, 0x04}));
    }
    std::filesystem::remove_all(tempRoot);
    std::filesystem::remove(tempRoot.parent_path() / "export-test.zip");

    // Per-project signing key: generated on first use, stable afterwards,
    // and different projects get different keys. No embedded shared key.
    const std::filesystem::path keyRoot = "tests/temp_signing_key";
    std::filesystem::remove_all(keyRoot);
    std::filesystem::create_directories(keyRoot / "game-a");
    std::filesystem::create_directories(keyRoot / "game-b");
    std::vector<uint8_t> certA, certAAgain, certB;
    std::string keyError;
    assert(Sharp::Functions::ApkPackager::EnsureProjectSigningKey(
        (keyRoot / "game-a").string(), certA, nullptr, &keyError));
    assert(!certA.empty());
    assert(std::filesystem::exists(keyRoot / "game-a" / "sharp-signing.key"));
    assert(Sharp::Functions::ApkPackager::EnsureProjectSigningKey(
        (keyRoot / "game-a").string(), certAAgain, nullptr, &keyError));
    assert(certA == certAAgain);
    assert(Sharp::Functions::ApkPackager::EnsureProjectSigningKey(
        (keyRoot / "game-b").string(), certB, nullptr, &keyError));
    assert(certA != certB);
    std::filesystem::remove_all(keyRoot);

    std::cout << "Scene loader export tests passed\n";
    return 0;
}
