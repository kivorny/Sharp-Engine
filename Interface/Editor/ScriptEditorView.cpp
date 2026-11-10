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

    // Top action bar for Script Editor
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.10f, 0.14f, 1.0f));
    ImGui::BeginChild("ScriptEditorToolbar", ImVec2(width, 32.0f * fontScale), true);

    float btnH = 24.0f * fontScale;

    // Save button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.30f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.60f, 0.40f, 1.0f));
    if (ImGui::Button("💾 Salvar Script", ImVec2(120.0f * fontScale, btnH))) {
        SaveCurrentScript();
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();

    // New script button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.22f, 0.32f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.32f, 0.46f, 1.0f));
    if (ImGui::Button("+ Novo Script", ImVec2(110.0f * fontScale, btnH))) {
        m_ShowNewScriptModal = true;
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine(0, 15.0f * fontScale);

    // Active file tag & status
    ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "Arquivo: %s", m_ActiveScriptPath.c_str());
    if (m_IsModified) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.20f, 1.0f), "(*modificado)");
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();

    float contentH = height - 36.0f * fontScale;
    float sidebarW = 180.0f * fontScale;
    float codeAreaW = width - sidebarW - ImGui::GetStyle().ItemSpacing.x;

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
    ImGui::BeginChild("ScriptSidebar", ImVec2(sidebarWidth, height), true);

    ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "SCRIPTS DO PROJETO");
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
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 0.467f, 0.714f, 0.7f));
        }
        if (ImGui::Selectable(sc.c_str(), isSelected)) {
            OpenScript(sc);
        }
        if (isSelected) {
            ImGui::PopStyleColor();
        }
    }

    ImGui::EndChild();
}

void ScriptEditorView::RenderLineNumbersAndCode(float codeWidth, float height, float fontScale) {
    ImGui::BeginChild("CodeEditorContainer", ImVec2(codeWidth, height), true);

    // Compute number of lines in m_CodeBuffer
    int lineCount = 1;
    for (size_t i = 0; m_CodeBuffer[i] != '\0'; ++i) {
        if (m_CodeBuffer[i] == '\n') lineCount++;
    }

    float lineNumW = std::max(38.0f * fontScale, 28.0f + 8.0f * std::to_string(lineCount).length() * fontScale);
    float textEditorW = codeWidth - lineNumW - ImGui::GetStyle().ItemSpacing.x * 2.0f;

    // Fixed Left Column: Line Numbers
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.06f, 0.07f, 0.09f, 0.95f));
    ImGui::BeginChild("LineNumbersColumn", ImVec2(lineNumW, height - 16.0f * fontScale), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs);
    for (int l = 1; l <= lineCount; ++l) {
        ImGui::TextColored(ImVec4(0.40f, 0.45f, 0.55f, 0.85f), "%3d", l);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::SameLine();

    // Right Column: Editable Code buffer
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_AllowTabInput;
    if (ImGui::InputTextMultiline("##ScriptCodeEditor", m_CodeBuffer, sizeof(m_CodeBuffer),
                                 ImVec2(textEditorW, height - 16.0f * fontScale), flags)) {
        m_IsModified = true;
    }

    ImGui::EndChild();
}

} // namespace Sharp::Interface
