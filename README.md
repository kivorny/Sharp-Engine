# ⚡ Sharp Engine

> *Precisão. Velocidade. Simplicidade.*

Engine de jogos proprietária desenvolvida em **C++**, voltada para **Desktop e Android**. Projetada para ser a engine mais simples e organizada do mercado — eliminando a desorientação que devs enfrentam na Unreal, Unity e até na Godot.

---

## 🧠 Proposta Central

A maioria das engines tem tudo que você precisa — mas você passa mais tempo **procurando** do que **criando**. A curva de aprendizado não é sobre dificuldade técnica: é sobre desorientação.

A Sharp Engine resolve isso com um **mini assistente integrado** que abre exatamente o que você precisa, explica cada parâmetro e pode configurar por você — sem precisar vasculhar menus ou ler documentação.

> *"Quero adicionar gravidade no meu personagem"*
> → Assistente abre o componente certo, mostra os parâmetros e explica cada um

---

## 🗂️ Estrutura do Repositório

```
Sharp-Engine/
├── AI/           — Mini assistente integrado da engine
├── Engine/       — Núcleo da engine (core, renderização, física)
├── Export/       — Exportação para plataformas (Android, Desktop)
├── Functions/    — Funções utilitárias e sistemas da engine
├── Interface/    — UI do editor (Dear ImGui)
├── Saves/        — Sistema de saves de projetos
└── README.md
```

---

## ✨ Diferenciais

### 🤖 Mini Assistente Integrado
O maior diferencial da Sharp Engine. Um assistente de IA dentro do editor que:
- Navega pelo editor por você — sem precisar saber onde está cada coisa
- Explica parâmetros e configurações em tempo real
- Pode implementar o que você descreve diretamente
- Roda localmente (integração futura com o **LLPT**, modelo de linguagem treinado especificamente para desenvolvimento de jogos)

### 🧩 Simplicidade como arquitetura
Tudo na Sharp Engine é projetado para não bagunçar — organização clara de pastas, hierarquia de cenas intuitiva e UI sem excesso de opções expostas.

### 🌐 Multiplataforma com um único código
C++ puro com um **Platform Layer** mínimo — você escreve uma vez e compila para todas as plataformas suportadas sem reescrever nem adaptar lógica.

```
Sharp Engine (C++)
├── Core         — lógica da engine (compartilhado)
├── Renderer     — gráficos OpenGL/Vulkan (compartilhado)
├── Interface    — UI do editor com Dear ImGui (compartilhado)
└── Platform Layer — única parte que muda por plataforma
    ├── Windows  → Win32 API
    ├── Linux    → X11/Wayland
    └── Android  → NDK
```

Adicionar uma feature → funciona em Desktop e Android automaticamente.
Corrigir um bug → corrigido em todas as plataformas de uma vez.

---

## 🛠️ Stack Técnica

| Componente | Tecnologia |
|---|---|
| Linguagem base | C++ |
| Scripting | Linguagem própria (em desenvolvimento) |
| UI do Editor | Dear ImGui |
| Renderização | OpenGL / Vulkan |
| Plataformas | Desktop (Windows, Linux) + Android |
| IA integrada | Mini assistente (integração futura com LLPT) |

---

## 📱 Por que C++ para Android?

Nenhum Kotlin, nenhum Java, nenhum XML no núcleo da engine. O C++ compila direto via **Android NDK**, e apenas o Platform Layer tem código específico por plataforma. O resultado:

- Sem sincronizar Kotlin com C++
- Sem JNI bridge
- Sem trocar arquivos entre plataformas
- Performance nativa em Android igual ao Desktop

É exatamente o modelo que a **Unreal Engine** usa internamente.

---

## 👥 Equipe de Desenvolvimento

A Sharp Engine é desenvolvida com suporte de **195 agentes de IA especializados**:

| Agente | Papel |
|---|---|
| **15 Jules** | Execução autônoma de tarefas |
| **20 Claudes** | Arquitetura, lógica, documentação |
| **20 ChatGPTs** | Geração de código, brainstorming |
| **20 DeepSeeks** | Código pesado, algoritmos complexos |
| **20 Lovables** | UI e frontend do editor |
| **20 Geminis** | Pesquisa e referências técnicas |
| **20 Groks** | Ideias e abordagens fora do padrão |
| **20 Qwens** | Otimização e suporte multilíngue |
| **20 Kimis** | Contexto longo, documentação extensa |
| **20 Freebuffs** | Coringa — suporte geral |

> Coordenados por um desenvolvedor solo como **CEO e diretor técnico**.

---

## 🗺️ Roadmap

- [ ] Janela nativa em C++ com Dear ImGui
- [ ] Platform Layer básico (Windows + Android NDK)
- [ ] Pipeline de renderização inicial (OpenGL)
- [ ] Sistema de cenas e hierarquia de objetos
- [ ] Mini assistente integrado (versão básica)
- [ ] Sistema de saves de projetos
- [ ] Exportação para Android
- [ ] Linguagem de scripting própria
- [ ] Integração com LLPT (assistente local treinado para a engine)
- [ ] Versão pública da engine (planejado para o futuro)

---

## 🔗 Projetos que usam a Sharp Engine

- **Zone Hero** — jogo de ação 3D single-player para Android, primeiro título desenvolvido sobre a Sharp Engine

---

## 📌 Status

**Em desenvolvimento inicial** — estrutura de pastas criada, arquitetura definida.

A Sharp Engine substitui o projeto anterior **ZHE Engine** (Zone Hero Engine), com escopo expandido para múltiplas plataformas e suporte a qualquer tipo de jogo.

---

*README gerado a partir das notas de desenvolvimento do projeto (novembro de 2026).*
