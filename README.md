<p align="center">
  <img src="Logo/logo.png" alt="Sharp Engine" width="180">
</p>

<h1 align="center">Sharp Engine</h1>

<p align="center"><em>Precisão. Velocidade. Simplicidade.</em></p>

<p align="center">
  <img alt="Versão" src="https://img.shields.io/badge/vers%C3%A3o-0.1.0--alpha-00b4d8">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-blue">
  <img alt="Rust" src="https://img.shields.io/badge/Rust-Core-orange">
  <img alt="Plataformas" src="https://img.shields.io/badge/plataformas-Android%20%7C%20Linux-informational">
  <img alt="Status" src="https://img.shields.io/badge/status-alpha-orange">
</p>

Sharp Engine é uma engine de jogos C++20 com um núcleo Rust para computação
paralela de densidade volumétrica. O projeto prioriza uma arquitetura direta,
um editor integrado e builds para Android e desktop Linux.

---

## 📑 Sumário

- [Proposta Central](#-proposta-central)
- [Visão Geral da Arquitetura](#-visão-geral-da-arquitetura)
- [Nodes do Editor](#-nodes-do-editor)
- [O que já existe](#-o-que-já-existe)
  - [Engine 2D](#engine-2d-engine2d)
  - [Engine 3D](#engine-3d-engine3d)
  - [Interface](#interface-interface)
  - [Funções](#funções-functions)
  - [Formatos de arquivo](#formatos-de-arquivo)
  - [Plataformas](#plataformas)
- [Estrutura do Repositório](#️-estrutura-do-repositório)
- [Compilando](#️-compilando)
- [Testes](#-testes)
- [Problemas Conhecidos](#️-problemas-conhecidos)
- [Stack Técnica](#-stack-técnica)
- [Roadmap](#️-roadmap)

---

## 🧠 Proposta Central

A engine mantém ferramentas e conceitos próximos de quem cria: cenas, nodes,
renderização e scripts ficam organizados em módulos pequenos. A meta é reduzir
configuração e navegação desnecessárias sem esconder como o projeto funciona.

## 🧭 Nodes do Editor

Os catálogos e fábricas de nodes ficam em
[`Functions/Editor/Tools`](Functions/Editor/Tools), separados por 2D e 3D.
`EditorView` apresenta as opções e o inspetor edita propriedades específicas
como transformações, água, iluminação e nuvens. O `CloudVolume3D` é um
componente filho opcional de `Sky3D` para ajustar e salvar a camada volumétrica.

## 🧩 Visão Geral da Arquitetura

As bibliotecas C++ são organizadas pelo CMake; o Rust Core é compilado pelo
Cargo como biblioteca estática e conectado ao `Engine3D` por uma ABI C pequena.

```text
┌───────────────────────────────────────────────────────────┐
│ Interface — Splash, Project Hub e Editor (Dear ImGui)     │
├─────────────────────────────┬─────────────────────────────┤
│ Functions — projetos, cenas│ Engine3D — renderização 3D  │
│ e regras do editor          │ e Rust Core (nuvens 3D)     │
├─────────────────────────────┼─────────────────────────────┤
│ Engine2D — math, física,    │ ShScripts — lexer, runtime  │
│ colisão, input, renderer    │ e transpiler C++            │
└─────────────────────────────┴─────────────────────────────┘
     Platform/Android — NativeActivity, EGL e OpenGL ES 3
```

- **Engine2D / Engine3D:** matemática, física, cenas e renderers por software
  ou OpenGL ES 3. O shader de céu GPU integra a densidade volumétrica 3D.
- **Rust Core (`Engine/RustCore`):** `staticlib` C ABI; Rayon paraleliza a
  geração determinística do campo 3D de densidade Worley.
- **Functions / Interface:** regras de projeto e editor, com UI Dear ImGui.
- **ShScripts:** runtime C++ para a linguagem `.sharp`.
- Os componentes compartilham tipos sob `Sharp::`; o ABI C isola a fronteira
  entre o renderer C++ e o código Rust.

## ✅ O que já existe

### Engine 2D (`Engine/2D`)

Math, colisão, física, input, animação, texturas, framebuffer e renderização
por software.

### Engine 3D (`Engine/3D`)

Math, câmera, meshes com LODs, colisão/física, água, materiais e renderers
software/GPU. `SkyRenderer` faz o raymarching de nuvens na CPU; no caminho GLES,
`GPURenderer3D` envia a densidade Worley gerada em Rust para uma textura 3D
amostrada pelo shader de céu. Os parâmetros de cobertura, escala, altitude,
espessura e opacidade são editáveis no inspetor do `Sky3D`.

### Interface (`Interface`)

Editor e Project Hub em Dear ImGui, com hierarquia de cenas, inspetor, viewports
2D/3D, console e gerenciador de arquivos. A viewport Android usa OpenGL ES 3;
no desktop a viewport 3D também pode usar o renderer por software.

### Funções (`Functions`)

Gestão de projetos e cenas, criação e edição de nodes, ferramentas de editor e
exportação.

### Linguagem ShScripts (`.sharp`)

Runtime C++ com variáveis, funções, closures, controle de fluxo e funções
nativas extensíveis. O transpiler C++ continua disponível para exportação.

### Formatos de arquivo

Projetos guardam metadados em `project.sharp`, cenas em `.shcn`, scripts em
`.sharp` e assets em `Assets/`.

### Plataformas

- **Android:** NativeActivity, NDK, EGL e OpenGL ES 3; o build Rust é para
  `aarch64-linux-android` (`arm64-v8a`).
- **Linux:** X11 opcional; sem X11, ferramentas podem operar headless.
- **Windows:** planejado.

## 🗂️ Estrutura do Repositório

```text
Sharp-Engine/
├── Engine/
│   ├── 2D/                 — engine 2D
│   ├── 3D/                 — renderer, céu e engine 3D
│   ├── RustCore/           — Cargo staticlib e FFI de nuvens volumétricas
│   ├── Scene/              — parser de cenas
│   └── Scripting/          — runtime ShScripts
├── Functions/              — projetos, editor e exportação
├── Interface/              — Editor, Hub e Dear ImGui
├── Platform/Android/       — Gradle, NativeActivity e assets Android
├── tests/                  — testes C++ e testes auxiliares de shader
├── CMakeLists.txt          — build C++20 + Cargo
└── README.md
```

## 🛠️ Compilando

### Requisitos

- CMake 3.16+, compilador C++20, Rust/Cargo e acesso ao crates.io para Rayon.
- Android: JDK 17, Android SDK, NDK 25.2.9519653 e CMake 3.22.1.

O CMake chama Cargo e coloca os artefatos Rust dentro do diretório de build.
Para Android, o NDK deve fornecer o linker Clang para `arm64-v8a`.

### Desktop (Linux)

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Executáveis úteis: `build/SharpEngineApp` (aplicativo), `SharpEngineProjectHub`
e `SharpEngineSandbox2D`.

### Android

```bash
./gradlew assembleRelease
```

O APK é gerado em `Platform/Android/build/outputs/apk/release/`. O workflow
`.github/workflows/android.yml` permite build automático e execução manual.

## 🧪 Testes

`ctest --test-dir build --output-on-failure` executa os testes 2D, 3D, Editor,
Hub, Splash, scripts e exportação. O workflow Desktop também compila os alvos e
roda a suíte. `cargo test --manifest-path Engine/RustCore/Cargo.toml` cobre a
geração do buffer e a validação de entradas Rust.

## ⚠️ Problemas Conhecidos

- Plugins e assistente de IA ainda são principalmente interfaces.
- Exportação para desktop depende de players pré-compilados; o fluxo de APK
  exportado por projeto ainda precisa do template e assinatura correspondentes.
- Android é atualmente configurado para ABI `arm64-v8a`, necessária ao Rust
  Core nesta versão.

## 🛠️ Stack Técnica

| Componente | Tecnologia |
|---|---|
| Engine | C++20 |
| Núcleo de densidade volumétrica | Rust `staticlib`, FFI C e Rayon |
| Build desktop / Android | CMake + Cargo / Gradle |
| Interface | Dear ImGui |
| Renderização | OpenGL ES 3.0, GLSL e renderers por software |
| Plataformas | Android NDK (`aarch64`), Linux (X11/headless) |
| Scripting | Runtime C++ para `.sharp` |
| CI | GitHub Actions |

## 🗺️ Roadmap

- [x] Engine 2D, base 3D, Editor e cenas unificadas.
- [x] Sky procedural com sol, estrelas e nuvens volumétricas.
- [x] Rust Core paralelo para densidade Worley, integrado ao CMake e GLES.
- [x] Builds Android e testes desktop em CI.
- [ ] Suporte a Windows e renderização GPU desktop.
- [ ] Execução de scripts integrada às cenas e exportação completa.
- [ ] Plugins e assistente integrados.

---

**Status:** Alpha (`0.1.0-alpha`). A arquitetura híbrida mantém o core da engine
em C++20 e usa Rust onde a geração paralela do campo volumétrico beneficia o
renderer. Consulte o [roadmap](#️-roadmap) para o escopo em desenvolvimento.
