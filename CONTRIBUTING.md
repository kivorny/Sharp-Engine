# Contribuindo com a Sharp Engine

Obrigado pelo interesse! A Sharp Engine está em alpha (`0.1.0-alpha`) e é
Android-first: o editor roda no celular, em landscape, e a simplicidade
da interface é um pilar do projeto — mudanças que complicam o editor
precisam de um motivo muito bom.

## Antes de abrir um PR

- Um PR por vez, focado em uma coisa só, para a branch `main`.
- Descreva o que mudou e como você testou (celular, emulador ou teste
  automatizado). Diga o modelo do aparelho se testou no Android.
- Rode os testes de desktop quando mexer em lógica:
  `cmake -S . -B build && cmake --build build && ctest --test-dir build`
- Texto da interface em pt-BR.
- Nunca commite chaves de assinatura, keystores, senhas ou tokens — o
  `.gitignore` já bloqueia os nomes conhecidos, mas confira o diff.

## Reportando problema

Abra uma issue com: o que você fez, o que esperava, o que aconteceu,
modelo do celular e versão do Android. Print ou vídeo ajuda muito.
