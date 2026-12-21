#include "Functions/Plugins/PluginManager.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <zlib.h>
#if defined(__linux__) || defined(__ANDROID__)
#include <dlfcn.h>
#endif

namespace fs = std::filesystem;
namespace Sharp::Plugins {
namespace {

std::map<std::string, void*> g_Handles;
std::mutex g_Mutex;

std::string JsonField(const std::string& json, const char* key) {
    std::string pat = std::string("\"") + key + "\"";
    size_t k = json.find(pat);
    if (k == std::string::npos) return {};
    size_t colon = json.find(':', k + pat.size());
    if (colon == std::string::npos) return {};
    size_t q1 = json.find('"', colon);
    if (q1 == std::string::npos) return {};
    std::string out;
    for (size_t i = q1 + 1; i < json.size(); ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) { out += json[i + 1]; ++i; continue; }
        if (json[i] == '"') break;
        out += json[i];
    }
    return out;
}

std::vector<std::string> JsonStringArray(const std::string& json, const char* key) {
    std::vector<std::string> out;
    size_t k = json.find(std::string("\"") + key + "\"");
    if (k == std::string::npos) return out;
    size_t open = json.find('[', k);
    size_t close = json.find(']', open);
    if (open == std::string::npos || close == std::string::npos) return out;
    size_t pos = open;
    while (true) {
        size_t q1 = json.find('"', pos);
        if (q1 == std::string::npos || q1 > close) break;
        size_t q2 = json.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 > close) break;
        out.push_back(json.substr(q1 + 1, q2 - q1 - 1));
        pos = q2 + 1;
    }
    return out;
}

uint16_t Rd16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t Rd32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

bool SafeRelPath(const std::string& path) {
    if (path.empty() || path[0] == '/' || path[0] == '\\') return false;
    if (path.find("..") != std::string::npos) return false;
    if (path.find(':') != std::string::npos) return false;
    return true;
}

// Id vira nome de pasta: um componente so, sem separador.
bool SafePluginId(const std::string& id) {
    if (id.empty() || id == "." || id == "..") return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

// Extrai entradas do zip (store/deflate) para destDir. Retorna mapa nome->conteudo
// apenas de plugin.json; o resto vai direto para o disco.
std::string ExtractZip(const std::vector<uint8_t>& zip, const fs::path& destDir,
                       std::string& pluginJsonOut) {
    size_t pos = 0;
    bool any = false;
    uint64_t totalRaw = 0;
    while (pos + 30 <= zip.size()) {
        if (Rd32(&zip[pos]) != 0x04034b50u) break; // local file header
        uint16_t method = Rd16(&zip[pos + 8]);
        uint32_t compSize = Rd32(&zip[pos + 18]);
        uint32_t rawSize = Rd32(&zip[pos + 22]);
        uint16_t nameLen = Rd16(&zip[pos + 26]);
        uint16_t extraLen = Rd16(&zip[pos + 28]);
        size_t dataPos = pos + 30 + nameLen + extraLen;
        if (dataPos > zip.size() || compSize > zip.size() - dataPos)
            return "zip corrompido";
        // Zip bomb: rawSize vem do header, sem teto alocava GBs.
        totalRaw += rawSize;
        if (rawSize > 128u * 1024u * 1024u || totalRaw > 256u * 1024u * 1024u)
            return "zip grande demais";
        std::string name(reinterpret_cast<const char*>(&zip[pos + 30]), nameLen);
        pos = dataPos + compSize;
        if (name.empty() || name.back() == '/') continue;
        if (!SafeRelPath(name)) return "caminho invalido no zip: " + name;
        std::vector<uint8_t> data;
        if (method == 0) {
            data.assign(zip.begin() + dataPos, zip.begin() + dataPos + compSize);
        } else if (method == 8) {
            data.resize(rawSize);
            z_stream zs{};
            zs.next_in = const_cast<Bytef*>(&zip[dataPos]);
            zs.avail_in = compSize;
            zs.next_out = data.data();
            zs.avail_out = rawSize;
            if (inflateInit2(&zs, -15) != Z_OK) return "falha ao abrir deflate";
            int rc = inflate(&zs, Z_FINISH);
            const uLong produced = zs.total_out;
            inflateEnd(&zs);
            if ((rc != Z_STREAM_END && rc != Z_OK) || produced != rawSize)
                return "falha ao extrair " + name;
        } else {
            return "metodo de compressao nao suportado no zip";
        }
        if (name == "plugin.json")
            pluginJsonOut.assign(reinterpret_cast<const char*>(data.data()), data.size());
        fs::path out = destDir / name;
        std::error_code ec;
        fs::create_directories(out.parent_path(), ec);
        std::ofstream f(out, std::ios::binary);
        if (!f) return "nao consegui gravar " + name;
        f.write(reinterpret_cast<const char*>(data.data()), (std::streamsize)data.size());
        any = true;
    }
    if (!any) return "zip vazio ou invalido";
    return {};
}

} // namespace

std::string InstallFromZip(const std::string& projectPath,
                           const std::vector<uint8_t>& zipBytes,
                           std::string& outId) {
    if (projectPath.empty()) return "abra um projeto antes de instalar plugins";
    // Extrai primeiro numa pasta temporaria para ler o plugin.json e saber o id.
    fs::path tmp = fs::path(projectPath) / "plugins" / ".tmp-install";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    std::string pluginJson;
    std::string err = ExtractZip(zipBytes, tmp, pluginJson);
    if (!err.empty()) { fs::remove_all(tmp, ec); return err; }
    if (pluginJson.empty()) { fs::remove_all(tmp, ec); return "zip sem plugin.json"; }
    std::string id = JsonField(pluginJson, "id");
    std::string library = JsonField(pluginJson, "library");
    if (!SafePluginId(id)) { fs::remove_all(tmp, ec); return "plugin.json sem id valido"; }
    if (library.empty() || !SafeRelPath(library) || !fs::exists(tmp / library)) {
        fs::remove_all(tmp, ec);
        return "plugin.json aponta para biblioteca que nao esta no zip";
    }
    fs::path dest = fs::path(projectPath) / "plugins" / id;
    Unload(id);
    fs::remove_all(dest, ec);
    fs::rename(tmp, dest, ec);
    if (ec) { fs::remove_all(tmp, ec); return "nao consegui mover o plugin para a pasta do projeto"; }
    outId = id;
    return {};
}

std::vector<InstalledPlugin> ScanInstalled(const std::string& projectPath) {
    std::vector<InstalledPlugin> out;
    if (projectPath.empty()) return out;
    fs::path root = fs::path(projectPath) / "plugins";
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return out;
    for (const auto& entry : fs::directory_iterator(root, ec)) {
        if (!entry.is_directory()) continue;
        fs::path manifest = entry.path() / "plugin.json";
        std::ifstream f(manifest);
        if (!f) continue;
        std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        InstalledPlugin p;
        p.id = JsonField(json, "id");
        if (p.id.empty()) p.id = entry.path().filename().string();
        p.name = JsonField(json, "name");
        p.version = JsonField(json, "version");
        p.category = JsonField(json, "category");
        p.description = JsonField(json, "description");
        p.library = JsonField(json, "library");
        p.nodes = JsonStringArray(json, "nodes");
        p.dir = entry.path().string();
        p.enabled = !fs::exists(entry.path() / ".disabled");
        p.loaded = IsLoaded(p.id);
        out.push_back(p);
    }
    return out;
}

bool Load(InstalledPlugin& plugin) {
#if defined(__linux__) || defined(__ANDROID__)
    std::lock_guard<std::mutex> lock(g_Mutex);
    if (g_Handles.count(plugin.id)) { plugin.loaded = true; return true; }
    std::string soPath = (fs::path(plugin.dir) / plugin.library).string();
    void* handle = dlopen(soPath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        plugin.loadError = dlerror() ? dlerror() : "dlopen falhou";
        plugin.loaded = false;
        return false;
    }
    auto reg = reinterpret_cast<SharpPluginRegisterFn>(dlsym(handle, "sharp_plugin_register"));
    if (!reg) {
        plugin.loadError = "a .so nao exporta sharp_plugin_register";
        dlclose(handle);
        plugin.loaded = false;
        return false;
    }
    const SharpPluginInfo* info = reg();
    if (!info) {
        plugin.loadError = "sharp_plugin_register retornou nulo";
        dlclose(handle);
        plugin.loaded = false;
        return false;
    }
    if (info->name) plugin.name = info->name;
    if (info->version) plugin.version = info->version;
    if (info->nodes && info->nodeCount > 0) {
        plugin.nodes.clear();
        for (int i = 0; i < info->nodeCount; ++i)
            if (info->nodes[i]) plugin.nodes.push_back(info->nodes[i]);
    }
    g_Handles[plugin.id] = handle;
    plugin.loaded = true;
    plugin.loadError.clear();
    return true;
#else
    plugin.loadError = "plugins .so so carregam no Android/Linux";
    return false;
#endif
}

void Unload(const std::string& id) {
#if defined(__linux__) || defined(__ANDROID__)
    std::lock_guard<std::mutex> lock(g_Mutex);
    auto it = g_Handles.find(id);
    if (it != g_Handles.end()) { dlclose(it->second); g_Handles.erase(it); }
#endif
}

bool IsLoaded(const std::string& id) {
    std::lock_guard<std::mutex> lock(g_Mutex);
    return g_Handles.count(id) > 0;
}

void SetEnabled(const InstalledPlugin& plugin, bool enabled) {
    fs::path marker = fs::path(plugin.dir) / ".disabled";
    std::error_code ec;
    if (enabled) fs::remove(marker, ec);
    else { std::ofstream f(marker); }
    if (!enabled) Unload(plugin.id);
}

} // namespace Sharp::Plugins
