#include "Engine/Platform/AndroidAssetManager.hpp"

#if defined(__ANDROID__)
#include <android/log.h>
#include <jni.h>
#endif

namespace Sharp::Platform {

#if defined(__ANDROID__)
std::string AndroidAssetManager::GetExternalDocumentsDirectory() {
    if (!s_Activity || !s_Activity->vm || !s_Activity->clazz) return {};
    JNIEnv* env = nullptr;
    bool attached = false;
    if (s_Activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (s_Activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return {};
        attached = true;
    }

    std::string path;
    jclass activityClass = env->GetObjectClass(s_Activity->clazz);
    jmethodID getExternalFilesDir = activityClass
        ? env->GetMethodID(activityClass, "getExternalFilesDir", "(Ljava/lang/String;)Ljava/io/File;")
        : nullptr;
    jstring documentsType = env->NewStringUTF("Documents");
    jobject documents = getExternalFilesDir && documentsType
        ? env->CallObjectMethod(s_Activity->clazz, getExternalFilesDir, documentsType)
        : nullptr;
    jclass fileClass = documents ? env->GetObjectClass(documents) : nullptr;
    jmethodID getAbsolutePath = fileClass
        ? env->GetMethodID(fileClass, "getAbsolutePath", "()Ljava/lang/String;")
        : nullptr;
    auto javaPath = getAbsolutePath
        ? static_cast<jstring>(env->CallObjectMethod(documents, getAbsolutePath))
        : nullptr;
    if (javaPath && !env->ExceptionCheck()) {
        const char* chars = env->GetStringUTFChars(javaPath, nullptr);
        if (chars) {
            path = chars;
            env->ReleaseStringUTFChars(javaPath, chars);
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (javaPath) env->DeleteLocalRef(javaPath);
    if (fileClass) env->DeleteLocalRef(fileClass);
    if (documents) env->DeleteLocalRef(documents);
    if (documentsType) env->DeleteLocalRef(documentsType);
    if (activityClass) env->DeleteLocalRef(activityClass);
    if (attached) s_Activity->vm->DetachCurrentThread();
    return path;
}
#endif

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
