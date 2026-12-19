# Plugin Exemplo (C++)

Um plugin da Sharp Engine é um pacote `.zip` com:

- `plugin.json` — id, name, version, category, description, library, nodes
- `lib<id>.so` — biblioteca C++ **arm64-v8a** exportando `sharp_plugin_register`

## Compilar a .so (Android arm64-v8a)

Com o NDK instalado:

```sh
$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android24-clang++ \
  -std=c++20 -O2 -fPIC -shared plugin.cpp -o libplugin-exemplo.so
```

## Empacotar e publicar

```sh
zip plugin-exemplo.zip plugin.json libplugin-exemplo.so
```

Hospede o `.zip` (ex.: release no GitHub) e adicione a entrada no
`plugins.json` do site da Sharp com `downloadUrl` apontando para o zip.
A Engine baixa, extrai para `<projeto>/plugins/plugin-exemplo/`, carrega
com `dlopen` e chama `sharp_plugin_register`.

A `.so` precisa ser da mesma arquitetura (arm64-v8a) e exportar o símbolo
`sharp_plugin_register` com a ABI de `plugin.cpp`.
