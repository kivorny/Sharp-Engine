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

    [[nodiscard]] static std::string GetExternalDocumentsDirectory();
#endif

    // Reads full asset content into a buffer
    static bool ReadAsset(const std::string& assetPath, std::vector<uint8_t>& outBuffer);

private:
#if defined(__ANDROID__)
    inline static AAssetManager* s_AssetManager = nullptr;
    inline static ANativeActivity* s_Activity = nullptr;
#endif
};

} // namespace Sharp::Platform
