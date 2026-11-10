#include "Interface/Editor/ScriptEditorView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <cstring>
#include <sstream>
#include <algorithm>

namespace Sharp::Interface {

namespace {
    const char* DEFAULT_SCRIPT_TEMPLATE =
        "// Sharp Engine Script\n"
        "using Sharp.Engine;\n\n"
        "class PlayerController : Node2D {\n"
        "    void OnReady() {\n"
        "        Print(\"Player initialized!\");\n"
        "    }\n\n"
        "    void OnUpdate(float deltaTime) {\n"
        "        // Movimento do jogador\n"
        "        float speed = 200.0f * deltaTime;\n"
        "        if (Input.IsActionPressed(\"ui_right\")) {\n"
        "            position.x += speed;\n"
        "        }\n"
        "    }\n"
        "}\n";
}

ScriptEditorView::ScriptEditorView() {
    std::strncpy(m_CodeBuffer, DEFAULT_SCRIPT_TEMPLATE, sizeof(m_CodeBuffer) - 1);
    m_ActiveScriptPath = "Scripts/PlayerController.sharp";
    m_RecentScripts.push_back("Scripts/PlayerController.sharp");
}

void ScriptEditorView::OpenScript(const std::string& scriptPath) {
    m_ActiveScriptPath = scriptPath;
    if (m_Functions) {
        std::string content;
        if (m_Functions->LoadScriptFile(scriptPath, content)) {
            std::strncpy(m_CodeBuffer, content.c_str(), sizeof(m_CodeBuffer) - 1);
            m_CodeBuffer[sizeof(m_CodeBuffer) - 1] = '\0';
            m_IsModified = false;
        }
    }
    if (std::find(m_RecentScripts.begin(), m_RecentScripts.end(), scriptPath) == m_RecentScripts.end()) {
        m_RecentScripts.insert(m_RecentScripts.begin(), scriptPath);
    }
}

void ScriptEditorView::SaveCurrentScript() {
    if (m_Functions && !m_ActiveScriptPath.empty()) {
        m_Functions->SaveScriptFile(m_ActiveScriptPath, m_CodeBuffer);
        m_IsModified = false;
    }
}

void ScriptEditorView::CreateNewScript(const std::string& scriptName) {
    std::string path = scriptName;
    if (path.rfind("Scripts/", 0) != 0 && path.find('/') == std::string::npos && path.find('\\') == std::string::npos) {
        path = "Scripts/" + path;
    }
    if (path.rfind(".sharp") == std::string::npos && path.rfind(".cpp") == std::string::npos) {
        path += ".sharp";
    }

    if (m_Functions) {
        m_Functions->CreateScriptFile(path);
        OpenScript(path);
    }
}

void ScriptEditorView::Render(float width, float height, float fontScale) {
    ImGui::BeginChild("ScriptEditorMainLayout", ImVec2(width, height), false);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::BeginChild("ScriptEditorToolbar", ImVec2(width, 68.0f * fontScale), false);

    const float btnH = 26.0f * fontScale;
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    if (ImGui::Button("Salvar Script", ImVec2(120.0f * fontScale, btnH))) {
        SaveCurrentScript();
    }
    ImGui::PopStyleColor(3);

    ImGui::SameLine();

    if (ImGui::Button("+ Novo Script", ImVec2(110.0f * fontScale, btnH))) {
        m_ShowNewScriptModal = true;
    }
    if (m_IsModified) {
        ImGui::SameLine(0.0f, 10.0f * fontScale);
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.20f, 1.0f), "● Modificado");
    }

    ImGui::SetCursorPosY(36.0f * fontScale);
    if (ImGui::BeginTabBar("OpenScriptTabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
        for (const auto& scriptPath : m_RecentScripts) {
            const size_t slash = scriptPath.find_last_of("/\\");
            const std::string fileName = slash == std::string::npos ? scriptPath : scriptPath.substr(slash + 1);
            const std::string tabLabel = fileName + "###" + scriptPath;
            ImGui::PushID(scriptPath.c_str());
            if (ImGui::BeginTabItem(tabLabel.c_str(), nullptr,
                                    scriptPath == m_ActiveScriptPath ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (scriptPath != m_ActiveScriptPath) OpenScript(scriptPath);
                ImGui::EndTabItem();
            }
            ImGui::PopID();
        }
        ImGui::EndTabBar();
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();

    const float contentH = std::max(80.0f * fontScale, height - 72.0f * fontScale);
    const float sidebarMin = std::min(80.0f * fontScale, width * 0.25f);
    const float sidebarMax = std::min(180.0f * fontScale, width * 0.45f);
    const float sidebarW = std::clamp(width * 0.22f, sidebarMin, sidebarMax);
    const float codeAreaW = std::max(1.0f, width - sidebarW - ImGui::GetStyle().ItemSpacing.x);

    // Sidebar with Project Scripts and Recent Scripts
    RenderScriptListSidebar(sidebarW, contentH, fontScale);

    ImGui::SameLine();

    // Line Numbers & Code Editor
    RenderLineNumbersAndCode(codeAreaW, contentH, fontScale);

    // New script modal dialog
    if (m_ShowNewScriptModal) {
        ImGui::OpenPopup("Criar Novo Script");
    }

    if (ImGui::BeginPopupModal("Criar Novo Script", &m_ShowNewScriptModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "Novo Script C#/Sharp:");
        ImGui::Separator();

        ImGui::Text("Nome do arquivo:");
        ImGui::InputText("##NewScriptName", m_NewScriptNameBuf, sizeof(m_NewScriptNameBuf));

        ImGui::Spacing();
        if (ImGui::Button("Criar", ImVec2(100.0f * fontScale, 26.0f * fontScale))) {
            CreateNewScript(m_NewScriptNameBuf);
            m_ShowNewScriptModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(100.0f * fontScale, 26.0f * fontScale))) {
            m_ShowNewScriptModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::EndChild();
}

void ScriptEditorView::RenderScriptListSidebar(float sidebarWidth, float height, float /*fontScale*/) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::BeginChild("ScriptSidebar", ImVec2(sidebarWidth, height), true);

    ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "SCRIPTS");
    ImGui::Separator();

    std::vector<std::string> scripts;
    if (m_Functions) {
        scripts = m_Functions->GetProjectScripts();
    }
    if (scripts.empty()) {
        scripts = m_RecentScripts;
    }

    for (const auto& sc : scripts) {
        bool isSelected = (sc == m_ActiveScriptPath);
        if (isSelected) {
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 0.706f, 0.847f, 0.35f));
        }
        if (ImGui::Selectable(sc.c_str(), isSelected)) {
            OpenScript(sc);
        }
        if (isSelected) {
            ImGui::PopStyleColor();
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void ScriptEditorView::RenderLineNumbersAndCode(float codeWidth, float height, float fontScale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    ImGui::BeginChild("CodeEditorContainer", ImVec2(codeWidth, height), true);

    // Compute number of lines in m_CodeBuffer
    int lineCount = 1;
    for (size_t i = 0; m_CodeBuffer[i] != '\0'; ++i) {
        if (m_CodeBuffer[i] == '\n') lineCount++;
    }

    float lineNumW = std::max(38.0f * fontScale, 28.0f + 8.0f * std::to_string(lineCount).length() * fontScale);
    float textEditorW = codeWidth - lineNumW - ImGui::GetStyle().ItemSpacing.x * 2.0f;

    // Fixed Left Column: Line Numbers
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::BeginChild("LineNumbersColumn", ImVec2(lineNumW, height - 16.0f * fontScale), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs);
    for (int l = 1; l <= lineCount; ++l) {
        ImGui::TextColored(ImVec4(0.545f, 0.580f, 0.620f, 0.85f), "%3d", l);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::SameLine();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(ImGui::GetCursorScreenPos().x - ImGui::GetStyle().ItemSpacing.x * 0.5f,
               ImGui::GetCursorScreenPos().y),
        ImVec2(ImGui::GetCursorScreenPos().x - ImGui::GetStyle().ItemSpacing.x * 0.5f,
               ImGui::GetCursorScreenPos().y + height - 16.0f * fontScale),
        IM_COL32(48, 54, 61, 255), 1.0f);

    // Right Column: Editable Code buffer
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_AllowTabInput;
    if (ImGui::InputTextMultiline("##ScriptCodeEditor", m_CodeBuffer, sizeof(m_CodeBuffer),
                                 ImVec2(textEditorW, height - 16.0f * fontScale), flags)) {
        m_IsModified = true;
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
