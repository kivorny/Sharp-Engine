#pragma once
#include <cstdint>
#include <string>
#include <vector>

// ABI C dos plugins da Sharp Engine. Um plugin e um .so (arm64-v8a no
// Android) que exporta sharp_plugin_register() retornando esta struct.
struct SharpPluginInfo {
    const char* name;
    const char* version;
    const char* const* nodes; // nomes dos nodes que o plugin adiciona
    int nodeCount;
};
extern "C" using SharpPluginRegisterFn = const SharpPluginInfo* (*)();

namespace Sharp::Plugins {

struct InstalledPlugin {
    std::string id;
    std::string name;
    std::string version;
    std::string category;
    std::string description;
    std::string library; // ex: libmeu-plugin.so
    std::vector<std::string> nodes;
    std::string dir;     // <projeto>/plugins/<id>
    bool enabled = true;
    bool loaded = false;
    std::string loadError;
};

// Extrai o .zip do plugin para <projectPath>/plugins/<id>/.
// O zip contem plugin.json + a .so. Retorna "" em sucesso, erro caso contrario.
std::string InstallFromZip(const std::string& projectPath,
                           const std::vector<uint8_t>& zipBytes,
                           std::string& outId);

// Lista plugins instalados em <projectPath>/plugins/ (le plugin.json de cada um).
std::vector<InstalledPlugin> ScanInstalled(const std::string& projectPath);

// dlopen + sharp_plugin_register. Preenche nodes/name/version reais da .so.
bool Load(InstalledPlugin& plugin);
void Unload(const std::string& id);
bool IsLoaded(const std::string& id);
void SetEnabled(const InstalledPlugin& plugin, bool enabled);

} // namespace Sharp::Plugins
