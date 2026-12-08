"""Link the engine's actual GLES 3 shaders in WebGL 2 (pip install playwright).
Run: python tests/test_gpu_shaders.py
Requires a Playwright Chromium installation (playwright install chromium).
"""
import asyncio
from pathlib import Path
import re
import unittest
from playwright.async_api import async_playwright


class GPUShaderTests(unittest.TestCase):
    def test_all_renderer_programs_link(self):
        asyncio.run(self.check_programs())

    async def check_programs(self):
        source = (Path(__file__).resolve().parents[1] /
                  'Engine/3D/Renderer/GPURenderer3D.cpp').read_text()
        shaders = dict(re.findall(
            r'static const char\* (k\w+) = R"GLSL\((.*?)\)GLSL";', source, re.S))
        async with async_playwright() as playwright:
            browser = await playwright.chromium.launch(headless=True)
            try:
                page = await browser.new_page(viewport={'width': 1280, 'height': 1800})
                results = await page.evaluate('''(sources) => {
                    const gl = document.createElement('canvas').getContext('webgl2');
                    if (!gl) throw new Error('WebGL 2 unavailable');
                    return ['Mesh', 'Grid', 'Sky', 'Water'].map(name => {
                        const compile = (type, source) => {
                            if (!source) throw new Error('Missing shader source');
                            const shader = gl.createShader(type);
                            gl.shaderSource(shader, source);
                            gl.compileShader(shader);
                            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS))
                                throw new Error(name + ': ' + gl.getShaderInfoLog(shader));
                            return shader;
                        };
                        const vertex = compile(gl.VERTEX_SHADER, sources['k' + name + 'Vert']);
                        const fragment = compile(gl.FRAGMENT_SHADER, sources['k' + name + 'Frag']);
                        const program = gl.createProgram();
                        gl.attachShader(program, vertex);
                        gl.attachShader(program, fragment);
                        gl.linkProgram(program);
                        const result = {name, linked: gl.getProgramParameter(program, gl.LINK_STATUS),
                            log: gl.getProgramInfoLog(program)};
                        gl.deleteProgram(program);
                        gl.deleteShader(vertex);
                        gl.deleteShader(fragment);
                        return result;
                    });
                }''', shaders)
                self.assertEqual(len(results), 4)
                for result in results:
                    with self.subTest(program=result['name']):
                        self.assertTrue(result['linked'], result['log'])
            finally:
                await browser.close()


if __name__ == '__main__':
    unittest.main()
