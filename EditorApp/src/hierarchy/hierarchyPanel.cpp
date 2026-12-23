#include "hierarchyPanel.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

#include "editorMetrics.hpp"
#include "editorPanels.hpp"

#include "components.hpp"
#include "engine.hpp"
#include "log_utils.hpp"
#include "scene.hpp"
#include "session.hpp"

using namespace octogui;

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Editor
{
namespace
{
constexpr f32 HierarchyRowHeight = TreeRowHeight;
constexpr f32 HierarchyIndentWidth = 16.0f;
constexpr f32 HierarchyChevronWidth = 16.0f;
constexpr f32 HierarchyTextGap = 4.0f;
constexpr f32 HierarchyIndentCap = 85.0f;
constexpr f32 HierarchyIconWidth = 16.0f;

constexpr u64 CreateEntityAction = 1;
constexpr u64 CreateFpsMenu = 2;
constexpr u64 CreatePlayerAction = 3;
constexpr u64 CreateLightingMenu = 4;
constexpr u64 CreateDirectionalLightAction = 5;
constexpr u64 CreatePointLightAction = 6;
constexpr u64 CreateSpotLightAction = 7;
constexpr u64 CreateAreaLightAction = 8;
constexpr u64 CreateSceneEnvironmentAction = 9;

std::string_view entityIcon(const flecs::entity &entity)
{
    if (entity.has<Scene::TagPlayer>())
        return "player";
    if (entity.has<Scene::CameraComponent>())
        return "camera";
    if (entity.has<Scene::CharacterControllerComponent>())
        return "character";
    if (entity.has<Scene::WeaponComponent>())
        return "weapon";
    if (entity.has<Scene::AudioSourceComponent>())
        return "audio";
    if (entity.has<Scene::SceneEnvironmentComponent>())
        return "world-environment";
    if (entity.has<Scene::DirectionalLightComponent>())
        return "sun";
    if (entity.has<Scene::PointLightComponent>())
        return "point-light";
    if (entity.has<Scene::SpotLightComponent>())
        return "spot-light";
    if (entity.has<Scene::AreaLightComponent>())
        return "area-light";
    if (entity.has<Scene::PhysicsComponent>())
        return "physics";
    if (entity.has<Scene::MeshComponent>())
        return "mesh";
    return "entity";
}

std::string trimEntityName(std::string_view value)
{
    std::size_t first{};
    std::size_t last = value.size();

    while (first < last && std::isspace(static_cast<unsigned char>(value[first])))
    {
        ++first;
    }
    while (first < last && std::isspace(static_cast<unsigned char>(value[last - 1])))
    {
        --last;
    }

    return std::string(value.substr(first, last - first));
}

std::string uniqueEntityName(const Scene::Scene &scene,
                             std::string_view baseName,
                             std::optional<Scene::EntityId> ignoredEntity = std::nullopt)
{
    const auto isInUse = [&](std::string_view name) {
        const auto found = scene.findEntityByName(name);
        return found && (!ignoredEntity || *found != *ignoredEntity);
    };

    std::string candidate(baseName);
    if (!isInUse(candidate))
    {
        return candidate;
    }

    for (std::size_t suffix = 2;; ++suffix)
    {
        candidate = std::string(baseName) + std::to_string(suffix);
        if (!isInUse(candidate))
        {
            return candidate;
        }
    }
}

bool hierarchyItemTextRect(Context &ctx, NodeHandle treeView, TreeViewItemId item, Rect &outRect)
{
    const TreeViewState *state = ctx.tree().treeViewState(treeView);
    if (!state)
    {
        return false;
    }

    const auto visible = std::find_if(state->visibleItems.begin(),
                                      state->visibleItems.end(),
                                      [item](const TreeViewVisibleItem &entry) { return entry.item == item; });

    if (visible == state->visibleItems.end())
    {
        return false;
    }

    const LayoutStyle *layout = ctx.tree().layoutStyle(treeView);
    const Padding padding = layout ? layout->padding : Padding{};
    const Rect outer = ctx.tree().rect(treeView);
    const f32 contentX = outer.x + padding.left;
    const f32 contentY = outer.y + padding.top;
    const f32 contentWidth = std::max(0.0f, outer.w - padding.horizontal());

    const f32 indent = std::min(static_cast<f32>(visible->depth) * HierarchyIndentWidth, HierarchyIndentCap);
    const f32 textX = contentX + indent + HierarchyChevronWidth + HierarchyTextGap + HierarchyIconWidth +
                      HierarchyTextGap;
    const f32 textWidth = contentX + contentWidth - textX - 4.0f;

    if (textWidth <= 0.0f)
    {
        return false;
    }

    const f32 rowIndex = static_cast<f32>(visible - state->visibleItems.begin());

    outRect = Rect{textX, contentY + rowIndex * HierarchyRowHeight - state->scrollY, textWidth, HierarchyRowHeight};

    return true;
}

void fillWithChild(Context &ctx, NodeHandle pane)
{
    auto layout = ctx.layoutStyle(pane);
    layout.mode = LayoutMode::Stack;
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Stretch;
    layout.padding = Padding{};
    layout.gap = 0.0f;
    layout.clip = true;
}

} // namespace

void HierarchyPanel::build(Context &ctx, NodeHandle parent)
{
    fillWithChild(ctx, parent);

    titledPanel = createTitledPanel(ctx, parent, "sidebar-left", "Hierarchy", true);
    hierarchy = titledPanel.panel;
    createEntityButton = titledPanel.action.button;
    createEntityIcon = titledPanel.action.icon;

    ctx.layoutStyle(titledPanel.body).padding = Padding{SpaceXs, SpaceXs};

    hierarchyTree = ctx.createTreeView(titledPanel.body);
    ctx.setTreeViewMaxIndentWidth(hierarchyTree, HierarchyIndentCap);
    auto layout = ctx.layoutStyle(hierarchyTree);
    layout.minSize = Vec2{0.0f, 120.0f};
    layout.preferredSize = Vec2{0.0f, 0.0f};

    applyTheme(ctx, *themeSpec, {});
}

void HierarchyPanel::applyTheme(Context &ctx, const EditorThemeSpec &spec, const EditorThemeTextures &textures)
{
    themeSpec = &spec;
    styleTitledPanel(ctx, titledPanel, spec, textures, spec.hierarchyPrefix, "Hierarchy");

    auto treeStyle = ctx.style(hierarchyTree);
    treeStyle.all.background = Color::transparent();
    treeStyle.all.gradient = LinearGradient{};
    treeStyle.all.border = Color::transparent();
    treeStyle.borderWidth = 0.0f;
    treeStyle.cornerRadius = 0.0f;
    treeStyle.bevel = BevelStyle{};
    treeStyle.shadow = ShadowStyle{};
    treeStyle.all.indicator = spec.treeSelectionAccent;
    treeStyle.all.text = spec.base.text;

    if (ctx.isValid(hierarchyRenameInput))
        styleInputField(ctx, hierarchyRenameInput, spec);
}

void HierarchyPanel::rebuildHierarchy(Context &ctx,
                                      Scene::Scene &scene,
                                      std::optional<Scene::EntityId> restoreSelection)
{
    std::vector<std::pair<Scene::EntityId, bool>> expansionStates;
    if (!resetHierarchyExpansion)
    {
        expansionStates.reserve(hierarchyEntityItems.size());
        for (const auto &[id, item] : hierarchyEntityItems)
        {
            expansionStates.emplace_back(id, ctx.isTreeViewItemExpanded(hierarchyTree, item));
        }
    }

    ctx.clearTreeView(hierarchyTree);
    hierarchyEntityTokens.clear();
    hierarchyEntityItems.clear();
    nextHierarchyToken = 1;

    const auto addChildren =
        [&](auto &&self, std::optional<Scene::EntityId> parentId, TreeViewItemId parentItem) -> bool {
        bool containsRestoreSelection = false;
        const std::vector<Scene::EntityId> children = parentId ? scene.getChildren(*parentId) : scene.getRootEntities();

        for (const Scene::EntityId id : children)
        {
            const auto entity = scene.findEntity(id);
            if (!entity)
            {
                continue;
            }

            const auto *name = entity->try_get<Scene::NameComponent>();
            const std::string label = name ? name->name : "Entity";
            const std::uint64_t token = nextHierarchyToken++;
            const TreeViewItemId item = ctx.addTreeViewItem(hierarchyTree, parentItem, label, token);
            ctx.setTreeViewItemIcon(hierarchyTree, item, entityIcon(*entity), ctx.theme().textMuted);

            hierarchyEntityTokens.emplace_back(token, id);
            hierarchyEntityItems.emplace_back(id, item);

            const auto previousExpansion = std::find_if(expansionStates.begin(),
                                                        expansionStates.end(),
                                                        [id](const auto &entry) { return entry.first == id; });

            if (resetHierarchyExpansion)
            {
                ctx.setTreeViewItemExpanded(hierarchyTree, item, false);
            }
            else if (previousExpansion != expansionStates.end())
            {
                ctx.setTreeViewItemExpanded(hierarchyTree, item, previousExpansion->second);
            }

            const bool isRestoreTarget = restoreSelection && id == *restoreSelection;

            const bool hasRestoredDescendant = self(self, id, item);
            if (hasRestoredDescendant)
            {
                ctx.setTreeViewItemExpanded(hierarchyTree, item, true);
            }

            containsRestoreSelection = containsRestoreSelection || isRestoreTarget || hasRestoredDescendant;
        }

        return containsRestoreSelection;
    };

    addChildren(addChildren, std::nullopt, {});
    resetHierarchyExpansion = false;
    selectEntities(ctx, selectedEntities);
}

void HierarchyPanel::updateSelection(Context &ctx)
{
    const TreeViewItemId item = ctx.treeViewSelectedItem(hierarchyTree);
    if (!item)
    {
        selectedEntities.clear();
        return;
    }

    const std::uint64_t token = ctx.treeViewItemUserValue(hierarchyTree, item);
    for (const auto &[candidateToken, id] : hierarchyEntityTokens)
    {
        if (candidateToken != token)
            continue;

        const auto primary = selectedEntity();

        if (!primary || *primary != id || ctx.isClicked(hierarchyTree))
        {
            selectEntity(ctx, id);
        }
        return;
    }

    selectedEntities.clear();
}

void HierarchyPanel::selectEntity(Context &ctx, std::optional<Scene::EntityId> entity)
{
    std::vector<Scene::EntityId> entities;
    if (entity)
        entities.push_back(*entity);

    selectEntities(ctx, std::move(entities));
}

void HierarchyPanel::selectEntities(Context &ctx, std::vector<Scene::EntityId> entities)
{
    selectedEntities.clear();
    TreeViewItemId primaryItem{};

    for (const Scene::EntityId id : entities)
    {
        if (std::find(selectedEntities.begin(), selectedEntities.end(), id) != selectedEntities.end())
        {
            continue;
        }

        const auto item = std::find_if(hierarchyEntityItems.begin(),
                                       hierarchyEntityItems.end(),
                                       [id](const auto &entry) { return entry.first == id; });

        if (item == hierarchyEntityItems.end())
            continue;

        if (selectedEntities.empty())
            primaryItem = item->second;

        selectedEntities.push_back(id);
    }

    ctx.setTreeViewSelectedItem(hierarchyTree, primaryItem);
    refreshSelectionHighlights(ctx);
}

void HierarchyPanel::refreshSelectionHighlights(Context &ctx)
{
    for (const auto &[id, item] : hierarchyEntityItems)
    {
        const bool selected = std::find(selectedEntities.begin(), selectedEntities.end(), id) != selectedEntities.end();
        ctx.setTreeViewItemHighlighted(hierarchyTree, item, selected);
    }
}

void HierarchyPanel::update(Context &ctx,
                            Engine &engine,
                            Scribe::Session &session,
                            std::span<const Scribe::ChangeEvent> changes)
{
    // Inline rename cleanup
    auto closeHierarchyRename = [&]() {
        if (!ctx.isValid(hierarchyRenameInput))
        {
            return;
        }

        ctx.destroyNode(hierarchyRenameInput);
        hierarchyRenameInput = {};
        hierarchyRenameEntity.reset();
        hierarchyRenameItem = {};

        ctx.layoutStyle(hierarchyTree).mode = hierarchyTreeLayoutModeBeforeRename;
        ctx.layoutStyle(hierarchyTree).clip = hierarchyTreeClipBeforeRename;
    };

    hierarchyClickAge = std::min(1.0f, hierarchyClickAge + ctx.input().deltaTime);
    Scene::Scene *activeScene = engine.getActiveScene();

    // Entity drag-and-drop
    if (!engine.isPlaying() && !ctx.isValid(hierarchyRenameInput) && ctx.isFocused(hierarchyTree))
    {
        Context::TreeViewDrop drop{};
        while (ctx.pollTreeViewDrop(hierarchyTree, drop))
        {
            auto findEntityForItem = [&](TreeViewItemId item) -> std::optional<Scene::EntityId> {
                if (!item)
                {
                    return std::nullopt;
                }

                const std::uint64_t token = ctx.treeViewItemUserValue(hierarchyTree, item);
                for (const auto &[candidateToken, entityId] : hierarchyEntityTokens)
                {
                    if (candidateToken == token)
                    {
                        return entityId;
                    }
                }
                return std::nullopt;
            };

            const auto draggedEntity = findEntityForItem(drop.dragged);
            if (!draggedEntity || (drop.target && drop.dragged == drop.target))
            {
                continue;
            }

            std::optional<Scene::EntityId> newParent;
            std::optional<std::size_t> siblingIndex;

            if (!drop.target)
            {
                newParent = std::nullopt;
            }
            else
            {
                const auto targetEntity = findEntityForItem(drop.target);
                if (!targetEntity || !activeScene)
                {
                    continue;
                }

                bool isDescendant = false;
                for (auto current = targetEntity; current; current = activeScene->getParent(*current))
                {
                    if (*current == *draggedEntity)
                    {
                        isDescendant = true;
                        break;
                    }
                }
                if (isDescendant)
                {
                    continue;
                }

                if (drop.pos == TreeViewDropPosition::Inside)
                {
                    newParent = *targetEntity;
                }
                else
                {
                    newParent = activeScene->getParent(*targetEntity);
                    const std::vector<Scene::EntityId> siblings = newParent ? activeScene->getChildren(*newParent)
                                                                            : activeScene->getRootEntities();
                    const auto targetIt = std::find(siblings.begin(), siblings.end(), *targetEntity);
                    if (targetIt == siblings.end())
                    {
                        continue;
                    }

                    std::size_t index = static_cast<std::size_t>(targetIt - siblings.begin());
                    if (drop.pos == TreeViewDropPosition::After)
                    {
                        ++index;
                    }
                    siblingIndex = index;
                }
            }

            session.endMerge();
            const auto result = session.reparentEntity(*draggedEntity, newParent, siblingIndex);
            session.endMerge();
            if (!result.ok())
            {
                if (result.status != Scribe::Result::Status::NoChange)
                {
                    Log::Print("REPARENT FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
                }
                continue;
            }

            selectedEntities.assign(1, *draggedEntity);
            break;
        }
    }

    // Scene change processing
    bool hierarchyDirty = false;
    for (const Scribe::ChangeEvent &event : changes)
    {
        if (event.type == Scribe::ChangeType::SceneReplaced)
        {
            selectedEntities.clear();
            requestedRename.reset();
            hierarchyDirty = true;
            resetHierarchyExpansion = true;
        }
        else if (event.type == Scribe::ChangeType::PlayStarted || event.type == Scribe::ChangeType::PlayStopped)
        {
            hierarchyDirty = true;
        }
        else if (event.type == Scribe::ChangeType::EntityDestroyed)
        {
            std::erase(selectedEntities, event.entityId);
            hierarchyDirty = true;
        }
        else if (event.type == Scribe::ChangeType::EntityCreated || event.type == Scribe::ChangeType::EntityRenamed ||
                 event.type == Scribe::ChangeType::EntityReparented)
        {
            hierarchyDirty = true;
        }
    }

    if (hierarchyDirty)
    {
        closeHierarchyRename();
        lastHierarchyClickEntity.reset();
        hierarchyClickAge = 1.0f;
    }

    // Hierarchy synchronisation
    if (!activeScene)
    {
        if (hierarchyInitialized)
        {
            closeHierarchyRename();
            ctx.clearTreeView(hierarchyTree);
            hierarchyEntityTokens.clear();
            hierarchyEntityItems.clear();
            selectedEntities.clear();
            hierarchyInitialized = false;
        }
    }
    else
    {
        const std::uint64_t sceneGeneration = engine.getSceneGeneration();

        const bool hierarchyNeedsRebuild = !hierarchyInitialized || sceneGeneration != hierarchySceneGeneration ||
                                           activeScene->getEntityCount() != hierarchyEntityTokens.size() ||
                                           hierarchyDirty;
        if (hierarchyNeedsRebuild)
        {
            closeHierarchyRename();
            lastHierarchyClickEntity.reset();
            hierarchyClickAge = 0;

            rebuildHierarchy(ctx, *activeScene, selectedEntity());
            hierarchySceneGeneration = sceneGeneration;
            hierarchyInitialized = true;
        }
        updateSelection(ctx);
    }

    // Rename input and requests
    bool enterPressed = false;
    bool escapePressed = false;

    for (const InputEvent &event : ctx.input().events)
    {
        if (event.type != InputEventType::Key || event.action != KeyAction::Press)
        {
            continue;
        }

        enterPressed = enterPressed || event.key == Key::Enter || event.key == Key::KeypadEnter;
        escapePressed = escapePressed || event.key == Key::Escape;
    }

    bool renameRequested = false;

    if (requestedRename)
    {
        const auto *state = ctx.tree().treeViewState(hierarchyTree);

        if (engine.isPlaying() || requestedRename != selectedEntity() || !ctx.isFocused(hierarchyTree))
        {
            requestedRename.reset();
        }
        else if (state && !state->visibleItemsDirty && !state->scrollToSelectionPending)
        {
            renameRequested = true;
            requestedRename.reset();
        }
    }

    if (!engine.isPlaying() && !ctx.isValid(hierarchyRenameInput) && ctx.input().mouse.released(MouseButton::Left))
    {
        const TreeViewState *treeState = ctx.tree().treeViewState(hierarchyTree);
        const TreeViewItemId hoveredItem = treeState ? treeState->hovered : TreeViewItemId{};
        const TreeViewItemId selectedItem = ctx.treeViewSelectedItem(hierarchyTree);

        Rect textRect{};
        std::optional<Scene::EntityId> clickedEntity;

        if (ctx.isHovered(hierarchyTree) && hoveredItem && hoveredItem == selectedItem &&
            hierarchyItemTextRect(ctx, hierarchyTree, hoveredItem, textRect) &&
            ctx.input().mouse.position.x >= textRect.x && ctx.input().mouse.position.x <= textRect.maxX())
        {
            const std::uint64_t token = ctx.treeViewItemUserValue(hierarchyTree, hoveredItem);

            for (const auto &[candidateToken, id] : hierarchyEntityTokens)
            {
                if (candidateToken == token)
                {
                    clickedEntity = id;
                    break;
                }
            }
        }

        if (clickedEntity && lastHierarchyClickEntity == clickedEntity && hierarchyClickAge <= 0.35f)
        {
            renameRequested = true;
            lastHierarchyClickEntity.reset();
            hierarchyClickAge = 1.0f;
        }
        else if (clickedEntity)
        {
            lastHierarchyClickEntity = clickedEntity;
            hierarchyClickAge = 0.0f;
        }
        else
        {
            lastHierarchyClickEntity.reset();
            hierarchyClickAge = 1.0f;
        }
    }

    // Inline rename lifecycle
    auto beginHierarchyRename = [&]() {
        if (!activeScene || !selectedEntity())
        {
            return;
        }

        const TreeViewItemId item = ctx.treeViewSelectedItem(hierarchyTree);
        Rect textRect{};
        if (!item || !hierarchyItemTextRect(ctx, hierarchyTree, item, textRect))
        {
            return;
        }

        const std::string currentName(ctx.treeViewItemText(hierarchyTree, item));
        if (currentName.empty())
        {
            return;
        }

        const LayoutStyle *treeLayout = ctx.tree().layoutStyle(hierarchyTree);
        hierarchyTreeLayoutModeBeforeRename = treeLayout ? treeLayout->mode : LayoutMode::Vertical;
        hierarchyTreeClipBeforeRename = treeLayout && treeLayout->clip;

        ctx.layoutStyle(hierarchyTree).mode = LayoutMode::Manual;
        ctx.layoutStyle(hierarchyTree).clip = true;

        hierarchyRenameInput = ctx.createTextInput(hierarchyTree, currentName);
        if (!ctx.isValid(hierarchyRenameInput))
        {
            ctx.layoutStyle(hierarchyTree).mode = hierarchyTreeLayoutModeBeforeRename;
            ctx.layoutStyle(hierarchyTree).clip = hierarchyTreeClipBeforeRename;
            return;
        }

        hierarchyRenameEntity = selectedEntity();
        hierarchyRenameItem = item;
        styleInputField(ctx, hierarchyRenameInput, *themeSpec);

        auto inputLayout = ctx.layoutStyle(hierarchyRenameInput);
        inputLayout.padding = Padding{3.0f, 1.0f};
        inputLayout.minSize = Vec2{0.0f, HierarchyRowHeight};
        inputLayout.preferredSize = Vec2{0.0f, HierarchyRowHeight};
        inputLayout.maxSize = Vec2{InfiniteLayoutSize, HierarchyRowHeight};

        if (TextInputState *inputState = ctx.tree().textInputState(hierarchyRenameInput))
        {
            inputState->selectionAnchor = 0;
            inputState->cursor = static_cast<u32>(ctx.text(hierarchyRenameInput).size());
        }

        ctx.tree().setRect(hierarchyRenameInput, textRect);
        ctx.tree().markPaintDirty(hierarchyRenameInput);
        ctx.setFocused(hierarchyRenameInput);

        lastHierarchyClickEntity.reset();
        hierarchyClickAge = 1.0f;
    };

    auto finishHierarchyRename = [&](bool commit) {
        if (!ctx.isValid(hierarchyRenameInput))
        {
            return;
        }

        const auto entityId = hierarchyRenameEntity;
        const std::string enteredName(ctx.text(hierarchyRenameInput));

        if (commit && activeScene && entityId)
        {
            const std::string trimmedName = trimEntityName(enteredName);
            if (!trimmedName.empty())
            {
                const std::string finalName = uniqueEntityName(*activeScene, trimmedName, entityId);

                session.endMerge();
                const auto result = session.renameEntity(*entityId, finalName);
                session.endMerge();

                if (!result.ok())
                {
                    Log::Print("RENAME ENTITY FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
                }
            }
        }

        closeHierarchyRename();
    };

    if (renameRequested && !engine.isPlaying() && activeScene && selectedEntity() &&
        !ctx.isValid(hierarchyRenameInput) && ctx.isFocused(hierarchyTree))
    {
        beginHierarchyRename();
    }

    if (ctx.isValid(hierarchyRenameInput))
    {
        Rect textRect{};
        if (hierarchyItemTextRect(ctx, hierarchyTree, hierarchyRenameItem, textRect))
        {
            ctx.tree().setRect(hierarchyRenameInput, textRect);
            ctx.tree().markPaintDirty(hierarchyRenameInput);
        }

        if (engine.isPlaying())
        {
            closeHierarchyRename();
        }
        else if (escapePressed)
        {
            finishHierarchyRename(false);
        }
        else if (enterPressed)
        {
            finishHierarchyRename(true);
        }
        else if (!ctx.isFocused(hierarchyRenameInput))
        {
            finishHierarchyRename(true);
        }
    }

    // Entity creation menu
    ContextMenuSelection createChoice;
    if (ctx.pollContextMenuSelection(createChoice, createEntityButton) && !engine.isPlaying())
    {
        Scene::Scene *scene = engine.getActiveScene();

        if (scene && createChoice.action == CreateEntityAction)
        {
            const std::string name = uniqueEntityName(*scene, "Entity");
            const auto created = session.createEntity(name, selectedEntity());

            if (created.ok())
                selectEntity(ctx, created.id);
            else
                Log::Print("CREATE ENTITY FAILED: " + created.result.error, "Editor", LogType::LOG_ERROR);
        }
        else if (scene && createChoice.action == CreatePlayerAction)
        {
            createPlayerRequested = true;
        }
        else if (scene && createChoice.action == CreateDirectionalLightAction)
        {
            createLightRequested = Scribe::LightEntityKind::Directional;
        }
        else if (scene && createChoice.action == CreatePointLightAction)
        {
            createLightRequested = Scribe::LightEntityKind::Point;
        }
        else if (scene && createChoice.action == CreateSpotLightAction)
        {
            createLightRequested = Scribe::LightEntityKind::Spot;
        }
        else if (scene && createChoice.action == CreateAreaLightAction)
        {
            createLightRequested = Scribe::LightEntityKind::Area;
        }
        else if (scene && createChoice.action == CreateSceneEnvironmentAction)
        {
            createSceneEnvironmentRequested = true;
        }
    }

    if (ctx.isClicked(createEntityButton) && !engine.isPlaying())
    {
        static const ContextMenuItem fpsItems[] = {{CreatePlayerAction, "Player"}};
        static const ContextMenuItem lightingSeparator{0, {}, false, {}, {}, true};
        static const ContextMenuItem lightingItems[] = {
            {CreateDirectionalLightAction, "Directional Light"},
            {CreatePointLightAction, "Point Light"},
            {CreateSpotLightAction, "Spot Light"},
            {CreateAreaLightAction, "Area Light"},
            lightingSeparator,
            {CreateSceneEnvironmentAction, "Scene Environment"},
        };
        static const ContextMenuItem createItems[] = {
            {CreateEntityAction, "Entity"},
            {CreateFpsMenu, "FPS", true, fpsItems},
            {CreateLightingMenu, "Lighting", true, lightingItems},
        };

        const Rect button = ctx.visibleRect(createEntityButton);
        (void)ctx.openContextMenu(createEntityButton, {button.x, button.maxY()}, createItems);
    }

    // Selection and visual state
    const bool canCreate = activeScene && !engine.isPlaying();
    refreshSelectionHighlights(ctx);
    ctx.setEnabled(createEntityButton, canCreate);
    ctx.setIconColor(createEntityIcon, canCreate ? ctx.theme().textMuted : ctx.theme().textDisabled);

    if (activeScene)
    {
        for (const auto &[id, item] : hierarchyEntityItems)
        {
            if (const auto entity = activeScene->findEntity(id))
                ctx.setTreeViewItemIcon(hierarchyTree, item, entityIcon(*entity), ctx.theme().textMuted);
        }
    }
}
} // namespace Cthulhu::Editor
