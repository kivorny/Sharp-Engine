#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include <string>
#include <vector>

namespace Sharp::Interface {

class ScriptEditorView {
public:
    ScriptEditorView();
    ~ScriptEditorView() = default;

    void SetFunctions(Functions::EditorFunctions* functions) { m_Functions = functions; }
    void OpenScript(const std::string& scriptPath);
    void SaveCurrentScript();
    void CreateNewScript(const std::string& scriptName);

    void Render(float width, float height, float fontScale);

    [[nodiscard]] const std::string& GetActiveScriptPath() const noexcept { return m_ActiveScriptPath; }
    [[nodiscard]] bool IsModified() const noexcept { return m_IsModified; }

private:
    void RenderLineNumbersAndCode(float codeWidth, float height, float fontScale);
    void RenderScriptListSidebar(float sidebarWidth, float height, float fontScale);

    Functions::EditorFunctions* m_Functions = nullptr;
    std::string m_ActiveScriptPath;
    char m_CodeBuffer[65536] = "";
    bool m_IsModified = false;
    std::vector<std::string> m_RecentScripts;

    bool m_ShowNewScriptModal = false;
    char m_NewScriptNameBuf[128] = "PlayerController.sharp";
};

} // namespace Sharp::Interface
