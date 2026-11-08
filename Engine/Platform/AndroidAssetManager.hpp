#pragma once

#include <string>
#include <vector>
#include <cstdint>

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#endif

namespace Sharp::Platform {

class AndroidAssetManager {
public:
#if defined(__ANDROID__)
    static void SetAssetManager(AAssetManager* manager) {
        s_AssetManager = manager;
    }

    static AAssetManager* GetAssetManager() {
        return s_AssetManager;
    }
#endif

    // Reads full asset content into a buffer
    static bool ReadAsset(const std::string& assetPath, std::vector<uint8_t>& outBuffer);

private:
#if defined(__ANDROID__)
    inline static AAssetManager* s_AssetManager = nullptr;
#endif
};

} // namespace Sharp::Platform
