<p align="center">
  <img src="Logo/logo.png" alt="Sharp Engine" width="180">
</p>

<h1 align="center">Sharp Engine</h1>

<p align="center"><em>Precisão. Velocidade. Simplicidade.</em></p>

<p align="center">
  <img alt="Versão" src="https://img.shields.io/badge/vers%C3%A3o-0.1.0--alpha-00b4d8">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-blue">
  <img alt="Plataformas" src="https://img.shields.io/badge/plataformas-Android%20%7C%20Linux-informational">
  <img alt="Status" src="https://img.shields.io/badge/status-alpha-orange">
</p>

Engine de jogos proprietária escrita em **C++20**, voltada para **Android e Desktop (Linux, Windows planejado)**. O objetivo é ser a engine mais simples e organizada do mercado — eliminando a desorientação que devs enfrentam na Unreal, Unity e até na Godot.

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

A maioria das engines tem tudo que você precisa — mas você passa mais tempo **procurando** do que **criando**. A Sharp Engine resolve isso com organização rígida e, no futuro, um **mini assistente integrado** que abre exatamente o que você precisa, explica cada parâmetro e pode configurar por você.

> *"Quero adicionar gravidade no meu personagem"*
> → Assistente abre o componente certo, mostra os parâmetros e explica cada um

---

## 🧭 Nodes do Editor

Todos os nodes disponíveis nas scenes 2D e 3D são centralizados na pasta
[`Functions/Editor/Tools`](Functions/Editor/Tools):

| Área | Pasta | Responsabilidade |
|---|---|---|
| **2D** | [`Tools/2D`](Functions/Editor/Tools/2D) | Catálogo e criação de `Node2D`, `Sprite2D`, `Camera2D`, `RigidBody2D`, `CollisionShape`, `Control`, `Label` e `Button` |
| **3D** | [`Tools/3D`](Functions/Editor/Tools/3D) | Catálogo e criação de `Node3D`, `MeshInstance3D`, `Camera3D`, `Light3D`, `Cena3D`, `Sky3D`, `Water3D` e `Sun3D` |

Os nomes dos nodes, seus tipos internos e as regras de criação ficam nas fábricas
de `Tools`. A interface do editor (`EditorView`) consome esse catálogo para montar
o seletor de filhos, evitando definições duplicadas. Regras especiais — como a
unicidade de `Sky3D` na cena e os filhos válidos de cada tipo 3D — são aplicadas
pela camada `EditorTools` e pelo `EditorFunctions`. Os ícones da hierarquia são
rasterizados dos SVGs em `Functions/Editor/Tools/images nodes` com os headers
NanoSVG vendorizados em `Engine/Vendor`. Os tipos 2D usam o ícone de cena 2D;
os tipos 3D usam seus ícones específicos de câmera, luz, malha, cena, céu, sol
ou água. Esses SVGs também são incluídos nos assets do APK Android.

---

## 🧩 Visão Geral da Arquitetura

O código é dividido em cinco bibliotecas estáticas (CMake), cada uma com uma responsabilidade clara:

```
┌─────────────────────────────────────────────────────────┐
│ Interface — Splash, Project Hub e Editor (Dear ImGui)   │
├────────────────────────────┬────────────────────────────┤
│ Functions — projetos, cenas, nós e exportação          │
├────────────────────────────┼────────────────────────────┤
│ Engine3D — math, mesh,     │ Engine2D — math, física,  │
│ câmera e renderers         │ colisão, input, renderer  │
├────────────────────────────┴────────────────────────────┤
│ ShScripts — lexer, parser, runtime e transpiler C++     │
└─────────────────────────────────────────────────────────┘
       Platform/Android (NativeActivity + EGL/GLES3)
```

- **Engine2D** — núcleo 2D + `Engine/Platform` (AndroidAssetManager).
- **Engine3D** — depende de Engine2D (reaproveita `Color`, `Framebuffer`, `Texture2D`, `Vector2`).
- **ShScripts** — interpretador da linguagem `.sharp`, independente da engine.
- **Functions** — regras de negócio separadas da UI, incluindo projetos, cenas e exportação; usa Engine2D e ShScripts.
- **Interface** — telas em Dear ImGui; depende de Engine2D, Engine3D e Functions.
- No Android tudo é empacotado na biblioteca compartilhada **`sharp_engine`**.

Tudo fica dentro do namespace `Sharp` (`Sharp::Math`, `Sharp::Renderer`, `Sharp::Geometry`, `Sharp::Functions`, `Sharp::Interface`, `Sharp::Platform::Android`), com aliases curtos como `Sharp::Mesh3D` e `Sharp::SkySettings`.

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

Header agregador: `#include "Engine/2D/Engine2D.hpp"`.

### Engine 3D (`Engine/3D`)
| Módulo | Conteúdo |
|---|---|
| **Math** | `Vector3`, `Vector4`, `Matrix4x4`, `Quaternion`, `Transform3D` |
| **Geometry** | `Vertex3D` (posição, normal, UV, cor, tangente e bitangente) e `Mesh3D` com `CalculateTangents()`, **LODs** (`AddLOD`, `SelectLOD`, `GenerateAutoLODs`) e primitivas: `CreateCube`, `CreatePlane`, `CreateSphere`, `CreateCylinder`, `CreateCone`, `CreateCapsule`, `CreateTorus`, `CreateDisc`, `CreateCheckerboard` |
| **Camera** | `Camera3D` com órbita por mouse/toque e conversões `ScreenToRay` / `WorldToScreen` |
| **Material** | `Material3D` estilo **PBR**: albedo, metallic, roughness, specular, emissive, AO, IOR, subsurface, mapas (albedo, normal, metallic, roughness, AO, emissive) e tiling/offset de UV. `FogSettings` para névoa por distância |
| **Sky** | `SkyRenderer` / `SkySettings`: espalhamento Rayleigh/Mie, disco solar, estrelas e suporte a nuvens no renderizador geral. O viewport 3D do editor mantém nuvens e cirros desativados; os renderizadores GPU e software exibem o gradiente atmosférico até abaixo do horizonte e usam `groundColor` para a grade |
| **Colisão** | `Collision3D`: testes esfera-esfera, AABB-AABB e esfera-AABB, além de raycasts contra esferas e AABBs |
| **Física** | `PhysicsWorld3D` com passo fixo e subpassos, gravidade, corpos esféricos dinâmicos/estáticos/cinemáticos, plano de chão, superfícies de água com flutuação, densidade, arrasto e correnteza, além de eventos de entrada/saída da água. No Play do editor, nós `MeshInstance3D`/`Node3D` com "Corpo rígido" (inspetor: tipo, massa, atrito, quique) viram corpos — a massa vale como densidade na água (abaixo de 1 flutua, acima de 1 afunda) —, o `Water3D` da cena vira a superfície de água da física e a entrada na água gera splash realista: o impacto levanta a água (frente em expansão + anéis + coroa central) e vira espuma com ruído que se desfaz em manchas (até 8 impactos, na GPU e no software). Ao parar o Play, as posições originais voltam. |
| **Renderers** | Três caminhos de renderização — veja abaixo |

**Renderizadores 3D:**

| Renderer | Onde roda | Destaques |
|---|---|---|
| `GPURenderer3D` | **Usado pelo editor no Android** — OpenGL ES 3.0 | Renderiza em um FBO cuja textura vai direto para o `ImGui::Image` (sem cópia pela CPU a cada frame). Shaders GLSL móveis com sol realista em disco com escurecimento de borda e corona, feixe volumétrico de luz localizado em cone estreito em volta do sol (faixas de luz e sombra + poeira, com teto de brilho para nunca lavar a tela), água com ondas de Gerstner em 6 camadas, sombreamento estilo Tessendorf/Baboud-Décoret adaptado de kentril0/WaterSurfaceRendering (Fresnel completo, reflexo do céu, luz subaquática com absorção por profundidade, SSS), espuma nas cristas e na borda, correnteza, impactos que levantam a água e viram espuma com ruído, e caminho de brilho do sol alongado |
| `GLES3Renderer3D` | OpenGL ES 3.0 (Android ou `SHARP_HAS_GLES3`) | Renderer com suporte a texturas PBR (normal map, cache de texturas), grade do editor (`DrawGrid`) e céu. Sem GLES, compila como stub e `Initialize()` retorna `false` |
| `SoftwareRenderer3D` | CPU (qualquer plataforma; usado na viewport desktop) | Interpolação perspectiva, near-plane clipping, iluminação por material roughness/metallic, fog, ACES, gamma, alpha blending, superfície de água animada com 3 ondas direcionais, espuma nas cristas e na borda e impactos que levantam a água e viram espuma com ruído (mesma fórmula da GPU), `DepthBuffer` e sombras direcionais aproximadas no plano do chão |

As sombras atuais são uma projeção direcional simples em um plano horizontal, não shadow maps; a física 3D também usa corpos esféricos para simulação. AABBs estão disponíveis para consultas de colisão/raycast.

Header agregador: `Engine/3D/Engine3D.hpp`.
Atalho de nomes: `Engine/EngineAliases.hpp` expõe `Sharp::Engine::Framebuffer`, `DepthBuffer`, `SoftwareRenderer2D/3D` e `Camera2D/3D`.

### Interface (`Interface`)

**Splash Screen** (`SplashView`) — logo da engine com fade-in + escala, pulso com brilho e fade-out (≈3 s no total), depois transição para o Hub.

**Project Hub** (`MainView`)
- Cabeçalho com logo, saudação *"Bem-vindo à Sharp Engine"* e botões grandes (pensados para toque).
- Listar, buscar, **ordenar** (Recente / Nome), **favoritar**, criar, importar, **renomear**, abrir, rodar e remover projetos (com opção de apagar do disco).
- Ícone por projeto (`icon.png` na pasta do projeto; usa o logo da engine como padrão).
- Botão **Recarregar** que re-escaneia a pasta `Sharp Projects`.
- Animação de entrada (header, spinner de pontos orbitando, cards em cascata) e layout adaptável para telas compactas.

**Editor** (`EditorView`) — aberto ao escolher um projeto no Hub:
- **Modos de workspace:** 2D, 3D, Scripts, Plugins e Assistente de IA.
- **Layout:** barra superior, Hub esquerdo e direito redimensionáveis, viewport central e barra inferior. As alças de redimensionamento têm área de toque ampliada.
- **Telas móveis:** em telas estreitas a viewport ocupa a largura disponível; árvore de cena e inspetor abrem em painéis sobrepostos pelo menu compacto, que podem ser movidos pelo cabeçalho e redimensionados pelo canto inferior direito. O Hub inferior e as janelas Projeto/Export também podem ser redimensionados; os Hubs flutuantes continuam arrastáveis. O layout desktop com os dois Hubs permanece em telas largas.
- **Painel inicial de cena (estilo Godot):** quando não há cena aberta, oferece *Criar Cena 2D* / *Criar Cena 3D*. Cenas novas ficam **em memória** (`[Em Memória]`) até serem salvas como `Scenes/Cena2D.shcn` ou `Scenes/Cena3D.shcn`.
- **Cena principal:** modal *Selecionar Cena Principal* lista os `.shcn` do projeto; a escolha é salva em `project.sharp` (`mainScene=`).
- **Árvore de cena** com nodes 2D, 3D e cenas 3D aninhadas. `Cena3D` pode ser adicionada a uma cena 2D para compor hierarquias 2.5D; cada `Sky3D` cria `Sun3D` como filho.
- **Inspetor:** transform (posição, rotação, escala), visibilidade, cor, física/colisão. `Sky3D` edita as cores do céu e da grade; `Sun3D` controla o sol de verdade e só pode ser filho de `Sky3D` — elevação e azimute (posição do sol), força da luz, cor do sol, força da sombra, tamanho do disco, brilho e raios solares — e o gizmo/campos de posição, rotação e escala também funcionam nele (a posição e a rotação mudam a direção do sol, a escala muda o tamanho do disco, sempre em acordo com elevação/azimute); `Light3D` é uma luz de poste/lâmpada (ponto ou cone) que ilumina os meshes da cena — força, cor, alcance e ângulo do cone, sem sombra própria — e aparece no viewport como o ícone da lâmpada em 3D (frente e verso), com um cone translúcido mostrando para onde a luz aponta; `Water3D` configura cor rasa e cor profunda (a espuma é branca tingida com a cor rasa, e a água segue as cores escolhidas em qualquer ângulo de vista), dimensões, ondas, correnteza, espuma, densidade e brilho especular solar — largura, comprimento e escala do node mudam o tamanho da água desenhada.
- **Viewport 2D** renderizada pelo `SoftwareRenderer2D` e enviada para uma textura ImGui.
- **Viewport 3D** renderizada pelo `SoftwareRenderer3D` no Desktop e pelo `GPURenderer3D` (FBO) no Android: começa vazia (apenas céu e chão), com luz direcional seguindo o sol do `Sky3D`. Navegação por **joysticks virtuais** com deadzone radial e multitoque (fallback mouse no desktop). A barra de ferramentas (Mover/Rotacionar/Escalar) mostra um **gizmo 3D colorido** sobre o objeto selecionado — X vermelho, Y verde, Z azul: setas para mover, anéis para rotacionar, linhas com quadrado na ponta para escalar — e arrastar um eixo transforma o objeto de verdade. O arraste é medido no mundo (raio do ponteiro x plano do eixo / plano do anel), então a alça acompanha o dedo mesmo no eixo para frente (que aparece encurtado na tela) e o anel gira no eixo e no sentido certos; o painel da barra e o inspetor também têm campos de Posição, Rotação e Escala, e mover um filho respeita a rotação e a escala do pai.
- **Gerenciador de arquivos:** busca e ordenação com pastas primeiro, com tamanho de cada arquivo no cartão; arquivos OBJ/STL/PLY abrem uma prévia 3D renderizada de verdade em fundo escuro com grade, com o modelo enquadrado e apoiado no chão, girar por arrastar, zoom por roda/pinça e botões de girar/recentrar/zoom. A prévia mostra vértices, triângulos, dimensões, tamanho e as cores do .mtl (a cor difusa Kd vai para a cor por vértice; a textura map_Kd é localizada, mas ainda não é amostrada). *Cancelar* fecha a prévia sem alterar nada na cena; *Adicionar a Cena* coloca o modelo na cena 3D atual — ou cria uma cena 3D nova quando não há nenhuma — como um nó "Objeto 3D" (MeshInstance3D) com o nome do arquivo, na escala original e na origem. Cada parte do modelo (objetos/grupos do .obj, ou materiais quando não há grupos) vira um filho do "Objeto 3D" com o nome da parte, e o transform do raiz move o modelo inteiro; um grupo chamado "armature", "bone", "esqueleto" etc. aparece como filho "Esqueleto" (o .obj não tem ossos de verdade — esqueleto animado só virá com loader de FBX/GLTF). Formatos sem loader (.fbx, .gltf, etc.) mostram o motivo e não podem ser adicionados — antes, eles inseriam um cubo no lugar do modelo sem nenhum aviso.
- **Scripts:** editor de texto para arquivos `.sharp` (ex.: `Scripts/Main.sharp`).
- **Plugins:** catálogo de extensões (Tilemap 2D, Material PBR 3D, Áudio procedural, Multiplayer) — interface pronta, instalação ainda simulada.
- **Assistente de IA:** chat dentro do editor — interface pronta, respostas ainda simuladas.
- **Barra inferior:** Gerenciador de arquivos (ícones de pasta, arquivo e **modelo 3D** para `.mesh3d`/`.sharp3d`), Opções (contador de FPS, V-Sync), Console & Logs e Linha do tempo de animação.
- **Menu hambúrguer:** Project Hub, Export Hub, reiniciar editor e sair — com confirmação e lista de arquivos novos/modificados não salvos.
- **Hub de Exportação:** exibe botões Android, Windows e Linux. Os alvos desktop empacotam um player pré-compilado localizado em `assets/players/` junto com `project.sharp`, `Scenes/`, `Scripts/` e `Assets/`, sem executar CMake nem compilador durante a exportação. Linux e Windows ainda dependem da entrega desses players pela CI; o fluxo de APK Android ainda depende do template e da assinatura do APK.
- **Play / Pause / Restart** da cena.

**Renderização da UI:** Dear ImGui desenhado por um renderizador por software próprio (`ImGuiSoftwareRenderer`) no Desktop; no Android usa os backends OpenGL ES 3 + Android do ImGui.
**Fontes e ícones:** DejaVu Sans e ícones gerais embutidos (`Interface/Fonts`,
`Interface/Icons` e `Interface/Assets`); os ícones da árvore de nodes são SVGs
rasterizados em tempo de execução via NanoSVG.

### Funções (`Functions`)
- **`SplashFunctions`** — máquina de estados da splash (`FadeInScaleUp → Pulsing → FadeOutScaleDown → Finished`), com durações configuráveis.
- **`MainFunctions`** — criar/importar/remover/escanear projetos, validação de nome e pasta padrão de projetos.
- **`EditorFunctions`** — carregar/salvar projeto, árvore de cena (adicionar, remover, renomear, duplicar e selecionar nós), criação de cenas 2D/3D em memória, cena principal, estado de play, scripts em disco, navegação de assets, console e arquivos pendentes (não salvos).
- **`EditorTools`** (`Functions/Editor/Tools`) — organizado em `2D/` e `3D/`; contém utilitários de cena 2D e `SceneTools`/`Scene3D` para cenas 3D, céu, sol e nuvens.
- **`SceneNode`** (`EditorProject.hpp`) — nó com transform 2D/3D, visibilidade, cor, textura/mesh, colisão e física (Static/Dynamic/Kinematic, massa, atrito, quique, forma Box/Circle/Capsule), script e configurações de céu.
- **Projetos unificados** (como na Godot): todo projeto suporta 2D e 3D ao mesmo tempo, sem escolha de template.
- Pasta padrão de projetos: `Documents/Sharp Projects`
  - Desktop: `$HOME/Documents/Sharp Projects`
  - Android: `/storage/emulated/0/Documents/Sharp Projects` (fallback `/sdcard/...`)
  - Escaneada automaticamente; a lista fica em `Saves/projects.cfg`.

### Linguagem ShScripts (`.sharp`)

O módulo `ShScripts` oferece um interpretador C++20 independente do editor. Ele inclui variáveis e escopos, expressões, funções com recursão e closures, `if`/`else`, laços `while`/`for`, `return`/`break`/`continue`, strings com escapes, comentários `#`, `//` e `/* ... */`, além de diagnósticos com arquivo/linha/coluna.

```cpp
#include "Engine/Scripting/ShScripts/ShScripts.hpp"

Sharp::Scripting::ShRuntime runtime;
runtime.SetOutput([](const std::string& line) { /* encaminhe ao console */ });
const bool ok = runtime.Run(R"(
    fun factorial(n) {
        if (n <= 1) return 1;
        return n * factorial(n - 1);
    }
    print(factorial(5));
)", "Scripts/Main.sharp");
```

O runtime fornece `print`, `str`, `type`, `assert`, `clock` e funções matemáticas (`abs`, `sqrt`, `floor`, `ceil`, `round`, `pow`, `min`, `max`). A aplicação hospedeira pode expor APIs da engine por `ShRuntime::DefineNative`; objetos `ScriptInstance` também podem ser compartilhados com scripts e receber/consultar membros. O runtime persiste variáveis entre chamadas a `Run`; `Reset()` inicia uma sessão limpa.

`CppTranspiler` e `ExportProject` continuam disponíveis para gerar código C++ sob demanda. O fluxo padrão do Hub não usa esse código: ele copia os dados do jogo e empacota um player pré-compilado; nenhuma chamada a CMake ou compilador é feita durante a exportação. `Engine/Scene/SceneLoader` compartilha o parser `.shcn` entre o exportador e os futuros players. Os pacotes Linux/Windows ficam em ZIP ao lado da pasta do aplicativo. A CI ainda precisa fornecer os binários em `assets/players/`; o APK Android ainda requer o player NativeActivity, inclusão dos assets, alinhamento e assinatura no aparelho.

### Formatos de arquivo

Estrutura criada para cada projeto:

```
MeuJogo/
├── project.sharp     — metadados do projeto
├── scene.sharp       — cena padrão do editor (criada ao abrir o projeto)
├── icon.png          — (opcional) ícone exibido no Project Hub
├── Assets/
├── Scenes/           — cenas .shcn (Cena2D.shcn, Cena3D.shcn, ...)
└── Scripts/          — scripts .sharp (ex.: Main.sharp)
```

**`project.sharp`** — texto `chave=valor`:

```ini
name=MeuJogo
path=/home/user/Documents/Sharp Projects/MeuJogo
templateType=2D + 3D
supports2D=true
supports3D=true
engineVersion=0.1.0-alpha
lastModified=1763218800
description=
mainScene=Scenes/Cena3D.shcn
```

**Cenas (`scene.sharp` / `*.shcn`)** — texto, um bloco por nó (hierarquia pelo `parentId`):

```
# SHARP SCENE FILE
NODE <id> <parentId> <tipo> <nome>
TRANSFORM <px> <py> <pz> <rx> <ry> <rz> <sx> <sy> <sz>
PROPERTIES <visível> <colisão> <rigidBody> <r> <g> <b> <a>
PHYSICS <bodyType> <massa> <atrito> <quique> <forma>
VISUAL <textura|-> <mesh|->
SCRIPT <script|->
SKY ...            (apenas em nós Sky3D)
WATER ...          (cor, ondas, tamanho, cores, correnteza e espuma em nós Water3D)
```

### Plataformas
- **Android** — núcleo em C++ via `NativeActivity` (`AndroidWindow`, biblioteca `sharp_engine`, EGL + OpenGL ES 3) com estados Splash → Hub → Editor. Uma pequena `SharpActivity` em Java mantém tela cheia imersiva, tela sempre ligada, suporte a notch, pede permissões (armazenamento, acesso a todos os arquivos no Android 11+, vibração) e cria a pasta `Documents/Sharp Projects`.
  - Pacote `com.sharpengine.app`, orientação fixa em paisagem e proporção máxima 16:9 (dispositivos mais largos recebem letterboxing), ABIs `arm64-v8a`, `armeabi-v7a`, `x86_64`, `x86`, minSdk 21 / targetSdk 34.
  - `Logo/` e `Saves/` são empacotados como assets do APK.
- **Linux** — janela via X11 (detectada automaticamente pelo CMake); sem X11, roda em modo **headless**. ⚠️ Veja [Problemas Conhecidos](#️-problemas-conhecidos).

---

## 🗂️ Estrutura do Repositório

```
Sharp-Engine/
├── .github/workflows/    — CI: build/testes Desktop e build do APK Android
├── AI/                   — Mini assistente integrado (reservado)
├── Engine/
│   ├── 2D/               — Core, Math, Collision, Physics, Input, Animation, Renderer
│   ├── 3D/               — Math, Geometry, Camera, Physics/Collision, Renderer (Software, GPU/GLES3, Sky, Material)
│   ├── Core/             — Atalho para Framebuffer
│   ├── EngineAliases.hpp — Atalhos de nomes em Sharp::Engine
│   ├── Platform/         — AndroidAssetManager
│   ├── Scene/            — parser compartilhado de cenas .shcn
│   ├── Scripting/        — runtime ShScripts, parser e transpiler
│   └── Vendor/           — stb_image, stb_image_write, NanoSVG
├── Functions/
│   ├── Editor/           — EditorFunctions, EditorProject (SceneNode)
│   │   └── Tools/
│   │       ├── 2D/       — catálogo e fábrica dos nodes 2D
│   │       ├── 3D/       — catálogo e fábrica dos nodes 3D, cena, céu, sol e nuvens
│   │       └── images nodes/ — SVGs usados pelos nodes 2D e 3D
│   ├── Export/           — exportador C++ e criação de arquivos ZIP
│   ├── Main/             — MainFunctions, ProjectData (ProjectInfo)
│   └── Splash/           — SplashFunctions
├── Interface/
│   ├── Assets/           — Ícones SVG (pasta, arquivo, modelo 3D)
│   ├── Editor/           — Editor (EditorView)
│   ├── Fonts/            — Fonte DejaVu Sans embutida
│   ├── Icons/            — Ícones embutidos
│   ├── Main/             — Project Hub (MainView)
│   ├── Renderer/         — ImGuiSoftwareRenderer
│   ├── Splash/           — Splash Screen (SplashView)
│   └── ThirdParty/imgui  — Dear ImGui + backends Android/OpenGL3
├── Logo/                 — logo.png (splash, Hub e assets do APK)
├── Platform/Android/     — Manifest, AndroidWindow, SharpActivity (Java), build.gradle, ícones, keystore
├── Saves/                — projects.cfg (empacotado no APK)
├── examples/             — sandbox2d, project_hub, sharp_engine_app
├── tests/                — Testes 2D, 3D, Hub, Editor, scripts, exportação e shaders
├── CMakeLists.txt        — Build Desktop e Android
└── build.gradle / settings.gradle / gradlew
```

---

## 🛠️ Compilando

### Android (caminho principal)
Requisitos: JDK 17, Android SDK, NDK 25.2.9519653, CMake 3.22.1.

```bash
./gradlew assembleRelease
# APK em Platform/Android/build/outputs/apk/release/
```

O GitHub Actions (`.github/workflows/android.yml`) compila o APK a cada push na `main` (ou manualmente via *workflow_dispatch*) e publica o artefato **SharpEngine-Android-APK**.

> ⚠️ O keystore e as senhas de assinatura estão no repositório apenas para desenvolvimento — troque antes de qualquer distribuição pública.

### Desktop (Linux)
Requisitos: CMake ≥ 3.16, compilador com suporte a C++20. Opcional: `libx11-dev` para janela nativa.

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

---

## 🧪 Testes

```bash
cmake -S . -B build && cmake --build build -j
cd build && ctest --output-on-failure
```

| Teste (ctest) | Executável | Cobre |
|---|---|---|
| `Engine2DTests` | `SharpEngineTests2D` | Math, colisão, física, input, animação, renderização 2D |
| `Engine3DTests` | `SharpEngineTests3D` | Vetores, matrizes, quaternions, mesh, renderer 3D |
| `MainHubTests` | `SharpEngineTestsMain` | Project Hub: criar, importar, remover, buscar, animação de entrada |
| `SplashAndTransitionsTests` | `SharpEngineTestsSplash` | Splash Screen e transição para o Hub |
| `EditorTests` | `SharpEngineTestsEditor` | Editor: abrir/fechar projeto, cenas e nós, modos, barra inferior, arquivos não salvos |
| `EditorMobileTests` | `SharpEngineTestsEditorMobile` | Layout responsivo do editor em retrato e preservação do layout desktop |
| `AllTests` | `SharpEngineTests` | 2D + 3D combinados |
| `ShScriptsTests` | `SharpEngineTestsShScripts` | Lexer, parser, runtime e avaliação de scripts |
| `ExportTests` | `SharpEngineTestsExport` | Parser compartilhado de cenas e saída de exportação |

Os nove testes registrados no CTest rodam no Desktop (não fazem parte do build Android).
O workflow `Desktop Build and Tests` compila todos os alvos e executa o CTest em
pushes para `main`, pull requests e execuções manuais.

Há também um teste opcional de compilação/link dos shaders GPU em Chromium/WebGL 2:

```bash
python -m pip install playwright
python -m playwright install chromium
python tests/test_gpu_shaders.py
```

Esse teste não faz parte do CTest nem dos workflows atuais.

---

## ⚠️ Problemas Conhecidos

- Plugins e Assistente de IA no editor ainda são apenas interface (sem lógica real).
- **Exportação:** o exportador empacota players Linux/Windows pré-compilados, que precisam estar disponíveis em `assets/players/` (ou no diretório configurado para players). A exportação Android ainda depende de um `player-template.apk` e da assinatura local do APK.

---

## 🛠️ Stack Técnica

| Componente | Tecnologia |
|---|---|
| Linguagem | C++20 (+ Java mínimo no Android) |
| Build | CMake + Gradle (Android) |
| UI do Editor | Dear ImGui |
| Renderização | OpenGL ES 3.0 (viewport 3D, Android); software renderer próprio (2D, UI no Desktop, fallback 3D) |
| Imagens | stb_image / stb_image_write |
| Plataformas | Android (NDK), Linux (X11/headless), Windows (planejado) |
| CI | GitHub Actions (APK Android) |
| Scripting | Interpretador C++20 para `.sharp` (ShScripts), com geração de bridge C++ |
| IA integrada | Interface do assistente (integração futura) |

---

## 🗺️ Roadmap

- [x] Janela nativa em C++ com Dear ImGui (Linux X11 + Android)
- [x] Platform Layer básico (Linux + Android NDK)
- [x] Renderização 2D por software, câmera, texturas e sprites
- [x] Física e colisão 2D
- [x] Base 3D (matemática, mesh com LODs e tangentes, câmera, renderer com depth buffer)
- [x] Céu atmosférico procedural (sol, nuvens Cumulus orgânicas, estrelas)
- [x] Renderer 3D por GPU (OpenGL ES 3) com materiais PBR
- [x] Splash Screen e Project Hub (busca, ordenação, favoritos, renomear)
- [x] Editor com árvore de cena, inspetor, viewport 2D/3D, console e gerenciador de arquivos
- [x] Criação de cenas 2D/3D (`.shcn`) e seleção de cena principal
- [x] Projetos unificados 2D + 3D em `Documents/Sharp Projects`
- [x] Sistema de saves de projetos
- [x] Runtime ShScripts com parser, avaliador, funções e bindings nativos extensíveis
- [x] Geração C++ intermediária para scripts ShScripts e cenas `.shcn`
- [x] Build Android automatizado (CI)
- [x] Layout responsivo do editor para retrato e telas estreitas
- [x] Colisão e física 3D básica com passo fixo
- [x] Água 3D realista para mobile: ondas, correnteza, espuma, Fresnel e ondulações de interação
- [x] Flutuação 3D, arrasto hidrodinâmico e eventos de entrada/saída da água
- [x] Sol 3D com disco realista, corona, brilho atmosférico e raios solares procedurais
- [x] Sombras direcionais aproximadas nos renderizadores GPU e software
- [ ] Suporte a Windows (Win32)
- [ ] Renderização acelerada por GPU (OpenGL/Vulkan) no Desktop
- [ ] Integrar execução e bindings de cena do ShScripts ao editor
- [x] Parser `.shcn` compartilhado e empacotamento desktop a partir de players pré-compilados
- [ ] Geração dos players Android/Linux/Windows e exportação APK assinado
- [ ] Renderização completa de cenas, assets e bindings ShScripts no runtime exportado
- [ ] Build e empacotamento de projetos exportados para Android/APK e Windows
- [ ] Mini assistente integrado (versão básica)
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

**Alpha (`0.1.0-alpha`)** — engine 2D e base 3D, editor com cenas 2D/3D, runtime ShScripts e builds Desktop e Android cobertos por workflows de CI. O editor usa renderização 3D por software no Desktop e por GPU no Android. O suporte a Windows, a integração de scripts à execução de cenas e o fluxo completo de exportação ainda estão em desenvolvimento; veja o [roadmap](#️-roadmap).

A Sharp Engine substitui o projeto anterior **ZHE Engine** (Zone Hero Engine), com escopo expandido para múltiplas plataformas e qualquer tipo de jogo.
