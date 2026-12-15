<p align="center">
  <img src="Logo/logo.png" alt="Sharp Engine" width="160">
</p>

<h1 align="center">Sharp Engine</h1>

<p align="center"><em>Precisão. Velocidade. Simplicidade.</em></p>

Sharp Engine é uma engine de jogos C++20 com editor integrado, suporte a 2D e
3D e núcleo Rust para computação paralela. A renderização de nuvens foi
removida; o projeto continua usando Rust e mantém o Rust Core no build.

## Recursos

- **2D e 3D:** matemática, física, colisão, cenas, materiais e renderers por
  software e OpenGL ES 3.
- **Editor:** Project Hub, hierarquia de cenas, inspetor, viewports, console e
  gerenciador de arquivos com Dear ImGui.
- **World Streaming:** o viewport 3D do editor divide o espaço em regiões de
  128 unidades, carrega meshes da região da câmera em segundo plano, antecipa regiões à
  frente da visão e descarrega meshes CPU/GPU distantes após um período de cache.
  A hierarquia e os dados da cena permanecem intactos. O limite do cache de meshes
  se adapta à RAM física (1/16, limitado a 16–128 MiB). O sistema pertence ao
  editor e jogos exportados não o vinculam por padrão; uma futura opção explícita
  poderá incluir streaming no jogo.
- **Céu e água:** atmosfera, sol, estrelas, iluminação e água configurável.
- **ShScripts:** runtime C++ para scripts `.shscripts` e exportação C++.
- **Arquivos:** projetos `project.sharp`, cenas `.shcn`, scripts `.shscripts` e
  assets em `Assets/`.
- **Rust Core:** compilado via Cargo como biblioteca estática; Rayon mantém o
  suporte a computação paralela que continuará sendo usado pela Engine.

## Plataformas

- **Linux:** desktop e modo headless; X11 é opcional.
- **Android:** NativeActivity, EGL, OpenGL ES 3 e ABI `arm64-v8a`.
- **Windows:** planejado.

## Compilação

Requisitos: CMake 3.16+, compilador C++20, Rust/Cargo e acesso ao crates.io.
Para Android, também são necessários JDK 17, Android SDK, NDK 25.2.9519653 e
CMake 3.22.1.

### Linux

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Executáveis: `build/SharpEngineApp`, `build/SharpEngineProjectHub` e
`build/SharpEngineSandbox2D`.

### Android

```bash
./gradlew assembleRelease
```

O APK fica em `Platform/Android/build/outputs/apk/release/`.

## Estrutura

```text
Engine/       Engine 2D/3D, cenas, ShScripts e Rust Core
Functions/    Projetos, editor e exportação
Interface/    Editor, Project Hub e Dear ImGui
Platform/     Integração Android
tests/        Testes C++ e auxiliares
```

Os testes desktop são executados com CTest. Para testar o núcleo Rust:

```bash
cargo test --manifest-path Engine/RustCore/Cargo.toml
```

**Status:** Alpha (`0.1.0-alpha`). O núcleo principal permanece em C++20 e
Rust continua integrado para computação paralela.
