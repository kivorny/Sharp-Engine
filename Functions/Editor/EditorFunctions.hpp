#pragma once

#include "Functions/Editor/EditorProject.hpp"
#include "Functions/Main/ProjectData.hpp"
#include "Engine/3D/Renderer/Sky.hpp"
#include <iosfwd>
#include <string>
#include <vector>
#include <memory>
#include <map>

namespace Sharp::Functions {

class EditorFunctions {
public:
    EditorFunctions();
    ~EditorFunctions() = default;

    // Project lifecycle
    bool LoadProject(const std::string& projectPath);
    void CloseProject();
    bool SaveProject();
    [[nodiscard]] bool IsProjectLoaded() const noexcept { return m_IsProjectLoaded; }
    [[nodiscard]] const ProjectInfo& GetCurrentProject() const noexcept { return m_CurrentProject; }
    // Project hub: replaces app identity fields and writes project.sharp
    bool SaveProjectInfo(const ProjectInfo& info);
    [[nodiscard]] const std::string& GetProjectPath() const noexcept { return m_ProjectPath; }

    // Unsaved changes (new / modified files kept only in memory until saved
    // into the project folder inside Sharp Projects)
    void StageFile(const std::string& relativePath, const std::string& content);
    [[nodiscard]] bool HasUnsavedChanges() const;
    [[nodiscard]] std::vector<std::string> GetNewUnsavedFiles() const;
    [[nodiscard]] std::vector<std::string> GetModifiedUnsavedFiles() const;
    void DiscardUnsavedChanges();

    // Scene & Node Management
    std::shared_ptr<SceneNode> GetRootNode() const noexcept { return m_RootNode; }
    void SetRootNode(std::shared_ptr<SceneNode> root) {
        m_RootNode = std::move(root);
        // Recalcula o proximo ID para nunca repetir IDs de nos ja existentes
        // (IDs repetidos causavam o erro "conflicting ID" do ImGui).
        uint32_t maxId = 0;
        std::vector<SceneNode*> stack;
        if (m_RootNode) stack.push_back(m_RootNode.get());
        while (!stack.empty()) {
            SceneNode* n = stack.back();
            stack.pop_back();
            if (n->id > maxId) maxId = n->id;
            for (const auto& c : n->children) if (c) stack.push_back(c.get());
        }
        if (m_NextNodeId <= maxId) m_NextNodeId = maxId + 1;
    }
    uint32_t GetNextNodeId() noexcept { return m_NextNodeId++; }
    std::shared_ptr<SceneNode> AddNode(const std::shared_ptr<SceneNode>& parentNode, const std::string& name, const std::string& type);
    bool RemoveNode(uint32_t nodeId);
    std::shared_ptr<SceneNode> CutNode(uint32_t nodeId);
    std::shared_ptr<SceneNode> PasteNode(
        const std::shared_ptr<SceneNode>& parentNode,
        const std::shared_ptr<SceneNode>& node
    );
    bool RenameNode(uint32_t nodeId, const std::string& newName);
    std::shared_ptr<SceneNode> DuplicateNode(uint32_t nodeId);
    void SelectNode(uint32_t nodeId);
    void ClearSelection() noexcept;
    std::shared_ptr<SceneNode> GetSelectedNode() const noexcept { return m_SelectedNode; }
    [[nodiscard]] uint32_t GetSelectedNodeId() const noexcept { return m_SelectedNodeId; }

    // 3D Scene helpers
    std::shared_ptr<SceneNode> CreateCena3D();
    std::shared_ptr<SceneNode> EnsureCena3DSkyNode();
    std::shared_ptr<SceneNode> GetSky3DNode() const;
    bool HasCena3D() const noexcept;
    void UpdateSky3DSettings(const Renderer::SkySettings& settings);
    [[nodiscard]] Renderer::SkySettings GetSky3DSettings() const;

    // In-memory scene creation (.shcn, pasta Scenes/) - gravado em disco apenas ao salvar
    void CreateNewScene2D(const std::string& sceneName = "Cena2D.shcn");
    void CreateNewScene3D(const std::string& sceneName = "Cena3D.shcn");
    [[nodiscard]] const std::string& GetCurrentScenePath() const noexcept;
    [[nodiscard]] bool IsCurrentSceneUnsaved() const noexcept;
    bool LoadScene(const std::string& sceneRelativePath);
    bool SaveCurrentScene();
    void StageCurrentScene();
    bool RenameScene(const std::string& sceneRelativePath, const std::string& newName,
                     std::string* outError = nullptr);
    bool DeleteScene(const std::string& sceneRelativePath, std::string* outError = nullptr);

    // Main scene selection (persisted in project.sharp)
    [[nodiscard]] std::string GetMainScene() const;
    void SetMainScene(const std::string& sceneRelativePath);
    [[nodiscard]] bool HasMainScene() const;
    // Lists every .shcn scene available in the Scenes/ folder plus the current
    // in-memory scene (even when not saved to disk yet).
    [[nodiscard]] std::vector<std::string> GetAvailableScenes() const;

    // Adiciona um modelo 3D à cena 3D atual — é o que o botão
    // "+ Adicionar a Cena" da prévia de modelo faz.
    //   - Se já houver uma Cena3D na cena atual (ela mesma ou aninhada
    //     numa cena 2D), o modelo entra nela.
    //   - Se não houver nenhuma Cena3D, cria uma cena 3D nova
    //     ("Modelo_<nome>.shcn", em memória) e coloca o modelo lá.
    // O modelo entra na escala original do arquivo, na origem, como
    // um nó "MeshInstance3D" (exibido como "Objeto 3D") com o nome
    // `baseName`. Cada parte do arquivo (objeto/grupo do .obj, ou
    // material quando não há grupos) vira um filho MeshInstance3D
    // com o nome da parte — e uma parte chamada "armature", "bone",
    // "esqueleto" etc. vira um filho chamado "Esqueleto". Com uma
    // única parte não há filhos: o raiz desenha o mesh inteiro.
    // Retorna o nó raiz criado, ou nullptr em caso de falha.
    std::shared_ptr<SceneNode> AddModelToScene(
        const std::string& meshPath,
        const std::vector<std::string>& partNames,
        const std::string& baseName);

    // View & Play State
    [[nodiscard]] EditorViewMode GetViewMode() const noexcept { return m_ViewMode; }
    void SetViewMode(EditorViewMode mode) noexcept { m_ViewMode = mode; }
    [[nodiscard]] EditorPlayState GetPlayState() const noexcept { return m_PlayState; }
    void SetPlayState(EditorPlayState state) noexcept;

    // Script Management on Disk
    bool CreateScriptFile(const std::string& relativePath, const std::string& initialContent = "");
    bool SaveScriptFile(const std::string& relativePath, const std::string& content);
    bool LoadScriptFile(const std::string& relativePath, std::string& outContent) const;
    std::vector<std::string> GetProjectScripts() const;

    // Asset & Directory Management
    struct DirectoryItem {
        std::string name;
        std::string relativePath;
        bool isDirectory = false;
        size_t sizeBytes = 0;
    };
    std::vector<DirectoryItem> GetDirectoryEntries(const std::string& relativePath = "") const;
    std::vector<std::string> GetAssetFiles(const std::string& subfolder) const;

    // Console Logs
    void AddLog(const std::string& message);
    [[nodiscard]] const std::vector<std::string>& GetLogs() const noexcept { return m_ConsoleLogs; }
    void ClearLogs() noexcept { m_ConsoleLogs.clear(); }

private:
    bool m_IsProjectLoaded = false;
    std::string m_ProjectPath;
    ProjectInfo m_CurrentProject;

    std::shared_ptr<SceneNode> m_RootNode;
    std::shared_ptr<SceneNode> m_SelectedNode;
    uint32_t m_SelectedNodeId = 0;
    uint32_t m_NextNodeId = 1;

    EditorViewMode m_ViewMode = EditorViewMode::Mode2D;
    EditorPlayState m_PlayState = EditorPlayState::Stopped;

    std::vector<std::string> m_ConsoleLogs;

    // relativePath -> content of files created/edited in memory and not yet written to disk
    std::map<std::string, std::string> m_PendingFiles;

    // Current in-memory scene (.shcn, Scenes/) - not written to disk until saved
    std::string m_CurrentScenePath;
    bool m_IsCurrentSceneUnsaved = false;

    [[nodiscard]] std::string SerializeScene() const;
    [[nodiscard]] bool IsSceneModified() const;
    [[nodiscard]] bool FileExistsOnDisk(const std::string& relativePath) const;
    bool WritePendingFiles();
    bool WriteProjectFile();

    void CreateDefaultScene();
    bool SaveSceneToFile(const std::string& filePath) const;
    bool LoadSceneFromFile(const std::string& filePath);
    bool LoadSceneFromStream(std::istream& input);
};

} // namespace Sharp::Functions
