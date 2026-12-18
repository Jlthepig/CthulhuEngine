#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "OctoGui/Context.h"
#include "OctoGui/Event.h"

#include "assetDrag.hpp"
#include "assetEditorWindow.hpp"
#include "camera.hpp"
#include "contentBrowserPanel.hpp"
#include "editorDialog.hpp"
#include "editorLayout.hpp"
#include "editorPanels.hpp"
#include "editorShortcuts.hpp"
#include "hierarchyPanel.hpp"
#include "inspectorPanel.hpp"
#include "platform.hpp"
#include "projectSettingsWindow.hpp"
#include "session.hpp"
#include "viewportPanel.hpp"

using namespace octogui;

namespace Cthulhu
{
class Engine;
}

namespace Cthulhu::Scribe
{
class Session;
struct SceneDocument;
struct Result;
} // namespace Cthulhu::Scribe

namespace Cthulhu::Scene
{
class Scene;
}

namespace Cthulhu::Editor
{
class EditorUi;

class EditorShell
{
  public:
    // Lifecycle
    void build(Context &ctx);
    void shutdown(Context &ctx);

    [[nodiscard]] bool frame(EditorUi &ui, Engine &engine, Scribe::Session &session, void (*routeInput)(void *, float));

    void update(EditorUi &ui, Engine &engine, Scribe::Session &session, Shortcuts::Action shortcut);

    // Appearance and layout
    void applyTheme(EditorUi &ui, Engine &engine);
    void saveLayout(Context &ctx, bool force = false);

    // Asset interaction
    void clearAssetDrag(Engine &engine);

    // Accessors
    [[nodiscard]] const ViewportPanel &viewport() const noexcept
    {
        return viewportPanelUI;
    }

    [[nodiscard]] NodeHandle sceneArea() const noexcept
    {
        return sceneNode;
    }

  private:
    struct SceneTab
    {
        NodeHandle root{}, button{}, close{}, closeIcon{};
        float width = 96.0f;
        bool dirty = false;
        Scribe::SceneDocument *document = nullptr;
        std::vector<Scene::EntityId> selection;
        std::optional<Scene::Camera> camera;
    };

    // Commands and menus
    bool executeCommand(Context &ctx, Engine &engine, Scribe::Session &session, Shortcuts::Action action);

    bool updateFileMenu(Context &ctx, Engine &engine, Scribe::Session &session);
    bool updateEditViewMenus(EditorUi &ui, Engine &engine, Scribe::Session &session);
    bool updateProjectMenu(Context &ctx, Engine &engine, Scribe::Session &session);

    // Layout
    void captureLayout(Context &ctx);
    void applyLayout(Context &ctx);
    bool changeLayout(Context &ctx, Shortcuts::Action action);

    // Scene tab presentation
    void buildSceneTabBar(Context &ctx, NodeHandle parent);
    void applySceneTabTheme(Context &ctx);
    void addSceneTab(Context &ctx);
    void updateSceneTabs(Context &ctx, Engine &engine, Scribe::Session &session);

    // Scene tab management
    Scribe::Result newSceneTab(Context &ctx, Engine &engine, Scribe::Session &session);

    Scribe::Result openSceneTab(Context &ctx, Engine &engine, Scribe::Session &session, std::string_view path);

    Scribe::Result selectSceneTab(Engine &engine, Scribe::Session &session, std::size_t index, bool keepCurrent = true);

    Scribe::Result closeSceneTab(Context &ctx,
                                 Engine &engine,
                                 Scribe::Session &session,
                                 std::size_t index,
                                 std::size_t returnTab);

    Scribe::Result closeAllSceneTabs(Context &ctx, Engine &engine, Scribe::Session &session);

    std::optional<std::size_t> findSceneTab(Engine &engine,
                                            std::string_view path,
                                            std::optional<std::size_t> skip = std::nullopt) const;

    void requestSceneTabClose(Context &ctx, Engine &engine, Scribe::Session &session, std::size_t index);

    void handleSceneTabClose(Context &ctx, Engine &engine, Scribe::Session &session, DialogChoice choice);

    // Scene view state
    void rememberSceneView(Engine &engine);
    void restoreSceneView(Engine &engine);

    // Scene file operations
    Core::Platform::FileDialogResult pickSceneFile(Context &ctx, Engine &engine, Scribe::Session &session, bool saving);

    void openSceneFile(Context &ctx, Engine &engine, Scribe::Session &session);
    void rememberSceneFile(Engine &engine, std::string_view path);

    Scribe::Result saveScene(Context &ctx, Engine &engine, Scribe::Session &session, bool saveAs = false);

    Scribe::Result saveSceneTabs(Context &ctx, Engine &engine, Scribe::Session &session);

    // Play mode
    void setPlayInputCaptured(Engine &engine, bool captured);
    void updatePlayControls(Context &ctx, Engine &engine);

    void startScenePlay(Context &ctx, Engine &engine, Scribe::Session &session, bool currentScene);

    void handlePlayDialog(Context &ctx, Engine &engine, Scribe::Session &session);

    // Asset interaction
    void updateAssetDrag(Context &ctx, Engine &engine, Scribe::Session &session);

    AssetDropFeedback dropInViewport(Context &ctx,
                                     Engine &engine,
                                     Scribe::Session &session,
                                     const Assets::AssetRecord &asset,
                                     bool released);

    void createPlayer(Context &ctx, Engine &engine, Scribe::Session &session);
    void createLight(Context &ctx, Engine &engine, Scribe::Session &session, Scribe::LightEntityKind kind);
    void createSceneEnvironment(Context &ctx, Engine &engine, Scribe::Session &session);
    void updateLightGizmos(Engine &engine);

    // Asset deletion
    bool beginAssetDelete(Context &ctx, Engine &engine, Scribe::Session &session);
    void showAssetDelete(Context &ctx, Engine &engine, Scribe::Session &session);
    void handleAssetDelete(Context &ctx, Engine &engine, Scribe::Session &session);

    // Reference repair
    bool beginReferenceRepair(Context &ctx,
                              Engine &engine,
                              Scribe::Session &session,
                              bool manual,
                              std::string_view source = {});

    void showReferenceRepair(Context &ctx, Engine &engine);
    void showRepairGroup(Context &ctx, Engine &engine);
    void handleReferenceRepair(Context &ctx, Engine &engine, Scribe::Session &session);
    void finishReferenceRepair(Context &ctx, Engine &engine, Scribe::Session &session);

    // Exit handling
    bool handleExit(Context &ctx, Engine &engine, Scribe::Session &session);

    // Scene tab state
    std::vector<SceneTab> sceneTabs;

    NodeHandle tabBar{}, tabRow{};
    NodeHandle previousTabs{}, nextTabs{};
    NodeHandle previousTabsIcon{}, nextTabsIcon{};

    std::size_t activeTab{};
    std::size_t firstVisibleTab{};
    std::optional<std::size_t> closingTab;
    std::size_t closeReturnTab{};
    bool restoreTabSelection = false;

    // Menu controls
    NodeHandle fileButton{}, editButton{}, viewButton{}, projectButton{};

    // Layout state
    std::array<NodeHandle, 4> layoutSplits{};
    EditorLayout layoutSettings, lastLayoutAttempt;
    bool layoutSavePending = false;

    // Scene file state
    std::vector<std::string> recentScenes;
    std::filesystem::path recentProject;
    std::uint64_t fileMenuGeneration{};
    bool closingAllScenes = false;

    // Shell layout
    NodeHandle editorContentNode{}, mainPaneNode{}, upperPaneNode{}, viewportPaneNode{};
    NodeHandle topBar{}, brandWordmark{}, brandSep{};
    NodeHandle playGroup{};
    std::array<NodeHandle, 3> playSeparators{};
    NodeHandle workspaceSplit{}, statusBar{};
    TitledPanel inspectorTitled{};

    // Theme state
    EditorThemeId activeTheme = EditorThemeId::Classic;
    const EditorThemeSpec *themeSpec = &editorThemeSpec(EditorThemeId::Classic);

    // Play controls
    IconButton playButton{};
    IconButton playCurrentSceneButton{};
    IconButton pauseButton{};
    IconButton stopButton{};

    // Editor panels
    HierarchyPanel hierarchyPanelUI;
    ViewportPanel viewportPanelUI;
    NodeHandle sceneNode{};

    InspectorPanel inspectorUI;
    ContentBrowserPanel contentBrowserUI;

    // Asset drag state
    AssetDragState assetDrag;
    DrawList assetFeedback;
    std::optional<glm::vec3> assetPreviewPosition;

    // Pending entity selection
    std::vector<Scene::EntityId> pendingEntitySelection;
    std::uint64_t pendingEntitySelectionGeneration{};

    // UI events
    std::vector<octogui::UIEvent> uiEvents;

    // Play state
    bool lastPlaying = false;
    bool lastPaused = false;
    bool lastCanPlay = false;
    bool playInputCaptured = false;
    std::uint64_t capturedSceneGeneration{};

    // Status bar
    NodeHandle missingAssetsButton{};
    NodeHandle cameraStatusLabel{};
    NodeHandle sceneStatusLabel{};
    Scene::GameCameraStatus displayedCameraStatus = Scene::GameCameraStatus::Editor;

    // Missing asset detection
    bool missingCheckPending = true;
    std::uint64_t checkedMissingGeneration{};

    // Reference repair state
    bool referenceRepairOpen = false;
    std::uint64_t repairGeneration{};
    std::filesystem::path repairProject;
    std::string repairSource;
    std::vector<Scribe::MissingAsset> repairGroups;
    std::vector<std::string> repairTargets;
    int repairGroup = -1;

    // Asset deletion state
    Assets::AssetId deletingAsset{};
    std::string deletingPath;
    std::filesystem::path deletingProject;
    std::uint64_t deletingGeneration{};
    bool deletingMissing = false;

    // Dialogs and auxiliary windows
    EditorDialog exitDialog;
    bool playDialogOpen = false;
    ProjectSettingsWindow projectSettingsWindow;
    AssetEditorWindow assetEditorWindow;
    bool resumePlayOnCancel = false;
};
} // namespace Cthulhu::Editor
