#include "Engine/Platform/AndroidAssetManager.hpp"

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace Sharp::Platform {

bool AndroidAssetManager::ReadAsset(const std::string& assetPath, std::vector<uint8_t>& outBuffer) {
#if defined(__ANDROID__)
    if (!s_AssetManager) {
        return false;
    }

    // Try reading with assetPath as given, or strip leading prefixes like "Logo/" or "Saves/"
    std::vector<std::string> tryPaths = { assetPath };
    if (assetPath.rfind("Logo/", 0) == 0) {
        tryPaths.push_back(assetPath.substr(5));
    } else if (assetPath.rfind("Saves/", 0) == 0) {
        tryPaths.push_back(assetPath.substr(6));
    }

    for (const auto& path : tryPaths) {
        AAsset* asset = AAssetManager_open(s_AssetManager, path.c_str(), AASSET_MODE_BUFFER);
        if (asset) {
            off_t length = AAsset_getLength(asset);
            if (length > 0) {
                outBuffer.resize(static_cast<size_t>(length));
                int readBytes = AAsset_read(asset, outBuffer.data(), length);
                AAsset_close(asset);
                if (readBytes == length) {
                    return true;
                }
            } else {
                AAsset_close(asset);
            }
        }
    }
    return false;
#else
    (void)assetPath;
    (void)outBuffer;
    return false;
#endif
}

} // namespace Sharp::Platform
