#pragma once

#include <string>
#include <vector>
#include <cstdint>

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#include <android/native_activity.h>
#endif

namespace Sharp::Platform {

class AndroidAssetManager {
public:
#if defined(__ANDROID__)
    static void SetAssetManager(AAssetManager* manager) {
        s_AssetManager = manager;
    }

    static void SetActivity(ANativeActivity* activity) {
        s_Activity = activity;
    }

    static AAssetManager* GetAssetManager() {
        return s_AssetManager;
    }

    static ANativeActivity* GetActivity() {
        return s_Activity;
    }

    [[nodiscard]] static std::string GetExternalDocumentsDirectory();
#endif

    // Reads full asset content into a buffer
    static bool ReadAsset(const std::string& assetPath, std::vector<uint8_t>& outBuffer);

    // Lists every file under an asset directory, recursively (relative paths)
    static std::vector<std::string> ListAssetsRecursive(const std::string& directory);

    // Opens the system image picker (Android). Returns false elsewhere.
    static bool OpenImagePicker();

    // After OpenImagePicker, returns the picked image path once the user
    // finishes (empty string if cancelled), or "" with finished=false
    // while still picking.
    static std::string PollPickedImagePath(bool& finished);

    // Baixa texto de uma URL https (catalogo de plugins). Vazio se falhar.
    // Chamar fora da thread de UI: pode bloquear ate o timeout.
    static std::string FetchUrlText(const std::string& url);

    // Baixa bytes de uma URL https (pacote .zip de plugin, ate 64 MB).
    static std::vector<uint8_t> FetchUrlBytes(const std::string& url);

private:
#if defined(__ANDROID__)
    inline static AAssetManager* s_AssetManager = nullptr;
    inline static ANativeActivity* s_Activity = nullptr;
#endif
};

} // namespace Sharp::Platform
