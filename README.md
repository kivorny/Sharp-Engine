<p align="center">
  <img src="Logo/logo.png" alt="Sharp Engine" width="160">
</p>

<h1 align="center">Sharp Engine</h1>

<p align="center"><em>Precisão. Velocidade. Simplicidade.</em></p>

<p align="center">
  <a href="https://github.com/kivorny/Sharp-Engine/actions/workflows/desktop.yml">
    <img src="https://github.com/kivorny/Sharp-Engine/actions/workflows/desktop.yml/badge.svg" alt="Desktop Build and Tests">
  </a>
  <a href="https://github.com/kivorny/Sharp-Engine/actions/workflows/android.yml">
    <img src="https://github.com/kivorny/Sharp-Engine/actions/workflows/android.yml/badge.svg" alt="Android APK Build">
  </a>
</p>

Sharp Engine é uma engine de jogos C++20 com editor integrado, suporte a jogos
2D e 3D e um núcleo Rust dedicado a operações paralelas. O projeto oferece
renderização por software e OpenGL ES 3, scripting e ferramentas de exportação
para desenvolver, testar e publicar projetos.

## Índice

- [Recursos](#recursos)
- [Plataformas](#plataformas)
- [Pré-requisitos](#pré-requisitos)
- [Compilação no Linux](#compilação-no-linux)
- [Compilação no Android](#compilação-no-android)
- [Executáveis](#executáveis)
- [Testes](#testes)
- [Estrutura do projeto](#estrutura-do-projeto)
- [Status](#status)

## Recursos

- **Jogos 2D e 3D:** matemática, transformações, física, colisão, cenas,
  materiais, iluminação e modelos OBJ com MTL (`map_Kd`, `map_Pm`, `map_Pr`),
  STL, PLY e glTF 2.0 (.gltf/.glb).
- **Renderização:** renderizador por software e renderizador OpenGL ES 3,
  framebuffer, texturas, profundidade e câmeras 2D/3D.
- **Editor integrado:** Project Hub, hierarquia de cenas, inspetor, viewports,
  console, gerenciamento de arquivos e Dear ImGui.
- **World Streaming:** o viewport 3D divide o mundo em regiões de 128 unidades,
  mantém uma área próxima e um cone à frente da câmera carregados, pré-carrega
  regiões adiante e descarrega meshes CPU/GPU distantes depois de um período de
  cache. A hierarquia da cena permanece intacta; o orçamento de 16–128 MiB
  considera também os buffers GPU residentes. O streaming é usado pelo editor
  e não é vinculado automaticamente aos projetos exportados.
- **Ambiente 3D:** céu, sol, estrelas, luzes pontuais e água configurável.
- **ShScripts:** linguagem de scripts com lexer, parser, AST, runtime C++ e
  transpilação/exportação para C++.
- **Projetos e assets:** projetos `project.sharp`, cenas `.shcn`, scripts
  `.shscripts` e recursos em `Assets/`.
- **Rust Core:** biblioteca estática construída pelo Cargo com suporte paralelo
  baseado em Rayon.

## Plataformas

- **Linux:** desktop e modo headless; X11 é detectado opcionalmente pelo CMake.
- **Android:** NativeActivity, EGL, OpenGL ES 3 e ABI `arm64-v8a`.
- **Windows:** planejado; a infraestrutura atual é voltada principalmente a Linux
  e Android.

## Pré-requisitos

### Desktop

- CMake 3.16 ou superior
- Compilador C++20
- Rust e Cargo
- Acesso ao crates.io

### Linux

Dependências típicas em distribuições baseadas em Debian/Ubuntu:

```bash
sudo apt-get update
sudo apt-get install cmake build-essential rustc cargo libx11-dev
```

X11 é opcional. O binário pode ser compilado sem `libx11-dev`, quando disponível.

### Android

- JDK 17
- Android SDK
- Android NDK 25.2.9519653
- CMake 3.22.1
- Rust com o target `aarch64-linux-android`

## Compilação no Linux

```bash
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Para gerar apenas um executável:

```bash
cmake --build build --target SharpEngineApp
```

O Rust Core é compilado automaticamente pelo CMake antes dos targets que dependem
dele.

## Compilação no Android

```bash
export ANDROID_NDK_HOME="$ANDROID_SDK_ROOT/ndk/25.2.9519653"
./gradlew assembleRelease
```

O APK fica em `Platform/Android/build/outputs/apk/release/`.

## Executáveis

Após a compilação no Linux:

- `build/SharpEngineApp` - aplicação principal da engine/editor.
- `build/SharpEngineProjectHub` - gerenciador de projetos.
- `build/SharpEngineSandbox2D` - sandbox para testes 2D.

## Testes

Os testes desktop são registrados no CTest:

```bash
ctest --test-dir build --output-on-failure
```

O núcleo Rust pode ser testado separadamente:

```bash
cargo test --manifest-path Engine/RustCore/Cargo.toml
```

## Estrutura do projeto

```text
.github/      Workflows de desktop e Android
Engine/       Núcleo 2D/3D, cenas, scripting e Rust Core
examples/     Aplicações e sandboxes de exemplo
Functions/    Projetos, ferramentas do editor e exportação
Interface/    Editor, Project Hub, renderização ImGui e Dear ImGui
Platform/     Integração Android
tests/        Testes C++ e auxiliares
Logo/         Identidade visual do projeto
```

## Status

**Alpha** (`0.1.0-alpha`). O núcleo principal permanece em C++20, com Rust
integrado para computação paralela e novas interfaces e ferramentas em evolução.
