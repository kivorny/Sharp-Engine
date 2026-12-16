"""Compile and exercise the software renderer's actual triangle BVH.
Run: python3 tests/test_shadow_occlusion.py (requires a C++20 compiler).
"""
from pathlib import Path
import subprocess
import tempfile
import unittest


class ShadowOcclusionTests(unittest.TestCase):
    def test_wall_blocks_sun_but_not_light_on_same_side(self):
        root = Path(__file__).resolve().parents[1]
        source = r'''
#include "Engine/3D/Renderer/ShadowOcclusion3D.hpp"
#include <cassert>
#include <iostream>
int main() {
    using Sharp::Renderer::ShadowOcclusion3D;
    ShadowOcclusion3D scene;
    // A wall between the model at the origin and the sun at +Z.
    // Repeated triangles force the BVH through internal nodes.
    for (int i = 0; i < 12; ++i) {
        scene.AddTriangle({-2,-2,1},{2,-2,1},{2,2,1});
        scene.AddTriangle({-2,-2,1},{2,2,1},{-2,2,1});
    }
    scene.Build();
    assert(scene.Visibility({0,0,0},{0,0,1},{0,0,1}) == 0);
    // Local light before the wall: its finite ray must remain visible.
    assert(scene.Visibility({0,0,0},{0,0,1},{0,0,1}, 0.5f) == 1);
    // A light behind the same wall must also be occluded.
    assert(scene.Visibility({0,0,0},{0,0,1},{0,0,1}, 2.0f) == 0);
    assert(scene.Visibility({3,0,0},{0,0,1},{0,0,1}) == 1);
    // A thin, reversed-face OBJ wall blocks rays from either side.
    assert(scene.Visibility({0,0,2},{0,0,-1},{0,0,-1}) == 0);
    // The surface does not shadow itself, and a parallel ray misses.
    assert(scene.Visibility({0,0,1},{0,0,1},{0,0,1}) == 1);
    assert(scene.Visibility({0,0,0},{0,1,0},{0,1,0}) == 1);
    scene.Clear(); scene.Build();
    assert(scene.Visibility({0,0,0},{0,0,1},{0,0,1}) == 1);
    // Moving the wall into place must immediately change visibility.
    scene.AddTriangle({-2,-2,0.25f},{2,-2,0.25f},{0,2,0.25f});
    scene.Build();
    assert(scene.Visibility({0,0,0},{0,0,1},{0,0,1}, 0.5f) == 0);
    std::cout << "Sun/local light occlusion, two-sided walls, self-bias, BVH and moving blockers passed\n";
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            cpp, binary = path / 'shadow.cpp', path / 'shadow-test'
            cpp.write_text(source)
            subprocess.run(['c++', '-std=c++20', '-Wall', '-Wextra', '-Werror',
                            '-I', str(root), str(cpp), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == '__main__':
    unittest.main()
