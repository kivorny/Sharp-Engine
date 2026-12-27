# Contribuindo com a Sharp Engine

Obrigado pelo interesse! A Sharp Engine é uma engine de jogos 2D e 3D da
**Kivorny**, em C++20, Android-first e feita para criar o jogo inteiro no
celular. Ela está em alpha (`0.1.0-alpha`): muda rápido, quebra às vezes,
e toda ajuda conta.

Ao contribuir, você concorda que a sua contribuição entra sob a
[Licença Sharp Engine](LICENSE.md) e declara que tem o direito de
contribuir com aquele material. O código de terceiros continua sob a
licença dele — veja [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Jeitos de contribuir

Não precisa ser programador experiente. Vale muito:

- **Código** — correção de bug, recurso novo, performance.
- **Reportar bug** — com os passos para reproduzir (abaixo).
- **Testar no celular** — instalar a Engine, usar de verdade e contar o
  que travou, ficou lento ou confuso. Diga o modelo do aparelho.
- **Documentação** — corrigir, completar e deixar mais claro.
- **Tradução** — a interface é em pt-BR; traduções são bem-vindas.
- **Plugin** — extensão para a Engine, no seu próprio repositório ou
  proposta aqui.
- **Exemplo ou jogo** — projeto pequeno mostrando um recurso; ajuda quem
  está começando e mostra onde a Engine tropeça.

## Reportando um problema

Abra uma issue usando o template de bug e conte:

- o que você fez, passo a passo;
- o que você esperava que acontecesse;
- o que aconteceu de verdade;
- modelo do celular e versão do Android;
- versão da Sharp Engine;
- print ou vídeo, se der — ajuda mais que mil palavras.

Problema de segurança não vai em issue pública: veja
[SECURITY.md](SECURITY.md).

## Sugerindo uma ideia

Use o template de ideia: qual problema ela resolve, como você imagina que
funcionaria no celular, e se já viu algo parecido em outra engine. Ideia
boa aqui é a que mantém a Engine **simples e leve** — recurso que complica
o editor ou pesa no aparelho precisa de um motivo muito bom.

## Enviando código (pull request)

1. Faça um **fork** do repositório.
2. Crie uma **branch** a partir da `main`, com nome curto do assunto.
3. Faça a mudança: **um PR por assunto**, focado em uma coisa só.
4. Teste: rode os testes de desktop quando mexer em lógica
   (`cmake -S . -B build && cmake --build build && ctest --test-dir build`)
   e, se der, teste no celular.
5. Abra o PR para a `main` usando o template: o que mudou, por que, e
   como você testou (aparelho, emulador ou teste automatizado).

PR pequeno e focado é revisado rápido. PR gigante misturando dez assuntos
demora e pode ser pedido para dividir.

## Regras da casa

- **C++20** no núcleo; siga o estilo do código ao redor da sua mudança.
- **Texto da interface em pt-BR.**
- **Simplicidade é pilar:** o editor continua simples, landscape, feito
  para o toque. Nada de tela nova sem necessidade.
- **Performance mobile:** a Engine roda em celular comum. Cuidado com
  custo por frame e por pixel, alocação em loop quente e trabalho sem
  teto. Se a sua mudança pode pesar, meça e conte no PR.
- **Nada de segredo no commit:** chave de assinatura, keystore, senha,
  token e dado pessoal nunca entram no repositório. Confira o diff antes
  de enviar; o `.gitignore` bloqueia os nomes conhecidos, mas não todos.
- **Não copie código de outra engine** nem de projeto sem licença
  compatível. Técnica e ideia podem inspirar; código copiado, não. Se
  trouxer componente de terceiros, ele precisa de licença clara e entra
  em [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- Mudança de comportamento visível pede descrição clara no PR: antes era
  assim, agora é assim.

## Convivência

Trate todo mundo com respeito, inclusive quem está começando. As regras
curtas estão em [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).

---

**Sharp Engine** é um projeto da **Kivorny** — *Precisão. Velocidade.
Simplicidade.*
