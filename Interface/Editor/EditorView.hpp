#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"

#include <string>

namespace Sharp::Interface {

enum class WorkspaceMode {
    Mode2D,
    Mode3D,
    Script,
    AssetLib
};

class EditorView {
public:
    EditorView();
    ~EditorView();

    // Project lifecycle
    bool OpenProject(const std::string& projectPath);
    void CloseProject();

    // Loop
    void Update(float deltaTime);
    void UpdateAndRender();
    void UpdateAndRender(float deltaTime);

    // Flow control back to Project Hub
    [[nodiscard]] bool ShouldReturnToHub() const noexcept { return m_ShouldReturnToHub; }
    void ClearReturnToHub() noexcept { m_ShouldReturnToHub = false; }

    // Direct access for testing
    Functions::EditorFunctions& GetFunctions() noexcept { return m_Functions; }
    const Functions::EditorFunctions& GetFunctions() const noexcept { return m_Functions; }

    // Workspace modes
    [[nodiscard]] WorkspaceMode GetWorkspaceMode() const noexcept { return m_WorkspaceMode; }
    void SetWorkspaceMode(WorkspaceMode mode);

private:
    Functions::EditorFunctions m_Functions;
    bool m_ShouldReturnToHub = false;
    WorkspaceMode m_WorkspaceMode = WorkspaceMode::Mode2D;
};

} // namespace Sharp::Interface
