#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "OctoGui/Context.h"
#include "editorPanels.hpp"
#include "entityId.hpp"

namespace Cthulhu
{
class Engine;
}

namespace Cthulhu::Scribe
{
class Session;
struct ChangeEvent;
enum class LightEntityKind : uint8_t;
} // namespace Cthulhu::Scribe

namespace Cthulhu::Scene
{
class Scene;
}

namespace Cthulhu::Editor
{
class HierarchyPanel
{
  public:
    void build(octogui::Context &ctx, octogui::NodeHandle parent);
    void applyTheme(octogui::Context &ctx, const EditorThemeSpec &spec, const EditorThemeTextures &textures);
    void update(octogui::Context &ctx,
                Engine &engine,
                Scribe::Session &session,
                std::span<const Scribe::ChangeEvent> changes);

    [[nodiscard]] octogui::NodeHandle frameNode() const noexcept
    {
        return titledPanel.panel;
    }

    [[nodiscard]] std::optional<Scene::EntityId> selectedEntity() const noexcept
    {
        if (selectedEntities.empty())
            return std::nullopt;

        return selectedEntities.front();
    }

    [[nodiscard]] const std::vector<Scene::EntityId> &selection() const noexcept
    {
        return selectedEntities;
    }

    [[nodiscard]] bool ownsFocus(const octogui::Context &ctx) const noexcept
    {
        const auto focus = ctx.focused();
        return focus == hierarchy || ctx.tree().isDescendant(hierarchy, focus);
    }

    void requestRename(octogui::Context &ctx)
    {
        if (!selectedEntity())
            return;

        requestedRename = selectedEntity();
        hierarchyInitialized = false;
        ctx.setFocused(hierarchyTree);
    }

    void selectEntity(octogui::Context &ctx, std::optional<Scene::EntityId> entity);
    void selectEntities(octogui::Context &ctx, std::vector<Scene::EntityId> entities);

    [[nodiscard]] bool takeCreatePlayerRequest() noexcept
    {
        return std::exchange(createPlayerRequested, false);
    }

    [[nodiscard]] std::optional<Scribe::LightEntityKind> takeCreateLightRequest() noexcept
    {
        return std::exchange(createLightRequested, std::nullopt);
    }

    [[nodiscard]] bool takeCreateSceneEnvironmentRequest() noexcept
    {
        return std::exchange(createSceneEnvironmentRequested, false);
    }

  private:
    octogui::NodeHandle hierarchy{};
    octogui::NodeHandle hierarchyTree{};
    octogui::NodeHandle createEntityButton{};
    octogui::NodeHandle createEntityIcon{};

    TitledPanel titledPanel{};
    const EditorThemeSpec *themeSpec = &editorThemeSpec(EditorThemeId::Classic);

    bool createPlayerRequested = false;
    std::optional<Scribe::LightEntityKind> createLightRequested;
    bool createSceneEnvironmentRequested = false;

    std::vector<std::pair<std::uint64_t, Scene::EntityId>> hierarchyEntityTokens;
    std::vector<std::pair<Scene::EntityId, octogui::TreeViewItemId>> hierarchyEntityItems;
    std::vector<Scene::EntityId> selectedEntities;
    std::uint64_t nextHierarchyToken = 1;
    std::uint64_t hierarchySceneGeneration = 0;
    bool hierarchyInitialized = false;
    bool resetHierarchyExpansion = false;

    std::optional<Scene::EntityId> requestedRename;
    octogui::NodeHandle hierarchyRenameInput{};
    std::optional<Scene::EntityId> hierarchyRenameEntity;
    octogui::TreeViewItemId hierarchyRenameItem{};
    octogui::LayoutMode hierarchyTreeLayoutModeBeforeRename = octogui::LayoutMode::Vertical;
    bool hierarchyTreeClipBeforeRename = false;

    std::optional<Scene::EntityId> lastHierarchyClickEntity;
    float hierarchyClickAge = 1.0f;

    void rebuildHierarchy(octogui::Context &ctx, Scene::Scene &scene, std::optional<Scene::EntityId> restoreSelection);
    void updateSelection(octogui::Context &ctx);
    void refreshSelectionHighlights(octogui::Context &ctx);
};
} // namespace Cthulhu::Editor
