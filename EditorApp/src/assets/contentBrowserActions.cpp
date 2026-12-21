#include <algorithm>
#include <cassert>
#include <limits>
#include <span>

#include "contentBrowserPanel.hpp"

#include "assetRegistry.hpp"
#include "assetEditorRegistry.hpp"
#include "engine.hpp"
#include "input.hpp"
#include "session.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
namespace
{
constexpr u64 OpenLocation = 1;
constexpr u64 DeleteAsset = 2;
constexpr u64 MoveAsset = 3;
constexpr u64 OpenScene = 4;
constexpr u64 EditAsset = 5;
constexpr u64 RenameAsset = 6;
constexpr u64 ExtractMaterials = 7;
constexpr u64 CreateSubmenu = 100;
constexpr u64 ImportAssetAction = 101;
constexpr u64 CreateTypeBase = 1000;
} // namespace

void ContentBrowserPanel::cancelAction(Context &ctx)
{
    if (ctx.isFocused(actionConfirm) || ctx.isFocused(actionCancel) || ctx.isFocused(moveDestination))
        ctx.clearFocus();

    pendingAsset = {};
    sourcePath.clear();
    ctx.setVisible(actionBar, false);
    ctx.setVisible(moveRow, false);
}

bool ContentBrowserPanel::ownsFocus(const Context &ctx) const
{
    const auto focused = ctx.focused();
    return ctx.isValid(panel) && ctx.isValid(focused) &&
           (focused == panel || ctx.tree().isDescendant(panel, focused));
}

void ContentBrowserPanel::requestRename(Context &ctx, const Assets::AssetRegistry &registry, bool canEdit)
{
    if (!canEdit || catalogPending || actionPending() || !selectedAsset.isValid())
        return;

    const auto *record = registry.findById(selectedAsset);
    if (!record || record->missing)
        return;

    pendingTileRenameAsset = record->id;
    reportError(ctx, "");
}

bool ContentBrowserPanel::openCreateMenu(Context &ctx, NodeHandle owner, Vec2 position)
{
    std::vector<ContextMenuItem> items;
    for (const auto &desc : assetEditorRegistry().all())
    {
        if (!desc.canCreate())
            continue;
        items.push_back({CreateTypeBase + static_cast<u64>(desc.type), desc.displayName, true});
    }
    if (items.empty())
        return false;

    return ctx.openContextMenu(owner, position, items);
}

bool ContentBrowserPanel::openEmptySpaceMenu(Context &ctx, NodeHandle owner, Vec2 position)
{
    std::vector<ContextMenuItem> createItems;
    for (const auto &desc : assetEditorRegistry().all())
    {
        if (!desc.canCreate())
            continue;
        createItems.push_back({CreateTypeBase + static_cast<u64>(desc.type), desc.displayName, true});
    }
    const ContextMenuItem items[] = {
        {CreateSubmenu, "Create", !createItems.empty(), createItems},
        {ImportAssetAction, "Import", true},
    };
    return ctx.openContextMenu(owner, position, items);
}

bool ContentBrowserPanel::updateTileRename(Context &ctx,
                                           const Project::Project *project,
                                           const Assets::AssetRegistry &registry,
                                           Scribe::Session &session,
                                           bool canEdit)
{
    if (!ctx.isValid(renameInput))
        return false;
    if (!canEdit || !project)
    {
        closeTileRename(ctx);
        return true;
    }
    const auto *record = registry.findById(renameAsset);
    if (!record || record->path != renameSourcePath || record->missing)
    {
        closeTileRename(ctx);
        return true;
    }
    bool cancel = false;
    bool entered = false;
    for (const InputEvent &event : ctx.input().events)
    {
        if (event.type != InputEventType::Key || event.action != KeyAction::Press)
            continue;
        if (event.key == Key::Escape)
            cancel = true;
        else if (event.key == Key::Enter)
            entered = true;
    }
    const bool clickedAway = !ctx.isFocused(renameInput);
    if (cancel)
    {
        closeTileRename(ctx);
        reportError(ctx, "");
        return true;
    }
    if (entered || clickedAway)
    {
        const std::string enteredStem(ctx.text(renameInput));
        const auto result = commitTileRename(*project, registry, session, enteredStem);
        if (result.ok())
        {
            closeTileRename(ctx);
            reportError(ctx, "");
        }
        else
        {
            reportError(ctx, result.error);
            if (entered && !clickedAway)
                ctx.setFocused(renameInput);
            else
                closeTileRename(ctx);
        }
        return true;
    }
    return true;
}

bool ContentBrowserPanel::updateActions(Context &ctx,
                                        Engine &engine,
                                        const Project::Project *project,
                                        const Assets::AssetRegistry &registry,
                                        Scribe::Session &session,
                                        bool canEdit)
{
    assert(pendingAsset.isValid() == !sourcePath.empty());

    const auto showError = [&](std::string_view message) {
        actionError.assign(message);
        ctx.setText(errorLabel, actionError);
        ctx.setTooltip(errorLabel, actionError);
        ctx.setVisible(errorLabel, !actionError.empty());
    };

    if (updateTileRename(ctx, project, registry, session, canEdit))
        return true;
    if (pendingAsset.isValid() && (!canEdit || catalogPending))
        cancelAction(ctx);

    ContextMenuSelection choice;
    if (ctx.pollContextMenuSelection(choice))
    {
        if (choice.owner == createButton || choice.owner == assetScroll)
        {
            if (canEdit && !catalogPending && project)
            {
                if (choice.action == ImportAssetAction)
                {
                    importAsset(ctx, engine, session);
                    engine.resetFrameTiming();
                    Core::Input::resetMouseTracking();
                }
                else if (choice.action >= CreateTypeBase)
                {
                    const auto type = static_cast<Assets::AssetType>(choice.action - CreateTypeBase);
                    const auto result = createDefaultAssetInCurrentFolder(ctx, *project, registry, session, type);
                    showError(result.ok() ? "" : result.error);
                }
            }
            return true;
        }

        const auto tile =
            std::find_if(tiles.begin(), tiles.end(), [&](const Tile &value) { return value.button == choice.owner; });
        const auto entries = index.entries();
        if (catalogPending || tile == tiles.end() || tile->entry >= entries.size())
            return true;

        const auto &entry = entries[tile->entry];
        if (choice.action == OpenScene)
        {
            if (canEdit && entry.type == Assets::AssetType::Scene && !entry.missing)
                sceneOpenRequest = entry.assetId;
        }
        else if (choice.action == EditAsset)
        {
            if (canEdit && !entry.folder && !entry.missing && assetEditorRegistry().canEdit(entry.type))
                assetOpenRequest = entry.assetId;
        }
        else if (choice.action == ExtractMaterials)
        {
            if (canEdit && !entry.folder && !entry.missing && entry.type == Assets::AssetType::Model)
            {
                const auto result = session.extractModelMaterials(entry.assetId);
                showError(result.ok() ? "" : result.error);
            }
        }
        else if (choice.action == OpenLocation)
        {
            showFolder(ctx, entry.folder ? std::string_view(entry.path) : entry.parent());
            if (!entry.folder)
            {
                for (std::size_t visibleEntry : visible)
                {
                    if (entries[visibleEntry].assetId == entry.assetId)
                    {
                        select(ctx, visibleEntry);
                        break;
                    }
                }
            }
        }
        else if ((choice.action == DeleteAsset || choice.action == MoveAsset || choice.action == RenameAsset) &&
                 canEdit && !entry.folder)
        {
            const auto *record = registry.findById(entry.assetId);
            if (!record || record->path != entry.path)
            {
                showError("Asset changed. Refresh and select it again.");
                return true;
            }

            if (choice.action == RenameAsset)
            {
                if (record->missing)
                    showError("A missing asset cannot be renamed.");
                else
                {
                    pendingTileRenameAsset = record->id;
                    showError("");
                }
                return true;
            }

            if (choice.action == MoveAsset)
            {
                if (record->missing)
                    showError("A missing asset cannot be moved.");
                else if (beginMove(ctx, entry))
                    showError("");
                else
                    showError("No destination folders are available.");
                return true;
            }

            deleteRequest = record->id;
            showError("");
        }
        return true;
    }

    if (ctx.contextMenuOwnsInput())
        return true;

    if (pendingAsset.isValid())
    {
        const auto *record = registry.findById(pendingAsset);
        if (!record || record->path != sourcePath)
        {
            cancelAction(ctx);
            showError("Asset changed. Refresh and select it again.");
            return true;
        }
        if (record->missing)
        {
            cancelAction(ctx);
            showError("The source asset is missing. Refresh and select it again.");
            return true;
        }
        bool cancel = ctx.isClicked(actionCancel);
        bool confirm = ctx.isClicked(actionConfirm);
        for (const InputEvent &event : ctx.input().events)
        {
            if (event.type != InputEventType::Key || event.action != KeyAction::Press)
                continue;
            const bool onCancel = ctx.isFocused(actionCancel);
            const bool onConfirm = ctx.isFocused(actionConfirm);
            const bool onFolder = ctx.isFocused(moveDestination);
            if (event.key == Key::Escape)
                cancel = true;
            else if (event.key == Key::Tab)
            {
                const NodeHandle controls[] = {moveDestination, actionCancel, actionConfirm};
                for (std::size_t i = 0; i < 3; ++i)
                {
                    if (!ctx.isFocused(controls[i]))
                        continue;
                    const std::size_t next = event.modifiers.shift ? (i == 0 ? 2 : i - 1) : (i == 2 ? 0 : i + 1);
                    ctx.setFocused(controls[next]);
                    break;
                }
            }
            else if (onFolder && (event.key == Key::Up || event.key == Key::Down || event.key == Key::Home ||
                                  event.key == Key::End))
            {
                i32 selected = ctx.comboBoxSelectedIndex(moveDestination);
                if (event.key == Key::Home)
                    selected = 0;
                else if (event.key == Key::End)
                    selected = std::numeric_limits<i32>::max();
                else if (event.key == Key::Up && selected > 0)
                    --selected;
                else if (event.key == Key::Down && selected < std::numeric_limits<i32>::max())
                    ++selected;
                ctx.setComboBoxSelectedIndex(moveDestination, selected);
            }
            else if (event.key == Key::Enter || event.key == Key::Space)
            {
                if (onFolder)
                    ctx.setFocused(actionCancel);
                cancel = cancel || onCancel;
                confirm = confirm || onConfirm;
            }
        }
        ctx.setTooltip(moveDestination, ctx.comboBoxSelectedText(moveDestination));
        if (cancel)
            cancelAction(ctx);
        else if (confirm)
        {
            const auto result = project ? moveAssetToFolder(ctx,
                                                            *project,
                                                            registry,
                                                            session,
                                                            *record,
                                                            ctx.comboBoxSelectedText(moveDestination))
                                        : Scribe::Result::failed("No project is open.");
            cancelAction(ctx);
            showError(result.error);
        }
        return true;
    }

    if (catalogPending)
        return false;

    const bool keyboardMenu =
        std::any_of(ctx.input().events.begin(), ctx.input().events.end(), [](const InputEvent &event) {
            return event.type == InputEventType::Key && event.action == KeyAction::Press &&
                   (event.key == Key::Menu || (event.key == Key::F10 && event.modifiers.shift));
        });
    const bool rightClick = ctx.input().mouse.pressed(MouseButton::Right);
    if (!keyboardMenu && !rightClick)
        return false;

    const auto entries = index.entries();
    for (const Tile &tile : tiles)
    {
        if (!(rightClick && ctx.isHovered(tile.button)) && !(keyboardMenu && ctx.isFocused(tile.button)))
            continue;
        if (tile.entry >= entries.size())
            break;

        const auto &entry = entries[tile.entry];
        const bool scene = !entry.folder && entry.type == Assets::AssetType::Scene;
        const bool editable = !entry.folder && assetEditorRegistry().canEdit(entry.type);
        std::vector<ContextMenuItem> items;
        if (scene)
            items.push_back({OpenScene, "Open Scene", canEdit && !entry.missing});
        else if (editable)
            items.push_back({EditAsset, "Edit", canEdit && !entry.missing});
        if (!entry.folder && entry.type == Assets::AssetType::Model)
            items.push_back({ExtractMaterials, "Extract Materials", canEdit && !entry.missing});
        items.push_back({OpenLocation, entry.folder ? "Open" : "Show in folder", true});
        if (!entry.folder)
        {
            items.push_back({RenameAsset, "Rename", canEdit && !entry.missing});
            items.push_back({MoveAsset, "Move to...", canEdit && !entry.missing});
            items.push_back({DeleteAsset, entry.missing ? "Forget missing asset..." : "Delete...", canEdit});
        }

        Vec2 position = ctx.input().mouse.position;
        if (keyboardMenu)
        {
            const Rect rect = ctx.tree().rect(tile.button);
            position = Vec2{rect.x, rect.maxY() - ctx.scrollOffsetY(assetScroll)};
        }

        if (ctx.openContextMenu(tile.button, position, items))
        {
            select(ctx, tile.entry);
            lastFolderClick.clear();
            return true;
        }
        break;
    }
    if (rightClick && canEdit && project && ctx.visibleRect(assetScroll).contains(ctx.input().mouse.position))
    {
        if (openEmptySpaceMenu(ctx, assetScroll, ctx.input().mouse.position))
            return true;
    }
    return false;
}
} // namespace Cthulhu::Editor
