<p align="center">
  <img src="Logo/logo.png" alt="Sharp Engine" width="180">
</p>

<h1 align="center">Sharp Engine</h1>

> *Precisão. Velocidade. Simplicidade.*

Engine de jogos proprietária escrita em **C++17**, voltada para **Desktop (Linux/Windows) e Android**. O objetivo é ser a engine mais simples e organizada do mercado — eliminando a desorientação que devs enfrentam na Unreal, Unity e até na Godot.

---

## 🧠 Proposta Central

A maioria das engines tem tudo que você precisa — mas você passa mais tempo **procurando** do que **criando**. A Sharp Engine resolve isso com organização rígida e, no futuro, um **mini assistente integrado** que abre exatamente o que você precisa, explica cada parâmetro e pode configurar por você.

> *"Quero adicionar gravidade no meu personagem"*
> → Assistente abre o componente certo, mostra os parâmetros e explica cada um

---

## ✅ O que já existe

### Engine 2D (`Engine/2D`)
| Módulo | Conteúdo |
|---|---|
| **Core** | `Time2D` (delta time, FPS alvo), `Easing` (curvas de animação) |
| **Math** | `Vector2`, `Transform2D` |
| **Collision** | `Collider2D`, `Collision2D` (detecção e resolução), `SpatialHashGrid2D` (broad-phase) |
| **Physics** | `RigidBody2D`, `PhysicsWorld2D`, `PhysicsMaterial2D` |
| **Input** | Teclado, mouse e toque (`Input`, `KeyCode`) |
| **Animation** | `SpriteSheet2D`, `SpriteAnimation2D` |
| **Renderer** | `Window2D` (X11 / Android / headless), `Framebuffer`, `SoftwareRenderer2D`, `Renderer2D`, `Camera2D`, `Texture2D` (via stb_image), `Color` |

Tudo pode ser incluído de uma vez com `#include "Engine/2D/Engine2D.hpp"`.

### Engine 3D (`Engine/3D`)
| Módulo | Conteúdo |
|---|---|
| **Math** | `Vector3`, `Vector4`, `Matrix4x4`, `Quaternion`, `Transform3D` |
| **Geometry** | `Vertex3D`, `Mesh3D` e primitivas: `CreateCube`, `CreatePlane`, `CreateSphere`, `CreateCylinder`, `CreateCone`, `CreateCapsule`, `CreateTorus`, `CreateDisc`, `CreateCheckerboard` |
| **Camera** | `Camera3D` com órbita por mouse/toque e conversões `ScreenToRay` / `WorldToScreen` |
| **Sky** | `SkyRenderer` / `SkySettings`: LUT equiretangular em cache, espalhamento Rayleigh/Mie, disco solar + brilho, nuvens procedurais fBm, estrelas e névoa no horizonte |
| **Renderer** | `SoftwareRenderer3D` com interpolação perspectiva, near-plane clipping, iluminação Lambert/Blinn-Phong por pixel, materiais (`Material3D`), fog por distância, tone mapping ACES, correção gamma, alpha blending e `DepthBuffer` |

Header agregador: `Engine/3D/Engine3D.hpp`.

Atalho de nomes: `Engine/EngineAliases.hpp` expõe `Sharp::Engine::Framebuffer`, `DepthBuffer`, `SoftwareRenderer2D/3D` e `Camera2D/3D`.

### Interface (`Interface`)
- **Splash Screen** (`SplashView`) com o logo da engine e transição animada para o Hub.
- **Project Hub** (`MainView`) — listar, buscar, criar, importar, abrir, rodar e remover projetos, com animação de entrada (header, spinner de pontos orbitando, cards em cascata) e layout adaptável para telas compactas.
- **Editor** (`EditorView`) — aberto ao escolher um projeto no Hub:
  - **Modos de workspace:** 2D, 3D, Scripts, Plugins e Assistente de IA.
  - **Layout:** barra superior, Hub esquerdo e direito redimensionáveis, viewport central e barra inferior.
  - **Viewport central** renderizada pelos `SoftwareRenderer2D` / `SoftwareRenderer3D` (com `DepthBuffer`) e enviada para uma textura ImGui.
  - **Cena 3D:** cena `Cena3D` com nó filho `sky3D` configurável no inspetor (sol, atmosfera, nuvens, estrelas, cores), céu atmosférico, chão xadrez com fog, sombras de contato, primitivas de vitrine e nós do projeto. Joysticks virtuais com mapeamento correto, deadzone radial e multitoque (fallback mouse no desktop).
  - **Barra inferior:** Gerenciador de arquivos (com ícones de pasta/arquivo), Opções, Console e Animação.
  - **Menu hambúrguer** com Project Hub, Export Hub, reiniciar editor e sair — com confirmação e lista de arquivos não salvos.
  - **Play / Pause / Restart** da cena.
- **Dear ImGui** renderizado por um renderizador por software próprio (`ImGuiSoftwareRenderer`) no Desktop; no Android usa os backends OpenGL ES 3 + Android do ImGui.
- **Fontes e ícones embutidos** (`Interface/Fonts` — DejaVu Sans; `Interface/Icons`), sem arquivos externos.

### Funções (`Functions`)
- `MainFunctions` / `SplashFunctions` — lógica separada da UI (criar/importar/remover/escanear projetos, validação de nome).
- `EditorFunctions` — carregar/salvar projeto, árvore de cena (adicionar, remover, renomear, duplicar e selecionar nós), estado de play, scripts em disco, navegação de assets e console.
- `SceneNode` (`EditorProject.hpp`) — nó de cena com transform 2D/3D, visibilidade, cor, textura/mesh, colisão e física (Static/Dynamic/Kinematic, massa, atrito, quique, forma Box/Circle/Capsule) e script associado.
- **Projetos unificados** (como na Godot): todo projeto suporta 2D e 3D ao mesmo tempo, sem escolha de template. Estrutura criada: `Assets/`, `Scenes/`, `Scripts/` + `project.sharp`.
- `project.sharp` — metadados do projeto (`chave=valor`: nome, caminho, versão da engine, data de modificação, descrição).
- `scene.sharp` — cena salva em formato texto (`NODE`, `TRANSFORM`, `PROPERTIES`, `PHYSICS`, `VISUAL`, `SCRIPT`).
- **Alterações não salvas** ficam em memória até salvar; o editor avisa sobre arquivos novos/modificados.
- Pasta padrão de projetos: `Documents/Sharp Projects` (Desktop: `$HOME/Documents/Sharp Projects`; Android: `/storage/emulated/0/Documents/Sharp Projects`). Ela é escaneada automaticamente e a lista fica em `Saves/projects.cfg`.

### Plataformas
- **Linux** — janela via X11 (detectada automaticamente pelo CMake); sem X11, roda em modo **headless**.
- **Android** — núcleo em C++ via `NativeActivity` (`AndroidWindow`, biblioteca `sharp_engine`), com uma pequena `SharpActivity` em Java que mantém tela cheia imersiva, tela sempre ligada, suporte a notch, pede permissões (armazenamento, acesso a todos os arquivos no Android 11+, vibração) e cria a pasta `Documents/Sharp Projects`. OpenGL ES 3, orientação paisagem (`sensorLandscape`), ABIs `arm64-v8a`, `armeabi-v7a`, `x86_64`, `x86`, minSdk 21 / targetSdk 34.

---

## 🗂️ Estrutura do Repositório

```
Sharp-Engine/
├── .github/workflows/   — CI: build automático do APK Android
├── AI/                  — Mini assistente integrado (reservado)
├── Engine/
│   ├── 2D/              — Core, Math, Collision, Physics, Input, Animation, Renderer
│   ├── 3D/              — Math, Geometry, Camera, Renderer (software + depth buffer)
│   ├── EngineAliases.hpp — Atalhos de nomes em Sharp::Engine
│   ├── Platform/        — AndroidAssetManager
│   └── Vendor/          — stb_image, stb_image_write
├── Export/              — Exportação para plataformas (reservado)
├── Functions/           — Lógica do Splash, Project Hub (ProjectData) e Editor (EditorFunctions, SceneNode)
├── Interface/
│   ├── Assets/          — Ícones SVG (pasta, arquivo)
│   ├── Editor/          — Editor (EditorView)
│   ├── Fonts/           — Fonte DejaVu Sans embutida
│   ├── Icons/           — Ícones embutidos
│   ├── Main/            — Project Hub (MainView)
│   ├── Splash/          — Splash Screen (SplashView)
│   ├── Renderer/        — ImGuiSoftwareRenderer
│   └── ThirdParty/imgui — Dear ImGui + backends Android/OpenGL3
├── Logo/                — logo.png (usado no splash e empacotado no APK)
├── Platform/Android/    — Manifest, AndroidWindow, SharpActivity (Java), build.gradle, ícones, keystore
├── Saves/               — Projetos salvos (empacotado no APK)
├── examples/            — sandbox2d, project_hub, sharp_engine_app
├── tests/               — Testes 2D, 3D, Hub, Splash/transições e Editor
├── CMakeLists.txt       — Build Desktop e Android
└── build.gradle / settings.gradle / gradlew
```

---

## 🛠️ Compilando

### Desktop (Linux)
Requisitos: CMake ≥ 3.16, compilador C++17. Opcional: `libx11-dev` para janela nativa.

```bash
cmake -S . -B build
cmake --build build -j
```

Executáveis gerados:

| Alvo | Descrição |
|---|---|
| `SharpEngineApp` | App completo: Splash → Project Hub → Editor |
| `SharpEngineProjectHub` | Apenas o Project Hub |
| `SharpEngineSandbox2D` | Sandbox de testes da engine 2D |

```bash
./build/SharpEngineApp               # janela normal
./build/SharpEngineApp --fullscreen  # ou -f
./build/SharpEngineApp --headless    # ou -h (sem display, 120 frames)
```

Atalhos: **F11** alterna tela cheia, **Esc** fecha (quando nenhum modal está aberto).

### Android
Requisitos: JDK 17, Android SDK, NDK 25.2.9519653, CMake 3.22.1.

```bash
./gradlew assembleRelease
# APK em Platform/Android/build/outputs/apk/release/
```

O GitHub Actions (`.github/workflows/android.yml`) compila o APK a cada push na `main` e publica o artefato **SharpEngine-Android-APK**.

> ⚠️ O keystore e as senhas de assinatura estão no repositório apenas para desenvolvimento — troque antes de qualquer distribuição pública.

---

## 🧪 Testes

```bash
cmake -S . -B build && cmake --build build -j
cd build && ctest --output-on-failure
```

| Teste | Cobre |
|---|---|
| `Engine2DTests` | Math, colisão, física, input, animação, renderização 2D |
| `Engine3DTests` | Vetores, matrizes, quaternions, mesh, renderer 3D |
| `MainHubTests` | Project Hub: criar, importar, remover, buscar, animação de entrada |
| `SplashAndTransitionsTests` | Splash Screen e transição para o Hub |
| `EditorTests` | Editor: abrir/fechar projeto, cena e nós, modos, barra inferior, arquivos não salvos |
| `AllTests` | 2D + 3D combinados |

---

## 🛠️ Stack Técnica

| Componente | Tecnologia |
|---|---|
| Linguagem | C++17 |
| Build | CMake + Gradle (Android) |
| UI do Editor | Dear ImGui |
| Renderização | Software renderer próprio (2D e 3D); OpenGL ES 3 no Android |
| Imagens | stb_image / stb_image_write |
| Plataformas | Linux (X11/headless), Android (NDK) — Windows planejado |
| Scripting | Linguagem própria (planejada) |
| IA integrada | Mini assistente (planejado, integração futura com LLPT) |

---

## 🗺️ Roadmap

- [x] Janela nativa em C++ com Dear ImGui (Linux X11 + Android)
- [x] Platform Layer básico (Linux + Android NDK)
- [x] Renderização 2D por software, câmera, texturas e sprites
- [x] Física e colisão 2D
- [x] Base 3D (matemática, mesh, câmera, renderer com depth buffer)
- [x] Splash Screen e Project Hub
- [x] Editor com árvore de cena, viewport 2D/3D, console e gerenciador de arquivos
- [x] Projetos unificados 2D + 3D em `Documents/Sharp Projects`
- [x] Sistema de saves de projetos
- [x] Build Android automatizado (CI)
- [ ] Suporte a Windows (Win32)
- [ ] Renderização acelerada por GPU (OpenGL/Vulkan) no Desktop
- [ ] Editor de scripts completo e linguagem própria integrada ao editor
- [ ] Export Hub funcional
- [ ] Mini assistente integrado (versão básica)
- [ ] Exportação de jogos para Android/Desktop
- [ ] Linguagem de scripting própria
- [ ] Integração com LLPT (assistente local treinado para a engine)
- [ ] Versão pública da engine

---

## 👥 Equipe de Desenvolvimento

Desenvolvida por um desenvolvedor solo (**CEO e diretor técnico**) com apoio de **195 agentes de IA especializados** (Jules, Claude, ChatGPT, DeepSeek, Lovable, Gemini, Grok, Qwen, Kimi, Freebuff).

---

## 🔗 Projetos que usam a Sharp Engine

- **Zone Hero** — jogo de ação 3D single-player para Android, primeiro título sobre a Sharp Engine.

---

## 📌 Status

**Alpha (`0.1.0-alpha`)** — núcleo 2D funcional, base 3D, Splash, Project Hub e primeira versão do Editor prontos, build Android automatizado. Próximo foco: scripting, exportação e assistente integrado.

A Sharp Engine substitui o projeto anterior **ZHE Engine** (Zone Hero Engine), com escopo expandido para múltiplas plataformas e qualquer tipo de jogo.
