#include "Engine/Scene/SceneLoader.hpp"

#include <cassert>
#include <iostream>
#include <sstream>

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
    );
    Sharp::Engine::Scene::SceneData scene;
    std::string error;
    assert(Sharp::Engine::Scene::ParseScene(input, scene, error));
    assert(scene.nodes.size() == 2);
    assert(scene.rootIndex == 0);
    assert(scene.nodes[0].name == "Principal");
    assert(scene.nodes[1].type == "Sky3D");
    assert(scene.nodes[1].hasSky);
    assert(scene.nodes[1].skyCloudQuality == 1);

    std::istringstream invalid("NODE 1 2 Sprite2D Orphan\n");
    assert(!Sharp::Engine::Scene::ParseScene(invalid, scene, error));
    assert(error.find("pai inexistente") != std::string::npos);

    std::cout << "Scene loader export tests passed\n";
    return 0;
}
