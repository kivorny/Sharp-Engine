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

#if defined(__ANDROID__)
namespace {
// Runs a no-arg method on the activity; returns its String result when
// stringResult is non-null.
bool CallActivityMethod(const char* name, const char* signature,
                        std::string* stringResult) {
    ANativeActivity* activity = AndroidAssetManager::GetActivity();
    if (!activity || !activity->vm || !activity->clazz) return false;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    bool ok = false;
    jclass activityClass = env->GetObjectClass(activity->clazz);
    jmethodID method = activityClass
        ? env->GetMethodID(activityClass, name, signature) : nullptr;
    if (method) {
        if (stringResult) {
            auto result = static_cast<jstring>(
                env->CallObjectMethod(activity->clazz, method));
            if (result && !env->ExceptionCheck()) {
                const char* chars = env->GetStringUTFChars(result, nullptr);
                if (chars) {
                    *stringResult = chars;
                    env->ReleaseStringUTFChars(result, chars);
                    ok = true;
                }
            } else if (!env->ExceptionCheck()) {
                ok = false; // null: still picking
            }
            if (result) env->DeleteLocalRef(result);
        } else {
            env->CallVoidMethod(activity->clazz, method);
            ok = !env->ExceptionCheck();
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (activityClass) env->DeleteLocalRef(activityClass);
    if (attached) activity->vm->DetachCurrentThread();
    return ok;
}
} // namespace
#endif

bool AndroidAssetManager::OpenImagePicker() {
#if defined(__ANDROID__)
    return CallActivityMethod("openLogoPicker", "()V", nullptr);
#else
    return false;
#endif
}

std::string AndroidAssetManager::PollPickedImagePath(bool& finished) {
    finished = false;
#if defined(__ANDROID__)
    std::string path;
    if (CallActivityMethod("consumePickedLogoPath",
                           "()Ljava/lang/String;", &path)) {
        finished = true;
        return path; // empty when the user cancelled
    }
    return {};
#else
    finished = true;
    return {};
#endif
}


std::vector<std::string> AndroidAssetManager::ListAssetsRecursive(
    const std::string& directory) {
    std::vector<std::string> files;
#if defined(__ANDROID__)
    // AAssetDir_getNextFileName only returns FILES of one directory;
    // subdirectories are never listed. The old implementation therefore
    // extracted only game/project.sharp + game/icon.png and never
    // game/Scenes/*.shcn, so the exported game always fell back to the
    // default sky scene. Java AssetManager.list() returns files AND
    // subdirectories, so walk the tree through JNI.
    if (s_Activity && s_Activity->vm && s_Activity->clazz) {
        JNIEnv* env = nullptr;
        bool attached = false;
        if (s_Activity->vm->GetEnv(reinterpret_cast<void**>(&env),
                                   JNI_VERSION_1_6) != JNI_OK) {
            if (s_Activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
                env = nullptr;
            else
                attached = true;
        }
        if (env) {
            jclass activityClass = env->GetObjectClass(s_Activity->clazz);
            jmethodID getAssets = activityClass
                ? env->GetMethodID(activityClass, "getAssets",
                                   "()Landroid/content/res/AssetManager;")
                : nullptr;
            jobject assets = getAssets
                ? env->CallObjectMethod(s_Activity->clazz, getAssets)
                : nullptr;
            jclass assetsClass = assets ? env->GetObjectClass(assets) : nullptr;
            jmethodID list = assetsClass
                ? env->GetMethodID(assetsClass, "list",
                                   "(Ljava/lang/String;)[Ljava/lang/String;")
                : nullptr;
            if (assets && list && !env->ExceptionCheck()) {
                std::vector<std::string> pending{directory};
                while (!pending.empty()) {
                    std::string current = pending.back();
                    pending.pop_back();
                    jstring jCurrent = env->NewStringUTF(current.c_str());
                    auto names = jCurrent
                        ? static_cast<jobjectArray>(
                              env->CallObjectMethod(assets, list, jCurrent))
                        : nullptr;
                    if (jCurrent) env->DeleteLocalRef(jCurrent);
                    if (!names || env->ExceptionCheck()) {
                        if (env->ExceptionCheck()) env->ExceptionClear();
                        if (names) env->DeleteLocalRef(names);
                        continue;
                    }
                    const jsize count = env->GetArrayLength(names);
                    for (jsize i = 0; i < count; ++i) {
                        auto jName = static_cast<jstring>(
                            env->GetObjectArrayElement(names, i));
                        if (!jName) continue;
                        const char* chars = env->GetStringUTFChars(jName, nullptr);
                        std::string name = chars ? chars : "";
                        if (chars) env->ReleaseStringUTFChars(jName, chars);
                        env->DeleteLocalRef(jName);
                        if (name.empty()) continue;
                        std::string child =
                            current.empty() ? name : current + "/" + name;
                        // A child that lists children of its own is a
                        // directory; otherwise it is a file.
                        jstring jChild = env->NewStringUTF(child.c_str());
                        auto sub = jChild
                            ? static_cast<jobjectArray>(
                                  env->CallObjectMethod(assets, list, jChild))
                            : nullptr;
                        if (jChild) env->DeleteLocalRef(jChild);
                        const bool isDir = sub && !env->ExceptionCheck() &&
                                           env->GetArrayLength(sub) > 0;
                        if (env->ExceptionCheck()) env->ExceptionClear();
                        if (sub) env->DeleteLocalRef(sub);
                        if (isDir)
                            pending.push_back(child);
                        else
                            files.push_back(child);
                    }
                    env->DeleteLocalRef(names);
                }
            }
            if (env->ExceptionCheck()) env->ExceptionClear();
            if (assetsClass) env->DeleteLocalRef(assetsClass);
            if (assets) env->DeleteLocalRef(assets);
            if (activityClass) env->DeleteLocalRef(activityClass);
            if (attached) s_Activity->vm->DetachCurrentThread();
            if (!files.empty()) return files;
        }
    }
    // Fallback (no JNI): NDK listing of the directory plus the known
    // project subdirectories, since NDK cannot discover subdirectories.
    if (!s_AssetManager) return files;
    std::vector<std::string> pending{directory,
                                     directory + "/Scenes",
                                     directory + "/Scripts",
                                     directory + "/Assets"};
    while (!pending.empty()) {
        std::string current = pending.back();
        pending.pop_back();
        AAssetDir* dir = AAssetManager_openDir(s_AssetManager, current.c_str());
        if (!dir) continue;
        const char* name = nullptr;
        while ((name = AAssetDir_getNextFileName(dir)) != nullptr) {
            files.push_back(current.empty() ? name : current + "/" + name);
        }
        AAssetDir_close(dir);
    }
#else
    (void)directory;
#endif
    return files;
}

} // namespace Sharp::Platform
