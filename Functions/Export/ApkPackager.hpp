#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Sharp::Functions {

// Identity applied to the exported game APK (from the Project hub).
struct ApkIdentity {
    std::string appName;
    std::string packageName;
    std::string versionName = "1.0.0";
    int versionCode = 1;
    // Full android.permission.* names. Empty keeps template defaults.
    std::vector<std::string> permissions;
};

// Self-contained Android export, no external tools: takes the prebuilt
// player template APK (embedded in the Engine), injects the project as
// assets/game/, rewrites package/label/version/permissions in the binary
// AndroidManifest, zipaligns and signs (APK Signature Scheme v2) with the
// Engine game key. Log lines go to `log` for the internal terminal.
class ApkPackager {
public:
    using LogFn = std::function<void(const std::string&)>;

    [[nodiscard]] static bool BuildGameApk(
        const std::vector<uint8_t>& templateApk,
        const std::string& projectPath,
        const ApkIdentity& identity,
        const std::string& outputApkPath,
        const LogFn& log,
        std::string* outError = nullptr);
};

} // namespace Sharp::Functions
