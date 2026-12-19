// Plugin de exemplo da Sharp Engine (C++).
// Compile como biblioteca compartilhada arm64-v8a e empacote com plugin.json.
struct SharpPluginInfo {
    const char* name;
    const char* version;
    const char* const* nodes;
    int nodeCount;
};

namespace {
const char* kNodes[] = {"ExemploNode"};
const SharpPluginInfo kInfo{"Plugin Exemplo", "0.1.0", kNodes, 1};
} // namespace

extern "C" const SharpPluginInfo* sharp_plugin_register() {
    return &kInfo;
}
