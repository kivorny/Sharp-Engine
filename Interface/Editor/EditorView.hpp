#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/2D/Renderer/SoftwareRenderer2D.hpp"
#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Renderer/SoftwareRenderer3D.hpp"
#include "Engine/3D/Renderer/GPURenderer3D.hpp"
#include "Engine/3D/Physics/PhysicsWorld3D.hpp"
#include "Engine/3D/Renderer/DepthBuffer.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Interface/Editor/WorldStreaming.hpp"
#include "Functions/Editor/ScriptNodeBindings.hpp"
#include "Engine/Scripting/ShScripts/Runtime/ShRuntime.hpp"

#include "Engine/3D/Geometry/Mesh3D.hpp"
#include "Engine/3D/Loaders/OBJLoader.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cstdint>

namespace Sharp::Interface {

enum class WorkspaceMode {
    Mode2D,
    Mode3D,
    Scripts,
    Plugins,
    AIAssistant,
    // Aliases for backwards compatibility with existing tests
    Script = Scripts,
    AssetLib = Plugins
};

enum class BottomBarTab {
    None,
    FileManagement,
    Options,
    Console,
    Animation
};

enum class EditorMobilePanel {
    None,
    Scene,
    Inspector
};

class EditorView {
public:
    EditorView();
    ~EditorView();

    // Project lifecycle
    bool OpenProject(const std::string& projectPath);
    void CloseProject(bool saveModifications = false);
    void RestartEditor(bool saveModifications = false);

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

    // Unsaved changes / dirty state
    // True when there are new or modified files (scene, scripts, ...) that are not
    // yet saved in the project folder inside Sharp Projects.
    [[nodiscard]] bool IsModified() const { return m_IsModified || m_Functions.HasUnsavedChanges(); }
    void SetModified(bool modified = true) noexcept { m_IsModified = modified; }

    // Floating Hubs / Modals state
    [[nodiscard]] bool IsHamburgerMenuOpen() const noexcept { return m_ShowHamburgerMenu; }
    void SetHamburgerMenuOpen(bool open) noexcept;
    [[nodiscard]] EditorMobilePanel GetMobilePanel() const noexcept { return m_MobilePanel; }
    void SetMobilePanel(EditorMobilePanel panel) noexcept { m_MobilePanel = panel; }
    [[nodiscard]] ImVec2 GetMobilePanelPos() const noexcept { return m_MobilePanelPos; }
    [[nodiscard]] ImVec2 GetMobilePanelSize() const noexcept { return m_MobilePanelSize; }

    [[nodiscard]] bool IsProjectHubOpen() const noexcept { return m_ShowProjectHub; }
    void SetProjectHubOpen(bool open) noexcept { m_ShowProjectHub = open; }

    [[nodiscard]] bool IsExportHubOpen() const noexcept { return m_ShowExportHub; }
    void SetExportHubOpen(bool open) noexcept { m_ShowExportHub = open; }

    [[nodiscard]] bool IsRestartConfirmModalOpen() const noexcept { return m_ShowRestartConfirmModal; }
    void SetRestartConfirmModalOpen(bool open) noexcept { m_ShowRestartConfirmModal = open; }

    [[nodiscard]] bool IsExitConfirmModalOpen() const noexcept { return m_ShowExitConfirmModal; }
    void SetExitConfirmModalOpen(bool open) noexcept { m_ShowExitConfirmModal = open; }

    [[nodiscard]] bool IsSelectMainSceneModalOpen() const noexcept { return m_ShowSelectMainSceneModal; }

    // Pré-visualização de modelo 3D (modal do gerenciador de arquivos)
    [[nodiscard]] bool IsMeshPreviewOpen() const noexcept { return m_ShowMeshPreview; }
    // Fecha a prévia no próximo frame do editor. Usado pelo botão Voltar
    // do Android, que roda fora do frame do ImGui: CloseMeshPreview mexe
    // em texturas do ImGui e só pode rodar dentro do frame.
    void RequestCloseMeshPreview() noexcept { m_CloseMeshPreviewRequested = true; }
    // Test / automation hook: abre a prévia de um modelo 3D (o mesmo que
    // tocar no cartão do arquivo no gerenciador de arquivos).
    void OpenMeshPreviewForTest(const std::string& relativePath) { OpenMeshPreview(relativePath); }
    [[nodiscard]] bool IsMeshPreviewLoadedForTest() const noexcept { return m_PreviewMeshLoaded; }
    [[nodiscard]] bool HasActiveScene() const noexcept { return !m_Functions.GetCurrentScenePath().empty(); }
    void SetCameraPositionForTest(const Math::Vector3& position) noexcept { m_CameraPos = position; }
    [[nodiscard]] bool IsStreamingPositionActiveForTest(
        const Math::Vector3& position) const;
    [[nodiscard]] bool IsStreamedMeshCachedForTest(const std::string& assetKey) const {
        return m_MeshCache.contains(assetKey);
    }
    [[nodiscard]] std::size_t GetStreamedMeshCountForTest() const noexcept {
        return m_MeshCache.size();
    }
    [[nodiscard]] std::size_t GetStreamedMeshBytesForTest() const noexcept;

    // Menu Actions
    void TriggerMenuOption(const std::string& option);

    // Playback control
    [[nodiscard]] bool IsPlaying() const noexcept;
    void TriggerPlayToggle();

    // Player mode: exported game APK. Fullscreen viewport only, no
    // editor chrome, play starts automatically.
    void SetPlayerMode(bool enabled) noexcept { m_PlayerMode = enabled; }
    [[nodiscard]] bool IsPlayerMode() const noexcept { return m_PlayerMode; }
    void TriggerRestartPlay();
    void SelectMainScene(const std::string& sceneRelativePath);

    // Física 3D no Play (test hooks): quantos corpos dinâmicos estão
    // simulados e quantos impactos na água ainda estão vivos.
    [[nodiscard]] bool IsPlayPhysicsBuilt() const noexcept { return m_PlayPhysicsBuilt; }
    [[nodiscard]] size_t GetPlayBodyCount() const noexcept { return m_PlayBodies.size(); }
    [[nodiscard]] int GetPlayRippleCount() const noexcept;

    // Project path
    [[nodiscard]] const std::string& GetCurrentProjectPath() const noexcept { return m_CurrentProjectPath; }

    // Bottom Bar Hub controls
    [[nodiscard]] BottomBarTab GetActiveBottomBarTab() const noexcept { return m_ActiveBottomTab; }
    void SetActiveBottomBarTab(BottomBarTab tab) noexcept { m_ActiveBottomTab = tab; }
    [[nodiscard]] bool IsBottomHubOpen() const noexcept { return m_ActiveBottomTab != BottomBarTab::None; }
    void ToggleBottomBarTab(BottomBarTab tab) noexcept {
        m_ActiveBottomTab = (m_ActiveBottomTab == tab) ? BottomBarTab::None : tab;
    }
    // Test hook: altura da linha da árvore de cena no último frame
    // renderizado (0 antes do primeiro frame com cena aberta).
    [[nodiscard]] float GetLastSceneTreeRowHeight() const noexcept { return m_LastSceneTreeRowHeight; }

    // Gizmo de transformar 3D (test hooks): modo atual (0 = mover,
    // 1 = rotacionar, 2 = escalar), quantas alças o gizmo desenhou no
    // último frame (0 sem nó selecionado) e onde está o centro dele
    // na tela do viewport (0,0 antes do primeiro frame com gizmo).
    [[nodiscard]] int GetTransformMode() const noexcept { return m_3DTransformMode; }
    void SetTransformModeForTest(int mode) noexcept {
        m_3DTransformMode = std::clamp(mode, 0, 2);
    }
    [[nodiscard]] int GetLastGizmoHandleCount() const noexcept { return m_LastGizmoHandleCount; }
    [[nodiscard]] ImVec2 GetLastGizmoCenter() const noexcept { return m_LastGizmoCenter; }
    [[nodiscard]] ImVec2 GetLastGizmoAxisTip(int axis) const noexcept {
        return (axis >= 0 && axis < 3) ? m_LastGizmoTips[axis] : ImVec2(0.0f, 0.0f);
    }
    [[nodiscard]] bool IsGizmoDragging() const noexcept { return m_GizmoDragging; }

    // Modal "Opções do Nó" (test hooks): abre o modal para um nó, diz
    // se ele está aberto e quanta rolagem vertical ele precisa no
    // último frame (0 = o conteúdo cabe inteiro no modal).
    void OpenSceneNodeActionsForTest(uint32_t nodeId) {
        m_SceneNodeActionsNodeId = nodeId;
        m_OpenSceneNodeActionsPopupRequested = true;
    }
    [[nodiscard]] bool IsSceneNodeActionsPopupOpen() const noexcept {
        return m_SceneNodeActionsPopupOpen;
    }
    [[nodiscard]] float GetLastSceneNodeActionsScrollMaxY() const noexcept {
        return m_LastSceneNodeActionsScrollMaxY;
    }
    [[nodiscard]] float GetBottomHubHeight() const noexcept { return m_BottomHubHeight; }
    void SetBottomHubHeight(float height) noexcept { m_BottomHubHeight = height; }
    [[nodiscard]] ImVec2 GetBottomHubPos() const noexcept { return m_BottomHubPos; }
    [[nodiscard]] ImVec2 GetBottomHubSize() const noexcept { return m_BottomHubSize; }

    // File Browser Path controls
    [[nodiscard]] const std::string& GetCurrentFileBrowserPath() const noexcept { return m_CurrentFileBrowserPath; }
    void SetCurrentFileBrowserPath(const std::string& path) { m_CurrentFileBrowserPath = path; }
    [[nodiscard]] ImTextureID GetFolderIconID() const noexcept { return m_FolderIconID; }
    [[nodiscard]] ImTextureID GetFileIconID() const noexcept { return m_FileIconID; }

    // Viewport and UI Layout Accessors (useful for tests and automation)
    [[nodiscard]] ImVec2 GetLeftHubPos() const noexcept { return m_LeftHubPos; }
    [[nodiscard]] ImVec2 GetLeftHubSize() const noexcept { return m_LeftHubSize; }
    [[nodiscard]] ImVec2 GetRightHubPos() const noexcept { return m_RightHubPos; }
    [[nodiscard]] ImVec2 GetRightHubSize() const noexcept { return m_RightHubSize; }
    [[nodiscard]] ImVec2 GetCentralViewportPos() const noexcept { return m_CentralViewportPos; }
    [[nodiscard]] ImVec2 GetCentralViewportSize() const noexcept { return m_CentralViewportSize; }
    [[nodiscard]] ImVec2 GetBottomBarPos() const noexcept { return m_BottomBarPos; }
    [[nodiscard]] ImVec2 GetBottomBarSize() const noexcept { return m_BottomBarSize; }

    // Viewport render target accessors (read-only, useful for tests and automation)
    [[nodiscard]] ImTextureID GetViewportTextureID() const noexcept { return m_ViewportTextureID; }
    [[nodiscard]] std::shared_ptr<const Renderer::Texture2D> GetViewportTexture() const noexcept { return m_ViewportTexture; }
    [[nodiscard]] Math::Vector3 GetCameraPosition() const noexcept { return m_CameraPos; }
    [[nodiscard]] Math::Vector3 GetCameraForward() const noexcept { return ComputeCameraForward(); }
    [[nodiscard]] float GetCameraYaw() const noexcept { return m_CameraYaw; }
    [[nodiscard]] float GetCameraPitch() const noexcept { return m_CameraPitch; }
    [[nodiscard]] Math::Vector2 GetLeftStick() const noexcept { return m_LeftStick; }
    [[nodiscard]] Math::Vector2 GetRightStick() const noexcept { return m_RightStick; }

    // Test / automation hook: directly drive the virtual joysticks without touch events.
    void SetJoystickInput(const Math::Vector2& left, const Math::Vector2& right) {
        m_LeftStick = left;
        m_RightStick = right;
        m_JoystickOverride = true;
    }
    void ClearJoystickOverride() noexcept { m_JoystickOverride = false; }

    // Hub size customization methods (resize in place)
    void SetLeftHubSize(float width, float height) noexcept {
        m_LeftHubCustomWidth = width;
        m_LeftHubCustomHeight = height;
    }
    void SetRightHubSize(float width, float height) noexcept {
        m_RightHubCustomWidth = width;
        m_RightHubCustomHeight = height;
    }

private:
    void RenderTopBar(float scale, float& outTopBarH);
    void RenderSceneTabs(float scale, float& outTabsH);
    void RenderSceneCreationHub(float scale);
    void RenderSceneTabActionsModal(float scale);
    void RenderSceneRenameModal(float scale);
    void RenderScriptCreationModal(float scale);
    void OpenSceneInEditor(const std::string& scenePath);
    void RenderHamburgerMenuModal(float scale);
    void RenderProjectHub(float scale);
    void RenderExportHub(float scale);
    void RenderRestartConfirmModal(float scale);
    void RenderExitConfirmModal(float scale);
    void RenderSelectMainSceneModal(float scale);
    void RenderUnsavedFilesList(float scale);
    void RenderMobilePanel(float scale, float top, float bottom);

    // New layout components: Left Hub, Right Hub, Central Viewport, Bottom Bar
    void RenderLeftHub(const ImVec2& pos, const ImVec2& size, float scale, bool allowResize = true);
    void RenderRightHub(const ImVec2& pos, const ImVec2& size, float scale, bool allowResize = true);
    void RenderCentralViewport(const ImVec2& pos, const ImVec2& size, float scale);
    void RenderBottomHub(const ImVec2& pos, const ImVec2& size, float scale);
    void RenderBottomBar(const ImVec2& pos, const ImVec2& size, float scale);

    void UpdateViewportTexture(int width, int height);
    void RenderEngineScene2D(int width, int height);
    void RenderEngineScene3D(int width, int height);
    void EnsureEditorMeshes();
    void UpdateCamera(float deltaTime);
    void UpdateVirtualJoysticks(const ImVec2& viewportPos, const ImVec2& contentSize, float scale, bool enabled);
    [[nodiscard]] Math::Vector3 ComputeCameraForward() const;
    // Gizmo de transformar 3D no viewport: entrada do ponteiro/toque e
    // desenho das alças coloridas sobre o nó selecionado.
    void UpdateTransformGizmo(const ImVec2& viewportPos, const ImVec2& contentSize, float scale);
    void DrawTransformGizmo(ImDrawList* drawList, const ImVec2& viewportPos,
                            const ImVec2& contentSize, float scale);
    // Sincroniza o node do sol com o céu depois de um arraste do gizmo
    // ou de uma edição de campo (transformMode: 0 mover, 1 girar, 2 escalar).
    void SyncSunNodeAfterTransform(
        const std::shared_ptr<Functions::SceneNode>& node, int transformMode);
    [[nodiscard]] bool IsGizmoNode(const std::shared_ptr<Functions::SceneNode>& node) const;
    [[nodiscard]] Math::Matrix4x4 GetSelectedNodeWorldMatrix() const;
    [[nodiscard]] Math::Matrix4x4 GetSelectedNodeParentWorldMatrix() const;
    [[nodiscard]] Math::Quaternion GetSelectedNodeParentWorldRotation() const;
    // Copies the CPU framebuffer into the viewport texture and pushes it to the GPU (glTexSubImage2D on Android)
    void PresentViewportToTexture(int width, int height);

    Functions::EditorFunctions m_Functions;
    WorldStreaming m_WorldStreaming;
    WorldStreamingSettings m_WorldStreamingSettings;
    std::unordered_set<WorldStreamingRegion, WorldStreamingRegionHash> m_ActiveStreamingRegions;
    std::unordered_set<WorldStreamingRegion, WorldStreamingRegionHash> m_PrefetchStreamingRegions;
    std::string m_CurrentProjectPath;
    bool m_ShouldReturnToHub = false;
    WorkspaceMode m_WorkspaceMode = WorkspaceMode::Mode2D;
    bool m_PlayerMode = false;
    bool m_IsModified = false;

    // UI state
    bool m_ShowHamburgerMenu = false;
    bool m_OpenHamburgerMenuRequested = false;
    bool m_ShowProjectHub = false;
    bool m_ProjectHubLoaded = false;
    int m_ProjectHubTab = 0; // 0 Geral, 1 Permissoes
    char m_AppNameBuf[128] = {};
    char m_PackageBuf[160] = {};
    char m_VersionNameBuf[32] = {};
    int m_VersionCodeBuf = 1;
    bool m_PermStates[40] = {};
    bool m_WorldStreamingBuf = false; // Project hub toggle (Opcoes do jogo)
    std::string m_ProjectHubStatus;
    bool m_ShowExportHub = false;
    int m_ExportPlatform = 0; // 0 Android, 1 Windows, 2 Linux
    int m_ExportStep = 0; // 0 presets, 1 formato, 2 carregando, 3 escolher pasta, 4 pronto/erro
    std::string m_ExportFormat;
    std::string m_ExportedFile;
    std::string m_ExportBrowsePath;
    std::thread m_ExportThread;
    std::atomic<bool> m_ExportDone{false};
    std::atomic<bool> m_ExportSuccess{false};
    std::string m_ExportThreadResult;
    float m_ExportProgress = 0.0f;
    // Internal terminal (builds APK/AAB inside the Engine)
    std::string m_TerminalLog;
    std::mutex m_TerminalMutex;
    std::string m_ExportStatus;
    bool m_ShowRestartConfirmModal = false;
    bool m_ShowExitConfirmModal = false;
    bool m_ShowSelectMainSceneModal = false;
    bool m_ShowSceneCreationHub = false;
    EditorMobilePanel m_MobilePanel = EditorMobilePanel::None;
    ImVec2 m_MobilePanelPos{0.0f, 0.0f};
    ImVec2 m_MobilePanelSize{0.0f, 0.0f};
    bool m_MobilePanelLayoutInitialized = false;
    bool m_OpenSceneCreationHubRequested = false;
    bool m_ScrollToActiveScene = false;
    std::string m_PressedSceneTabPath;
    float m_SceneTabPressDuration = 0.0f;
    std::string m_SceneTabActionPath;
    bool m_ShowSceneTabActionsModal = false;
    bool m_OpenSceneTabActionsModalRequested = false;
    bool m_ShowSceneRenameModal = false;
    bool m_OpenSceneRenameModalRequested = false;
    char m_SceneRenameBuffer[128] = {};
    std::string m_SceneActionError;
    uint32_t m_PressedSceneNodeId = 0;
    float m_SceneNodePressDuration = 0.0f;
    float m_LastSceneTreeRowHeight = 0.0f;
    char m_SceneNodeSearchBuffer[128] = {};
    bool m_ExpandSceneNodesRequested = false;
    bool m_CollapseSceneNodesRequested = false;
    uint32_t m_SceneNodeActionsNodeId = 0;
    bool m_OpenSceneNodeActionsPopupRequested = false;
    uint32_t m_AddChildParentId = 0;
    bool m_OpenAddChildPopupRequested = false;
    char m_SceneNodeRenameBuffer[128] = {};
    std::string m_SceneNodeRenameError;
    std::shared_ptr<Functions::SceneNode> m_CutSceneNode;
    bool m_ShowScriptCreationModal = false;
    bool m_OpenScriptCreationModalRequested = false;
    char m_NewScriptName[128] = "NovoScript";
    std::string m_ScriptCreateError;
    uint32_t m_ScriptTargetNodeId = 0;
    bool m_NewSceneIs3D = false;
    char m_NewSceneName[128] = "NovaCena";
    std::string m_SceneCreateError;
    std::string m_SaveError;

    // Viewport Rendering State
    std::shared_ptr<Renderer::Framebuffer> m_ViewportFramebuffer;
    std::shared_ptr<Renderer::DepthBuffer> m_ViewportDepthBuffer;
    std::shared_ptr<Renderer::Texture2D> m_ViewportTexture;
    std::unique_ptr<Renderer::SoftwareRenderer2D> m_SoftwareRenderer2D;
    std::unique_ptr<Renderer::SoftwareRenderer3D> m_SoftwareRenderer3D;
    std::unique_ptr<Renderer::GPURenderer3D>      m_GPURenderer3D;

    // Cached editor meshes (rebuilt only if the viewport is recreated).
    Geometry::Mesh3D m_GroundMesh;
    Geometry::Mesh3D m_CubeMesh;
    Geometry::Mesh3D m_SphereMesh;
    Geometry::Mesh3D m_CylinderMesh;
    Geometry::Mesh3D m_ConeMesh;
    Geometry::Mesh3D m_TorusMesh;
    Geometry::Mesh3D m_ShadowDiscMesh;
    bool m_EditorMeshesInitialized = false;
    // Textura do SVG da lâmpada (ícone 3D do Light3D no viewport).
    std::shared_ptr<Renderer::Texture2D> m_LightBulbTexture;
    // Recursos do projeto permanecem compartilhados entre viewport e prévia.
    std::unordered_map<std::string, std::shared_ptr<Loaders::OBJResult>> m_MeshCache;
    std::unordered_map<std::string, std::uint64_t> m_MeshLastUseFrame;
    std::unordered_map<std::string, std::uint64_t> m_MeshLoadFailures;
    std::unordered_set<std::string> m_ActiveStreamingAssets;
    std::uint64_t m_EditorFrame = 0;
    Math::Vector2 m_LeftStick{0.0f, 0.0f};
    Math::Vector2 m_RightStick{0.0f, 0.0f};
    Math::Vector3 m_CameraPos{0.0f, 2.4f, 7.0f};
    float m_CameraYaw = 3.14159265f;
    float m_CameraPitch = -0.16f;
    int m_3DTransformMode = 0;
    // Gizmo de transformar 3D no viewport: estado do arraste de uma
    // alça (eixo 0=X, 1=Y, 2=Z) e o transform do nó no início do arraste
    // (o arraste sempre parte desse estado, para não acumular erro).
    bool m_GizmoDragging = false;
    int m_GizmoDragAxis = -1;
    int m_GizmoDragMode = -1;
    ImVec2 m_GizmoDragStartMouse{0.0f, 0.0f};
    Math::Vector3 m_GizmoDragStartPosition{0.0f, 0.0f, 0.0f};
    Math::Vector3 m_GizmoDragStartRotation{0.0f, 0.0f, 0.0f};
    Math::Vector3 m_GizmoDragStartScale{1.0f, 1.0f, 1.0f};
    Math::Quaternion m_GizmoDragParentRotation = Math::Quaternion::Identity();
    // Inversa da matriz de mundo do PAI (sem o nó): converte o delta do
    // arraste do mundo para o espaço local do nó — com rotação E escala
    // do pai (antes só a rotação era corrigida e filho de pai escalado
    // andava errado). O arraste em si é medido no plano de arraste do
    // eixo (ver TransformGizmo.hpp); m_GizmoDragStartAxisT é a posição
    // do ponto agarrado ao longo do eixo, em metros, no início.
    Math::Matrix4x4 m_GizmoDragParentWorldInverse = Math::Matrix4x4::Identity();
    Math::Vector3 m_GizmoDragPlaneNormal{0.0f, 0.0f, 1.0f};
    float m_GizmoDragStartAxisT = 0.0f;
    // Eixo (quase) paralelo à câmera: o plano degenera e o arraste usa
    // o fallback (arrastar vertical na tela). O sinal faz "para baixo"
    // andar no sentido positivo do eixo, igual ao caso em que a ponta
    // do eixo aparece embaixo do centro na tela.
    bool m_GizmoDragUsePlane = true;
    float m_GizmoDragFallbackSign = 1.0f;
    float m_GizmoDragStartAngle = 0.0f;
    // Centro do nó no MUNDO no início do arraste + tamanho do gizmo e
    // metros/pixel daquele instante. O delta do arraste TEM que ser
    // medido a partir daqui, nunca do centro atual: o centro atual se
    // move junto com o objeto, então medir dele fazia o delta virar
    // (delta verdadeiro - delta do frame anterior) e o objeto oscilava
    // entre a posição nova e a antiga a cada frame — o "fantasma um
    // passo atrás" e os controles doidos que o Theo viu.
    Math::Vector3 m_GizmoDragStartCenterWorld{0.0f, 0.0f, 0.0f};
    float m_GizmoDragStartLength = 1.0f;
    float m_GizmoDragStartWorldPerPixel = 0.001f;
    int m_LastGizmoHandleCount = 0;
    ImVec2 m_LastGizmoCenter{0.0f, 0.0f};
    // Frame do gizmo calculado no Update e usado pelo desenho (e pelos
    // testes): centro do nó no mundo, matriz view-projeção da câmera,
    // tamanho do gizmo no mundo e metros por pixel na profundidade do nó.
    bool m_LastGizmoValid = false;
    Math::Vector3 m_LastGizmoCenterWorld{0.0f, 0.0f, 0.0f};
    Math::Matrix4x4 m_LastGizmoViewProjection;
    float m_LastGizmoLength = 1.0f;
    float m_LastGizmoWorldPerPixel = 0.001f;
    ImVec2 m_LastGizmoTips[3] = {};
    // Modal "Opções do Nó": aberto no último frame e rolagem vertical
    // necessária (0 = cabe sem rolar).
    bool m_SceneNodeActionsPopupOpen = false;
    float m_LastSceneNodeActionsScrollMaxY = 0.0f;
    bool m_Show3DGrid = true;
    float m_FrameDeltaTime = 0.0f;
    float m_SkyTime = 0.0f;

    // ── Física 3D no Play (água x objetos) ─────────────────────
    // O mundo físico só existe durante o Play: ao apertar Play ele
    // é montado a partir dos nós da cena (corpos rígidos + água) e
    // ao parar ele é desfeito e as posições originais voltam — nada
    // do que acontece no Play é salvo na cena.
    Physics::PhysicsWorld3D m_PlayPhysics;
    bool m_PlayPhysicsBuilt = false;
    std::shared_ptr<Functions::SceneNode> m_PlayPhysicsRoot;
    struct PlayBodyInfo {
        std::shared_ptr<Functions::SceneNode> node;
        std::shared_ptr<Physics::RigidBody3D> body;
        // Inversa do transform do pai: o corpo guarda a posição no
        // mundo e o nó guarda a posição local ao pai.
        Math::Matrix4x4 parentInverse = Math::Matrix4x4::Identity();
        float lastBobRippleTime = -100.0f;
    };
    std::unordered_map<uint32_t, PlayBodyInfo> m_PlayBodies;
    std::unordered_map<uint32_t, std::array<float, 3>> m_PlayStartPositions;
    // Impactos na água esperando para virar ripple no renderer
    // (a física roda no Update e a água é desenhada depois, na viewport).
    struct PendingRipple {
        float x = 0.0f;
        float z = 0.0f;
        float strength = 0.0f;
        float time = 0.0f;
    };
    std::vector<PendingRipple> m_PendingRipples;
    // Gotas do splash: sobem no impacto com a agua. Quantidade,
    // espalhamento e tamanho crescem com o peso (massa) do corpo;
    // altura/velocidade de subida crescem com a velocidade do
    // impacto (ou seja, com a altura de onde ele caiu). Teto
    // mobile de gotas vivas; gravidade derruba e some na agua.
    struct SplashDroplet {
        Math::Vector3 position{0.0f, 0.0f, 0.0f};
        Math::Vector3 velocity{0.0f, 0.0f, 0.0f};
        float surfaceY = 0.0f;
        float age = 0.0f;
        float life = 1.0f;
        float size = 0.05f;
    };
    std::vector<SplashDroplet> m_SplashDroplets;
    // Coroa do splash (videos de referencia): folha de agua em anel
    // que sobe ao redor do impacto, abre, e quebra em gotas na
    // borda. Raio/altura escalam com velocidade do impacto e massa.
    struct SplashCrown {
        Math::Vector3 center{0.0f, 0.0f, 0.0f};
        float surfaceY = 0.0f;
        float age = 0.0f;
        float life = 0.7f;
        float radius0 = 0.3f;
        float radius1 = 0.9f;
        float height = 0.8f;
        float strength = 0.5f;
        float seed = 0.0f;
        bool broke = false;
    };
    std::vector<SplashCrown> m_SplashCrowns;
    // Jato central de rebote: depois que a cavidade fecha, uma
    // coluna fina sobe no meio, chega no topo, quebra em gotas e
    // cai gerando outra ondulacao.
    struct SplashJet {
        Math::Vector3 center{0.0f, 0.0f, 0.0f};
        float surfaceY = 0.0f;
        float age = 0.0f;
        float delay = 0.25f;
        float life = 0.8f;
        float height = 1.2f;
        float radius = 0.12f;
        float strength = 0.5f;
        bool peaked = false;
        bool landed = false;
    };
    std::vector<SplashJet> m_SplashJets;
    // Buffers de render reutilizados (clear, sem realocar): criar
    // vector novo a cada frame p/ casters/luzes/agua/marcadores
    // alocava memoria no caminho quente do Play.
    std::vector<Renderer::ShadowCaster3D> m_ScratchShadowCasters;
    std::vector<Renderer::PointLight3D> m_ScratchPointLights;
    std::vector<std::pair<std::shared_ptr<Functions::SceneNode>,
                          Math::Matrix4x4>> m_ScratchWaterNodes;
    std::vector<std::pair<std::shared_ptr<Functions::SceneNode>,
                          Math::Matrix4x4>> m_ScratchMarkerNodes;
    std::uint32_t m_SplashRng = 0x9E3779B9u;
    void SpawnSplashDroplets(const Math::Vector3& center, float surfaceY,
                             float impactSpeed, float mass, float radius);
    void UpdateSplashDroplets(float deltaTime);
    void BuildPlayPhysics();
    void ClearPlayPhysics(bool restorePositions);
    // Scripts dos nodes no Play/jogo exportado: cada script roda
    // com `eu` = node dele e controla ele + todos os descendentes
    // (script no Cena3D controla a cena inteira). Rodam ao entrar
    // no Play; fun atualizar(delta) roda todo frame. Ao parar, as
    // transformacoes voltam como estavam no editor.
    struct PlayScript {
        std::shared_ptr<Functions::SceneNode> node;
        std::unique_ptr<Scripting::ShRuntime> runtime;
        bool updateFailed = false;
    };
    std::vector<PlayScript> m_PlayScripts;
    std::vector<Functions::NodeTransformSnapshot> m_PlayScriptSnapshot;
    bool m_PlayScriptsStarted = false;
    void StartPlayScripts(const std::shared_ptr<Functions::SceneNode>& root);
    void UpdatePlayScripts(float deltaTime);
    void StopPlayScripts();
    void StepPlayPhysics(float deltaTime);
    void DrainPendingRipples();
    // Raio da esfera de colisão de um nó (a partir do mesh / escala).
    [[nodiscard]] float ComputeNodeCollisionRadius(
        const std::shared_ptr<Functions::SceneNode>& node) const;
    // Meia-altura vertical real do nó (usa só a escala em Y, não a maior
    // escala entre X/Y/Z) — é o que decide o quanto ele afunda na água
    // ou onde encosta no chão, então largura/profundidade não podem
    // influenciar esse valor.
    [[nodiscard]] float ComputeNodeVerticalHalfHeight(
        const std::shared_ptr<Functions::SceneNode>& node) const;
    // Fundo/topo verticais reais do no (deslocamento da origem dele,
    // incluindo filhos/partes). Modelo importado tem origem nos pes:
    // fundo ~0 e topo = altura, nao centro na origem.
    bool ComputeNodeVerticalExtent(
        const std::shared_ptr<Functions::SceneNode>& node,
        float& bottom, float& top) const;
    float m_Mobile3DRenderAccumulator = 1.0f / 30.0f;
    int m_LeftTouchId = -1;
    int m_RightTouchId = -1;
    bool m_JoystickOverride = false;
    ImTextureID m_ViewportTextureID = 0;
    int m_ViewportWidth = 0;
    int m_ViewportHeight = 0;

    // Layout tracking bounds
    ImVec2 m_LeftHubPos{0, 0};
    ImVec2 m_LeftHubSize{0, 0};
    ImVec2 m_RightHubPos{0, 0};
    ImVec2 m_RightHubSize{0, 0};
    ImVec2 m_CentralViewportPos{0, 0};
    ImVec2 m_CentralViewportSize{0, 0};
    ImVec2 m_BottomBarPos{0, 0};
    ImVec2 m_BottomBarSize{0, 0};
    ImVec2 m_BottomHubPos{0, 0};
    ImVec2 m_BottomHubSize{0, 0};

    // Hub interactive sizing state
    float m_LeftHubCustomWidth = 0.0f;
    float m_LeftHubCustomHeight = 0.0f;
    float m_RightHubCustomWidth = 0.0f;
    float m_RightHubCustomHeight = 0.0f;
    bool m_ResizingLeftHub = false;
    bool m_ResizingRightHub = false;

    // Bottom Bar Hub state
    BottomBarTab m_ActiveBottomTab = BottomBarTab::None;
    float m_BottomHubHeight = 0.0f; // 0 means default computed height when opened
    std::string m_CurrentAssetFolder = "Assets";
    std::string m_CurrentFileBrowserPath = ""; // Path relative to project root
    std::string m_SelectedBrowserItem = "";
    char m_FileBrowserSearch[128] = {};

    // File Manager Icons
    std::shared_ptr<Renderer::Texture2D> m_FolderIconTexture;
    std::shared_ptr<Renderer::Texture2D> m_FileIconTexture;
    std::shared_ptr<Renderer::Texture2D> m_Model3DIconTexture;
    ImTextureID m_FolderIconID = 0;
    std::shared_ptr<Renderer::Texture2D> m_PlatformLogoTextures[3];
    ImTextureID m_PlatformLogoIDs[3] = {0, 0, 0};
    ImTextureID m_FileIconID = 0;
    ImTextureID m_Model3DIconID = 0;
    std::unordered_map<std::string, std::shared_ptr<Renderer::Texture2D>> m_SceneNodeIconTextures;
    std::unordered_map<std::string, ImTextureID> m_SceneNodeIconIDs;

    void EnsureFileManagerIcons();
    void EnsureSceneNodeIcons();
    static bool IsModel3DFile(const std::string& fileName);

    // ── Preview 3D do gerenciador de arquivos ─────────────────
    bool m_ShowMeshPreview    = false;
    bool m_OpenMeshPreviewPopupRequested = false; // OpenPopup("MeshPreview") no próximo frame
    bool m_CloseMeshPreviewRequested = false;     // fechar a prévia no próximo frame (botão Voltar)
    std::string m_PreviewMeshPath;              // caminho relativo do .obj
    std::shared_ptr<Loaders::OBJResult> m_PreviewMeshResource;
    bool m_PreviewMeshLoaded  = false;
    bool m_PreviewMeshError   = false;
    std::string m_PreviewErrorMessage;          // detalhe do erro de leitura
    std::string m_PreviewMaterialWarning;       // aviso não-fatal do .mtl
    std::string m_PreviewDiffuseTexture;        // nome do arquivo map_Kd ("")
    bool m_PreviewDiffuseTextureExists = false;
    size_t m_PreviewMaterialCount = 0;          // materiais .mtl encontrados
    bool m_PreviewHasMaterials = false;
    size_t m_PreviewFileSize = 0;               // bytes do arquivo no disco
    Geometry::Mesh3D::Bounds m_PreviewBounds;   // bbox do mesh (coords do .obj)
    std::shared_ptr<Renderer::Framebuffer> m_PreviewFramebuffer;
    std::shared_ptr<Renderer::DepthBuffer> m_PreviewDepthBuffer;
    std::shared_ptr<Renderer::Texture2D> m_PreviewTexture;
    std::unique_ptr<Renderer::SoftwareRenderer3D> m_PreviewRenderer;
    ImTextureID m_PreviewTextureID = 0;
    int m_PreviewFrameWidth = 0;                // tamanho atual do framebuffer
    int m_PreviewFrameHeight = 0;
    Math::Vector3 m_PreviewMeshCenter{0.0f, 0.0f, 0.0f};
    float m_PreviewMeshScale = 1.0f;
    float m_PreviewRotation = 0.0f;             // giro automático acumulado
    // Controles do usuário na prévia (arrastar / roda do mouse / pinça).
    float m_PreviewUserYaw = 0.0f;              // rotação manual em Y (rad)
    float m_PreviewUserPitch = 0.0f;            // inclinação manual (rad)
    float m_PreviewZoom = 1.0f;                 // 0.5 (afastado) .. 2.5 (perto)
    bool m_PreviewAutoRotate = true;
    // Nomes das partes do modelo (objetos/grupos do .obj, na ordem do
    // arquivo): viram os filhos do "Objeto 3D" ao adicionar à cena.
    std::vector<std::string> m_PreviewPartNames;

    void OpenMeshPreview(const std::string& relativePath);
    void CloseMeshPreview();
    void RenderMeshPreviewModal(float scale);
    void RenderMeshPreview(int width, int height);
    void ProcessWorldStreaming();
    // World Streaming only runs if the user enabled it in the Project hub
    // (project.sharp worldStreaming=1). Off by default, editor and player.
    [[nodiscard]] bool IsWorldStreamingEnabled() const {
        return m_Functions.GetCurrentProject().worldStreaming;
    }
    void ApplyPreviewMeshResult(const std::shared_ptr<Loaders::OBJResult>& result);
    void PruneStreamedMeshes();
    void ClearStreamedMeshes();
    // Adiciona o modelo da prévia à cena. Retorna false se a prévia não
    // carregou ou se AddModelToScene falhou (o motivo vai para o Console).
    bool AddPreviewMeshToScene(const std::string& displayName);
    void ResetPreviewView();

    // Viewport workspace UI states
    std::string m_CurrentEditingScript;
    std::string m_ScriptBuffer;
    std::string m_ScriptEditorLoadedPath;
    char m_ScriptEditorBuffer[4096] = {};
    std::vector<std::pair<std::string, std::string>> m_AIChatMessages;
    char m_AIPromptBuffer[256] = {0};
};

} // namespace Sharp::Interface
