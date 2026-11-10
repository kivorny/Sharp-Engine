#include "Interface/Editor/EditorView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"

namespace Sharp::Interface {

EditorView::EditorView() {
}

EditorView::~EditorView() {
}

void EditorView::SetWorkspaceMode(WorkspaceMode mode) {
    m_WorkspaceMode = mode;
    if (mode == WorkspaceMode::Mode2D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode2D);
    } else if (mode == WorkspaceMode::Mode3D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode3D);
    }
}

bool EditorView::OpenProject(const std::string& projectPath) {
    m_ShouldReturnToHub = false;
    return m_Functions.LoadProject(projectPath);
}

void EditorView::CloseProject() {
    m_Functions.CloseProject();
    m_ShouldReturnToHub = true;
}

void EditorView::Update(float /*deltaTime*/) {
}

void EditorView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    UpdateAndRender(io.DeltaTime > 0.0f ? io.DeltaTime : (1.0f / 60.0f));
}

void EditorView::UpdateAndRender(float deltaTime) {
    Update(deltaTime);

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoBackground;

    ImGui::Begin("SharpEngineEditorView", nullptr, windowFlags);
    // Nenhuma linha de UI dentro da janela — tela 100% vazia
    ImGui::End();
}

} // namespace Sharp::Interface
