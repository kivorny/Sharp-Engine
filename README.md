<p align="center">
  <img src="Logo/logo.png" alt="Sharp Engine" width="180">
</p>

<h1 align="center">Sharp Engine</h1>

<p align="center"><em>Precisão. Velocidade. Simplicidade.</em></p>

<p align="center">
  <a href="https://kivorny.github.io/sharpengine/">Site oficial</a> ·
  <a href="LICENSE.md">Licença</a> ·
  <a href="CONTRIBUTING.md">Contribuir</a>
</p>

A **Sharp Engine** é uma engine de jogos **2D e 3D** da **Kivorny**, feita em
**C++20**, **Android-first** e pensada para criar o jogo inteiro no celular:
criar o projeto, montar as cenas, escrever os scripts, testar e exportar o
APK — tudo dentro da própria Engine, sem PC e sem ferramentas externas.

A proposta é direta: **leveza, facilidade e Simplicidade em tudo**, sem
abrir mão de recursos de verdade. Nada de editor complicado: o que você
precisa está na tela, e o que não precisa não atrapalha.

> **Status:** em desenvolvimento (`0.1.0-alpha`), código-fonte público.
> Ainda não há lançamento estável: espere mudanças e quebras entre versões.
>
> *English summary: Sharp Engine is a 2D/3D game engine in C++20,
> Android-first, built to create the whole game on the phone — scenes,
> scripts, testing and APK export inside the Engine itself, no PC needed.
> Alpha software; expect breaking changes.*

## O que ela já faz

- **Editor completo no celular**, em paisagem 16:9, com projetos **2D + 3D
  juntos** — sem templates: todo projeto já nasce dos dois jeitos.
- **Scripts `.shscripts`** conectados aos nodes, controlando o node e todos
  os descendentes dele, no Play e no jogo exportado.
- **Exportar APK direto no aparelho**, só com a Engine instalada: sem PC,
  sem Termux e sem ferramentas externas.
- **Água 3D que reage**: cor por profundidade, espuma, reflexo, flutuação
  e, no impacto, coroa de splash e gotas 3D conforme a queda e o peso.
- **World Streaming** por visibilidade (opcional): só fica ativo o que a
  câmera vê ou está perto; o resto dorme sem perder estado.
- **Animação com keyframes** no 2D e no 3D, rodando também no APK
  exportado.
- **Colisão pela forma real** do modelo, triângulo por triângulo, com
  anti-túnel para quedas rápidas.
- **Plugins em C++**: pacotes `.zip` com biblioteca nativa arm64 que a
  Engine carrega de verdade (veja `examples/plugin-exemplo/`).

Algumas áreas ainda são experimentais e mudam rápido — é um alpha.

## Baixar e usar

O caminho mais fácil é o [site oficial](https://kivorny.github.io/sharpengine/),
que tem a página de download da Engine. Como ainda é alpha, pode não haver
uma versão estável publicada: nesse caso, compile você mesmo pelo passo a
passo abaixo.

Requisitos para rodar: **Android 7 ou mais novo, arm64-v8a e OpenGL ES 3**.
Para projetos 3D maiores, 4 GB de RAM ou mais é o recomendado.

## Compilar

Para compilar: JDK 17, Android SDK/NDK 25 e CMake 3.22 (o workflow
`.github/workflows/android.yml` mostra o passo a passo usado no CI,
incluindo a geração do template do player antes do APK do editor).

```sh
./gradlew assembleRelease
```

Sem nenhuma chave configurada, o APK sai assinado com a chave de debug
local — bom para testar, mas não é o caminho oficial de atualização.
Builds oficiais definem `SHARP_KEYSTORE_PATH`, `SHARP_KEYSTORE_PASSWORD`,
`SHARP_KEY_ALIAS` e `SHARP_KEY_PASSWORD` no ambiente. **Nenhuma chave de
assinatura vive neste repositório.**

Jogos exportados pela Engine são assinados com uma chave gerada no
aparelho, por projeto, salva como `sharp-signing.key` na pasta do projeto
(fora do APK). Faça backup desse arquivo: sem ele, uma nova exportação
usa outra chave e o Android não aceita atualizar o jogo já instalado.

Para desenvolver no desktop (testes):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

## Identidade

Tudo preto. Um grande **S** contornado funciona como a única janela da logo:
dentro dele aparece uma **pantera prateada facetada**, com o **olho azul**.
Essa identidade — preto, prata e azul — é a mesma da tela principal, dos hubs
e do editor.

A abertura da Engine segue a mesma ideia: em tela preta, as facetas da logo
se montam até formar o S com a pantera, com um brilho azul, e o nome
**SHARP ENGINE** aparece em prata e azul.

## Como a Engine funciona

- **Landscape 16:9:** a Engine é um aplicativo em modo paisagem, do início ao
  editor.
- **Um projeto, 2D + 3D juntos:** não existem templates de projeto. Todo
  projeto já nasce 2D + 3D, e você usa os dois no mesmo editor.
- **Sem poluir a galeria:** ao criar um projeto, a Engine cria
  automaticamente o arquivo `.nomedia` na pasta dele, para as imagens do
  projeto não aparecerem na galeria do celular. Projetos antigos também
  ganham o arquivo ao serem abertos.

### Arquivos do projeto

| Arquivo/pasta | O que é |
| --- | --- |
| `project.sharp` | Arquivo do projeto (nome, pacote, versão, permissões e opções do jogo) |
| `Scenes/*.shcn` | Cenas do jogo |
| `Scripts/*.shscripts` | Scripts em **ShScripts**, a linguagem da Engine |
| `Assets/` | Recursos do jogo (modelos, imagens e outros arquivos) |
| `icon.png` | Ícone do jogo, escolhido na criação do projeto |

## Tela principal e hubs

- **Tela principal** na identidade preto/prata/azul, com busca e engrenagem de
  configurações ao lado.
- **Criar Projeto:** nome do projeto e envio da logo do jogo direto da
  galeria do celular. Sem escolha de template — todo projeto é 2D + 3D.
- **Excluir:** você escolhe entre só tirar o projeto da lista ou excluir tudo
  do disco. A opção segura já vem selecionada.
- **Configurações:** tamanho da interface ajustável (de 0,70x a 1,50x, vale
  para a Engine inteira), manutenção e informações sobre a Engine.
- Os hubs ficam travados no centro da tela e foram feitos para o toque.

## Editor

O editor mantém o layout simples de sempre, com as cores da nova identidade
e painéis, hubs e linhas bem visíveis — dá para mexer de noite sem forçar a
vista:

- **Árvore de cena** com ícones por tipo de node, em tamanho confortável para
  o dedo.
- **Viewport 2D e 3D** no mesmo projeto, com ferramentas de transformação
  (mover, girar e escala) e gizmos coloridos por eixo: X vermelho, Y verde e
  Z azul.
- **Inspetor** que só ativa quando um node é selecionado. Ao abrir ou criar
  um projeto, nada vem selecionado.
- **Painel inferior** com **Arquivos**, **Console** e **Animação**.
- **Gerenciador de arquivos do projeto** com busca, caminho navegável,
  alternância entre grade e lista e atalhos para Raiz, Assets, Scenes e
  Scripts.
- **Play** para testar o jogo dentro do editor, com joysticks de teste. Os
  joysticks são só do teste no editor: **não vão no jogo exportado**.
- **Gizmo sem lag:** arrastar as setas de posição, rotação e escala move o
  objeto junto com o dedo, no mesmo frame, sem fantasma um passo atrás.
- **Script direto no node:** nas opções do node tem o botão **Adicionar
  script**, que cria o arquivo em `Scripts/`, conecta no node e já abre na
  aba Scripts. Node com script conectado mostra um **símbolo de script** ao
  lado do nome na árvore; se já tiver script, o botão vira **Abrir script**.

### Scripts controlam a hierarquia

O script conectado a um node controla **ele e todos os descendentes dele**:
filhos, filhos dos filhos e assim por diante. Um script no **Cena3D/Scene3D**
controla todos os nodes abaixo dele. Não há acesso para cima (pai): cada
script manda só na sua subárvore. Os scripts rodam ao entrar no Play e no
jogo exportado; ao parar o Play no editor, as transformações voltam como
estavam.

```shscripts
eu.definirPosicao(0, 2, 0)               // o próprio node
var braco = filho("Braco")               // filho direto
var mao = descendente("Braco/Mao")       // caminho de filhos
var pe = descendente("Pe")               // busca recursiva
mao.mover(0, 0.5, 0)
print(mao.posicao()[1], mao.nome())
pe.esconder()
var todos = descendentes()               // todos abaixo de eu
for (var i = 0; i < len(todos); i = i + 1) { todos[i].mostrar(); }

fun atualizar(delta) {                   // roda todo frame
    descendente("Mao").girar(0, 90 * delta, 0)
}
```

Métodos de cada node: `nome()`, `tipo()`, `posicao()` /
`definirPosicao(x, y, z)` / `mover(dx, dy, dz)`, `rotacao()` /
`definirRotacao(x, y, z)` / `girar(dx, dy, dz)`, `escala()` /
`definirEscala(x, y, z)`, `visivel()` / `definirVisivel(v)` / `mostrar()` /
`esconder()`, `cor()` / `definirCor(r, g, b)`, `filho(nome)`,
`descendente(nome ou caminho)`, `filhos()` e `descendentes()`. Também há
aliases em inglês (`child`, `descendant`, `setPosition`, `update` etc.).

### Nodes

Entre os nodes disponíveis estão:

- **Cena2D / Cena3D** e **Node2D / Node3D** para organizar a cena. No editor,
  os nodes aparecem de verdade no viewport: o Node3D mostra os eixos X/Y/Z e
  a Camera3D mostra o corpo e o cone de visão. Esses marcadores são só do
  editor e não aparecem no jogo.
- **Camera2D / Camera3D** — a câmera do jogo. No jogo exportado, a visão
  parte da Camera3D da cena.
- **Objeto 3D** — modelos importados (veja abaixo).
- **Water3D** — água 3D realista e leve: cor por profundidade (turquesa no
  raso, azul no fundo), espuma na margem e nas cristas, cáusticas no raso,
  brilho do sol e **reflexo dos objetos** tremendo com as ondas. No impacto
  sobem **gotas, uma coroa de splash e o jato central de rebote**, com
  altura e quantidade conforme a altura da queda e o peso do corpo. Objetos
  geram ondulações e flutuam ou afundam conforme a massa. A água foi
  otimizada para o celular: adicionar água na cena não derruba a fluidez.
- **Sun** — o sol da cena, quente, com halo largo, núcleo brilhante e um
  feixe de luz volumétrico localizado, como a luz entrando por uma
  abertura: parte iluminada e parte em sombra bem separadas, sem clarear a
  tela inteira.
- **Sky3D** — céu atmosférico com sol, disco solar, feixe de luz e
  estrelas, configurável no inspetor. **Sem nuvens:** custo baixo e estável
  no celular.
- **Iluminação** — sol quente, preenchimento frio do lado oposto, contorno
  de luz (rim) quente e frio, neblina de altura que brilha olhando para o
  sol e sombras suaves e estáveis, sem quadrados e sem cintilar.
- **Light3D** — luz pontual ou spot (até 8 luzes), visível no editor com
  lâmpada e cone de direção. Ainda sem sombras.
- **Animação** — node de animação disponível **tanto no 2D quanto no 3D**,
  com duração, loop e autoplay configuráveis no inspetor, ícone próprio e
  **keyframes de verdade**. A animação roda no Play e **no APK exportado**:
  ao abrir o jogo, ela toca sozinha, respeitando o loop.

### Importar modelos 3D

Ao importar um modelo, ele entra na cena selecionada — e se ainda não houver
cena, a Engine cria uma. O modelo começa como um node **Objeto 3D**, e suas
partes viram nodes filhos dele; se o modelo tiver esqueleto, ele aparece ali
também. Cancelar fecha a prévia sem mudar nada.

### Física e colisão

A colisão 3D segue a **forma real** das coisas, sem caixa invisível por cima
do personagem:

- Objetos estáticos colidem **triângulo por triângulo** do modelo: rampa
  desliza, parede para, plataforma segura — e fora da plataforma, cai.
- O personagem dinâmico colide pelo **contorno do corpo** (pés, cabeça,
  braços), amostrado da superfície do modelo.
- Queda rápida não atravessa plataforma fina (anti-túnel), e a física foi
  otimizada para a cena rodar leve no Play e no APK.

### Painel de Animação

O painel de Animação, na parte inferior do editor, é a timeline do node de
Animação:

- Com um **node de Animação selecionado**, ele mostra os controles de
  play/pause/stop, o tempo, a régua da timeline com playhead arrastável e as
  trilhas de Posição, Rotação e Escala. A duração e o loop vêm do próprio
  node. O painel fica no último node de Animação selecionado até outro ser
  escolhido.
- **Sem node de Animação selecionado**, a timeline some do painel e aparece
  uma mensagem pedindo para selecionar um node de Animação.
- **Keyframes reais:** o botão **+ Keyframe** grava posição, rotação e
  escala do objeto animado no tempo do playhead; tocar num keyframe pula
  para ele, dá para excluir, e a interpolação é linear. O node de Animação
  anima o pai dele — ou ele mesmo, se o pai for a cena.

## Hub do Projeto

No menu do editor, o hub **Projeto** reúne a identidade e as opções do jogo,
em três abas:

- **Geral** — nome do app, nome do pacote, versão e código de versão.
- **Permissões** — as permissões Android do jogo (31 opções). O jogo
  exportado só pede as permissões que você marcar aqui; se não marcar
  nenhuma, ele não pede nenhuma.
- **Opções do jogo** — opções que o seu jogo pode usar. A primeira é o
  **World Streaming**, que vem **desligado por padrão**: desligado, tudo fica
  ativo; ligado, no Play e no jogo exportado só fica ativo o que está no
  campo de visão da câmera ou perto dela — o resto dorme (sem desenhar, sem
  física e com o script pausado) e acorda sem perder estado. O toggle
  **Ver World Streaming no Play** mostra um minimapa de cima com o cone de
  visão da câmera e o que está ativo ou dormindo; ele só aparece no Play do
  editor, nunca no APK exportado. Editando, tudo continua visível.

Tudo isso fica salvo no `project.sharp`.

## Exportar o jogo

O hub **Export** segue o fluxo: escolher a plataforma, escolher o formato,
acompanhar o progresso com o terminal interno e salvar o arquivo onde
quiser no celular.

### Android (APK) — direto no celular

A exportação para Android funciona **só com a Engine instalada**: sem
Termux, sem PC e sem nenhuma ferramenta externa. A Engine monta o APK do
seu jogo por dentro, já com o ícone do projeto, o nome, o pacote e as
permissões que você configurou. É só instalar e jogar: o jogo abre direto na
sua cena, sem tela do editor, sem grade, sem marcadores e sem joysticks.

- Formato atual no celular: **APK** (Android 7 ou mais novo).
- **AAB ainda não é gerado dentro da Engine.** Por enquanto, exporte em APK;
  a própria Engine avisa isso se você tentar o AAB.

### Transpilação para C++

A Sharp Engine também pega as **cenas e os scripts `.shscripts` e transforma
em C++** (`GeneratedProject.cpp`), para compilar o jogo como código nativo
nos builds de desktop/CI. É o caminho que mantém a Sharp diferente: no
celular, o APK sai direto da Engine; no desktop/CI, o jogo vira código C++
de verdade.

## Plugins

Plugins da Sharp são **código C++ de verdade**, não HTML/JSON: um pacote
`.zip` com `plugin.json` e a biblioteca nativa `lib<id>.so` (arm64-v8a)
exportando `sharp_plugin_register`. A Engine baixa, extrai para a pasta do
projeto e carrega a biblioteca com `dlopen`. O catálogo no site só aponta
para o pacote. Veja o exemplo em `examples/plugin-exemplo/`.

## Planos

Itens decididos, mas **ainda não lançados**:

- **AAB** gerado dentro da Engine.
- Plugin de joystick para quem quiser controles prontos no jogo exportado.
- Suporte a Windows.

## Tecnologia

- **C++20** como linguagem principal, com núcleo Rust para computação
  paralela.
- **Android** como plataforma principal (arm64-v8a, OpenGL ES 3), com builds
  de desktop/Linux usados no desenvolvimento e nos testes.
- Renderização por software e por GPU, física e colisão 2D/3D (triângulo
  por triângulo e pelo contorno do personagem), materiais, iluminação e
  sombras suaves — tudo com teto de custo pensado para o celular.
- **ShScripts**, linguagem de scripts própria da Engine (arquivos
  `.shscripts`).

## Estrutura do repositório

```text
Engine/       Núcleo 2D/3D, cenas, scripting e Rust Core
Functions/    Projetos, ferramentas do editor e exportação
Interface/    Tela principal, hubs e editor
Platform/     Integração Android
Logo/         Identidade visual (logo e ícones)
examples/     Exemplos e sandboxes
tests/        Testes
.github/      Workflows de build (Android e desktop) e templates
LICENSE.md    Licença Sharp Engine 1.0
CONTRIBUTING.md  Como contribuir
```

## Licença

A Sharp Engine usa a [Licença Sharp Engine](LICENSE.md), licença própria
da Kivorny: uso livre, pessoal e comercial, sem royalty — você pode
criar e vender seus jogos e plugins, e o código deles continua seu.
Distribuir a Engine ou uma versão modificada dela exige crédito
("Sharp Engine — Kivorny") e o código das modificações aberto sob a
mesma licença. Componentes de terceiros mantêm as licenças deles — veja
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Contribuir

Bug, ideia, teste no celular, documentação, tradução, plugin ou código:
tudo ajuda. Veja [CONTRIBUTING.md](CONTRIBUTING.md) para os jeitos de
contribuir, como abrir issue e as regras da casa. Convivência:
[CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md). Falha de segurança:
[SECURITY.md](SECURITY.md). Créditos de terceiros:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

---

**Sharp Engine** é um projeto da **Kivorny** — *Precisão. Velocidade.
Simplicidade.*
