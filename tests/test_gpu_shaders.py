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

    def test_water_color_follows_uniforms(self):
        asyncio.run(self.check_water_color())

    _mesh_pixels = None

    def mesh_pixels(self):
        if GPUShaderTests._mesh_pixels is None:
            GPUShaderTests._mesh_pixels = asyncio.run(self.check_mesh_lighting())
        return GPUShaderTests._mesh_pixels

    def test_wall_blocks_direct_sunlight(self):
        pixels = self.mesh_pixels()
        self.assertGreater(pixels['sun'][0], 60, pixels)
        self.assertLessEqual(max(pixels['blocked'][:3]), 1, pixels)
        self.assertEqual(pixels['disabled'], pixels['sun'], pixels)

    def test_textured_obj_material_receives_shadows(self):
        pixels = self.mesh_pixels()
        self.assertLessEqual(max(pixels['textured'][:3]), 1, pixels)

    def test_light3d_illuminates_without_sunlight(self):
        pixels = self.mesh_pixels()
        self.assertGreater(pixels['local'][1], 60, pixels)
        self.assertLessEqual(pixels['local'][0], 1, pixels)
        self.assertLessEqual(pixels['local'][2], 1, pixels)

    async def check_mesh_lighting(self):
        source = (Path(__file__).resolve().parents[1] /
                  'Engine/3D/Renderer/GPURenderer3D.cpp').read_text()
        shaders = dict(re.findall(
            r'static const char\* (k\w+) = R"GLSL\((.*?)\)GLSL";', source, re.S))
        async with async_playwright() as playwright:
            browser = await playwright.chromium.launch(headless=True)
            try:
                page = await browser.new_page(viewport={'width': 1280, 'height': 1800})
                pixels = await page.evaluate(r'''(sources) => {
                    const canvas = document.createElement('canvas');
                    canvas.width = canvas.height = 32;
                    const gl = canvas.getContext('webgl2', {preserveDrawingBuffer: true});
                    if (!gl) throw new Error('WebGL 2 unavailable');
                    const program = name => {
                        const p = gl.createProgram();
                        for (const [type, suffix] of [[gl.VERTEX_SHADER, 'Vert'], [gl.FRAGMENT_SHADER, 'Frag']]) {
                            const shader = gl.createShader(type);
                            gl.shaderSource(shader, sources['k' + name + suffix]);
                            gl.compileShader(shader);
                            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
                            gl.attachShader(p, shader);
                        }
                        gl.linkProgram(p);
                        if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
                        return p;
                    };
                    const mesh = program('Mesh'), shadow = program('Shadow');
                    const identity = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1];
                    const lightVP = [1,0,0,0, 0,1,0,0, 0,0,-1,0, 0,0,0,1];
                    const vao = gl.createVertexArray(); gl.bindVertexArray(vao);
                    const buffer = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
                    const vertices = z => new Float32Array([-1,-1,z, 1,-1,z, 1,1,z, -1,-1,z, 1,1,z, -1,1,z]);
                    gl.bufferData(gl.ARRAY_BUFFER, vertices(0), gl.DYNAMIC_DRAW);
                    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0,3,gl.FLOAT,false,0,0);
                    gl.vertexAttrib3f(1,0,0,1); gl.vertexAttrib2f(2,0,0);
                    gl.vertexAttrib4f(3,1,1,1,1); gl.vertexAttrib3f(4,1,0,0); gl.vertexAttrib3f(5,0,1,0);
                    const texture = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, texture);
                    gl.texImage2D(gl.TEXTURE_2D,0,gl.DEPTH_COMPONENT24,32,32,0,gl.DEPTH_COMPONENT,gl.UNSIGNED_INT,null);
                    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);
                    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
                    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);
                    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
                    const fbo = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER,fbo);
                    gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.TEXTURE_2D,texture,0);
                    gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE);
                    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new Error('Shadow FBO incomplete');
                    const matrix = (p,n,v) => gl.uniformMatrix4fv(gl.getUniformLocation(p,n),false,v);
                    const f = (n,v) => gl.uniform1f(gl.getUniformLocation(mesh,n),v);
                    const i = (n,v) => gl.uniform1i(gl.getUniformLocation(mesh,n),v);
                    const v3 = (n,v) => gl.uniform3fv(gl.getUniformLocation(mesh,n),v);
                    function render(blocked, local, strength=1, textured=false) {
                        gl.bindFramebuffer(gl.FRAMEBUFFER,fbo); gl.viewport(0,0,32,32);
                        gl.enable(gl.DEPTH_TEST); gl.clearDepth(1); gl.clear(gl.DEPTH_BUFFER_BIT);
                        if (blocked) {
                            gl.useProgram(shadow); matrix(shadow,'uModel',identity); matrix(shadow,'uLightVP',lightVP);
                            gl.bufferData(gl.ARRAY_BUFFER,vertices(0.5),gl.DYNAMIC_DRAW); gl.drawArrays(gl.TRIANGLES,0,6);
                        }
                        gl.bindFramebuffer(gl.FRAMEBUFFER,null); gl.disable(gl.DEPTH_TEST);
                        gl.useProgram(mesh); gl.bufferData(gl.ARRAY_BUFFER,vertices(0),gl.DYNAMIC_DRAW);
                        for (const n of ['uMVP','uVP','uModel','uNormalMat','uSpotLightVP']) matrix(mesh,n,identity);
                        matrix(mesh,'uLightVP',lightVP);
                        gl.uniform4f(gl.getUniformLocation(mesh,'uAlbedo'),1,1,1,1);
                        gl.uniform2f(gl.getUniformLocation(mesh,'uUVTiling'),1,1);
                        f('uRoughness',0.8); f('uDiffuse',1); f('uAmbient',0); f('uSpecStr',0); f('uEmissive',0);
                        f('uShadowStrength',strength); f('uShininess',32); f('uAO',1);
                        v3('uLightDir',[0,0,-1]); v3('uLightColor',[1,1,1]); v3('uCameraPos',[0,0,5]);
                        i('uSunShadowEnabled',1); i('uSpotShadowEnabled',0); i('uShadowMap',6); i('uSpotShadowMap',7);
                        gl.activeTexture(gl.TEXTURE6); gl.bindTexture(gl.TEXTURE_2D,texture);
                        gl.activeTexture(gl.TEXTURE7); gl.bindTexture(gl.TEXTURE_2D,texture);
                        i('uPointLightCount',local ? 1 : 0); v3('uPointLightPos[0]',[0,0,2]);
                        v3('uPointLightColor[0]',[0,2,0]); f('uPointLightRange[0]',10); f('uPointLightCosAngle[0]',-2);
                        // Exercise the same textured material path used by imported OBJ models.
                        gl.activeTexture(gl.TEXTURE0);
                        const albedo = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D,albedo);
                        gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array([255,255,255,255]));
                        gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);
                        i('uAlbedoMap',0); i('uHasAlbedoMap',textured ? 1 : 0);
                        gl.clear(gl.COLOR_BUFFER_BIT); gl.drawArrays(gl.TRIANGLES,0,6);
                        const pixel = new Uint8Array(4); gl.readPixels(16,16,1,1,gl.RGBA,gl.UNSIGNED_BYTE,pixel);
                        const error = gl.getError(); if (error) throw new Error('GL error ' + error);
                        gl.deleteTexture(albedo); return Array.from(pixel);
                    }
                    return {sun:render(false,false), blocked:render(true,false),
                        local:render(true,true), textured:render(true,false,1,true),
                        disabled:render(true,false,0)};
                }''', shaders)
                print('Mesh lighting pixels:', pixels)
                return pixels
            finally:
                await browser.close()

    async def check_water_color(self):
        """Renderiza o shader de agua de verdade (WebGL 2) com a camera
        do editor (baixa, rasante, como no celular do Theo) e tres
        esquemas de cor: a media RGB da agua tem que seguir a cor
        escolhida nos uniforms — verde tem que ser verde, vermelha tem
        que ser vermelha. Antes do fix, em angulo rasante a agua era
        quase so reflexo do ceu e a cor do inspetor sumia."""
        source = (Path(__file__).resolve().parents[1] /
                  'Engine/3D/Renderer/GPURenderer3D.cpp').read_text()
        shaders = dict(re.findall(
            r'static const char\* (k\w+) = R"GLSL\((.*?)\)GLSL";', source, re.S))
        schemes = {
            'teal': {'shallow': [0.14, 0.77, 0.73, 0.38], 'deep': [0.015, 0.09, 0.24, 0.78]},
            'green': {'shallow': [0.10, 0.85, 0.25, 0.38], 'deep': [0.045, 0.38, 0.11, 0.78]},
            'red': {'shallow': [0.85, 0.15, 0.12, 0.38], 'deep': [0.38, 0.07, 0.05, 0.78]},
        }
        async with async_playwright() as playwright:
            browser = await playwright.chromium.launch(headless=True)
            try:
                page = await browser.new_page(viewport={'width': 256, 'height': 256})
                means = await page.evaluate(r'''(args) => {
                    const {sources, schemes} = args;
                    const canvas = document.createElement('canvas');
                    canvas.width = 256; canvas.height = 256;
                    const gl = canvas.getContext('webgl2', {preserveDrawingBuffer: true});
                    if (!gl) throw new Error('WebGL 2 unavailable');
                    const compile = (type, src) => {
                        const s = gl.createShader(type);
                        gl.shaderSource(s, src);
                        gl.compileShader(s);
                        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS))
                            throw new Error('compile: ' + gl.getShaderInfoLog(s));
                        return s;
                    };
                    const prog = gl.createProgram();
                    gl.attachShader(prog, compile(gl.VERTEX_SHADER, sources['kWaterVert']));
                    gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, sources['kWaterFrag']));
                    gl.linkProgram(prog);
                    if (!gl.getProgramParameter(prog, gl.LINK_STATUS))
                        throw new Error('link: ' + gl.getProgramInfoLog(prog));
                    gl.useProgram(prog);
                    // Grade 32x32 no plano [-0.5, 0.5]^2 (o vertex
                    // shader multiplica por uSize).
                    const seg = 32, pos = [];
                    for (let z = 0; z <= seg; z++)
                        for (let x = 0; x <= seg; x++)
                            pos.push(x / seg - 0.5, z / seg - 0.5);
                    const idx = [];
                    for (let z = 0; z < seg; z++) for (let x = 0; x < seg; x++) {
                        const a = z * (seg + 1) + x, b = a + 1, c = a + seg + 1, d = c + 1;
                        idx.push(a, d, b, a, c, d);
                    }
                    const vbo = gl.createBuffer();
                    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
                    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(pos), gl.STATIC_DRAW);
                    gl.enableVertexAttribArray(0);
                    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
                    const ebo = gl.createBuffer();
                    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ebo);
                    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array(idx), gl.STATIC_DRAW);
                    // VP da camera do editor: (0, 2.4, 7) olhando a origem.
                    const persp = (fov, aspect, near, far) => {
                        const f = 1 / Math.tan(fov / 2);
                        return [f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0,
                                (far + near) / (near - far), -1, 0, 0,
                                (2 * far * near) / (near - far), 0];
                    };
                    const lookAt = (eye, target, up) => {
                        let zx = eye[0] - target[0], zy = eye[1] - target[1], zz = eye[2] - target[2];
                        let l = Math.hypot(zx, zy, zz); zx /= l; zy /= l; zz /= l;
                        let xx = up[1] * zz - up[2] * zy, xy = up[2] * zx - up[0] * zz, xz = up[0] * zy - up[1] * zx;
                        l = Math.hypot(xx, xy, xz); xx /= l; xy /= l; xz /= l;
                        const yx = zy * xz - zz * xy, yy = zz * xx - zx * xz, yz = zx * xy - zy * xx;
                        return [xx, yx, zx, 0, xy, yy, zy, 0, xz, yz, zz, 0,
                            -(xx * eye[0] + xy * eye[1] + xz * eye[2]),
                            -(yx * eye[0] + yy * eye[1] + yz * eye[2]),
                            -(zx * eye[0] + zy * eye[1] + zz * eye[2]), 1];
                    };
                    const mul = (a, b) => {
                        const o = new Array(16).fill(0);
                        for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
                            let s = 0;
                            for (let k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k];
                            o[c * 4 + r] = s;
                        }
                        return o;
                    };
                    const vp = mul(persp(1.04719755, 1.0, 0.1, 100.0),
                                   lookAt([0, 2.4, 7], [0, 0, 0], [0, 1, 0]));
                    const U = (name) => gl.getUniformLocation(prog, name);
                    gl.uniformMatrix4fv(U('uVP'), false, new Float32Array(vp));
                    gl.uniform3f(U('uPosition'), 0, 0, 0);
                    gl.uniform2f(U('uSize'), 20, 20);
                    gl.uniform4f(U('uSkyHorizonColor'), 0.66, 0.80, 0.94, 1);
                    gl.uniform4f(U('uSkyZenithColor'), 0.06, 0.22, 0.72, 1);
                    gl.uniform1f(U('uWaveSpeed'), 0.9);
                    gl.uniform1f(U('uWaveHeight'), 0.3);
                    gl.uniform1f(U('uWaveScale'), 0.8);
                    gl.uniform1f(U('uChoppiness'), 0.55);
                    gl.uniform1f(U('uSpecularIntensity'), 1.6);
                    gl.uniform1f(U('uTime'), 2.0);
                    gl.uniform3f(U('uCameraPos'), 0, 2.4, 7);
                    const sunLen = Math.hypot(0.35, 0.62, 0.42);
                    gl.uniform3f(U('uLightDir'), 0.35 / sunLen, 0.62 / sunLen, 0.42 / sunLen);
                    gl.uniform3f(U('uLightColor'), 1, 1, 1);
                    gl.uniform2f(U('uFlow'), 0, 0);
                    gl.uniform1f(U('uFoamIntensity'), 1.0);
                    gl.uniform1i(U('uRippleCount'), 0);
                    for (let i = 0; i < 8; i++) gl.uniform4f(U('uRipples[' + i + ']'), 0, 0, 0, 0);
                    gl.enable(gl.BLEND);
                    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
                    gl.enable(gl.DEPTH_TEST);
                    gl.depthFunc(gl.LEQUAL);
                    const out = {};
                    for (const [name, scheme] of Object.entries(schemes)) {
                        gl.uniform4fv(U('uShallowColor'), scheme.shallow);
                        gl.uniform4fv(U('uDeepColor'), scheme.deep);
                        gl.clearColor(0, 0, 0, 0);
                        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
                        gl.drawElements(gl.TRIANGLES, idx.length, gl.UNSIGNED_INT, 0);
                        const px = new Uint8Array(256 * 256 * 4);
                        gl.readPixels(0, 0, 256, 256, gl.RGBA, gl.UNSIGNED_BYTE, px);
                        let r = 0, g = 0, b = 0, n = 0;
                        for (let i = 0; i < px.length; i += 4) {
                            if (px[i + 3] > 25) { r += px[i]; g += px[i + 1]; b += px[i + 2]; n++; }
                        }
                        if (n < 1000) throw new Error(name + ': poucos pixels de agua (' + n + ')');
                        out[name] = {r: r / n / 255, g: g / n / 255, b: b / n / 255, n};
                    }
                    return out;
                }''', {'sources': shaders, 'schemes': schemes})
                self.assertEqual(set(means), {'teal', 'green', 'red'})
                teal, green, red = means['teal'], means['green'], means['red']
                self.assertGreater(teal['b'], teal['r'] * 1.2, f'teal: {teal}')
                self.assertGreater(green['g'], green['b'], f'green: {green}')
                self.assertGreater(green['g'], green['r'], f'green: {green}')
                self.assertGreater(green['g'] - teal['g'], 0.03, f'green vs teal: {green} {teal}')
                self.assertGreater(red['r'], red['g'], f'red: {red}')
                self.assertGreater(red['r'], red['b'], f'red: {red}')
            finally:
                await browser.close()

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
                    return ['Mesh', 'Shadow', 'Grid', 'Sky', 'Water', 'WaterFallback', 'WaterDrop', 'Billboard'].map(name => {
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
                self.assertEqual(len(results), 8)
                for result in results:
                    with self.subTest(program=result['name']):
                        self.assertTrue(result['linked'], result['log'])
            finally:
                await browser.close()


if __name__ == '__main__':
    unittest.main()
