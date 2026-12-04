#include "contentBrowserPanel.hpp"

#include <cassert>
#include <cctype>
#include <filesystem>
#include <limits>
#include <utility>

#include "assetRegistry.hpp"
#include "assetEditorRegistry.hpp"
#include "editorPanels.hpp"
#include "engine.hpp"
#include "project.hpp"
#include "session.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
bool ContentBrowserPanel::beginMove(Context &ctx, const ContentBrowserEntry &entry)
{
    std::vector<std::string> folders;
    for (const auto &folder : index.entries())
    {
        if (!folder.folder || folder.missing || folder.path == entry.parent())
            continue;
        if (folders.size() == static_cast<std::size_t>(std::numeric_limits<i32>::max()))
            return false;
        folders.push_back(folder.path);
    }
    if (folders.empty())
        return false;

    ctx.setComboBoxItems(moveDestination, folders);
    ctx.setComboBoxSelectedIndex(moveDestination, 0);
    sourcePath = entry.path;
    pendingAsset = entry.assetId;

    auto layout = ctx.layoutStyle(actionBar);
    layout.minSize = Vec2{0.0f, 60.0f};
    layout.preferredSize = Vec2{0.0f, 60.0f};
    layout.maxSize = Vec2{InfiniteLayoutSize, 60.0f};
    ctx.setVisible(moveRow, true);
    ctx.setText(actionWarning, "Clears scene Undo/Redo.");
    ctx.setText(actionConfirm, "Move");
    ctx.setTooltip(actionConfirm, "Asset IDs are preserved. Path-only references in other scenes may need repair.");
    ctx.setVisible(actionBar, true);
    ctx.setFocused(actionCancel);
    return true;
}

Scribe::Result ContentBrowserPanel::moveAssetToFolder(Context &ctx,
                                                      const Project::Project &project,
                                                      const Assets::AssetRegistry &registry,
                                                      Scribe::Session &session,
                                                      const Assets::AssetRecord &asset,
                                                      std::string_view folder)
{
    const auto folderIndex = index.findFolder(folder);
    if (!folderIndex || index.entries()[*folderIndex].missing)
        return Scribe::Result::failed("Choose an existing destination folder.");

    const auto &folderPath = index.entries()[*folderIndex].path;
    assert(folderPath.ends_with('/'));

    const auto slash = asset.path.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= asset.path.size())
        return Scribe::Result::failed("Invalid source asset path.");

    if (std::string_view(asset.path).substr(0, slash + 1) == folderPath)
        return Scribe::Result::noChange();

    std::error_code error;
    const auto directory = project.resolveResourcePath(folderPath);
    if (!directory || !std::filesystem::is_directory(*directory, error) || error)
        return Scribe::Result::failed("The destination folder is unavailable. Refresh and try again.");

    const std::string destination = folderPath + asset.path.substr(slash + 1);
    const auto file = project.resolveResourcePath(destination);
    if (!file)
        return Scribe::Result::failed("The destination is outside the project.");

    if (registry.findByPath(destination))
        return Scribe::Result::failed("An asset with this name is already registered there.");

    const bool exists = std::filesystem::exists(*file, error);
    if (error)
        return Scribe::Result::failed("Could not check the destination: " + error.message());
    if (exists)
        return Scribe::Result::failed("A file with this name already exists in that folder.");

    const auto id = asset.id;
    auto result = session.moveAsset(id, destination);
    if (result.status == Scribe::Result::Status::Applied)
    {
        ctx.setText(searchInput, "");
        searchText.clear();
        appliedType = 0;
        ctx.setComboBoxSelectedIndex(typeFilter, 0);
        showFolder(ctx, folderPath);
        selectedAsset = id;
    }
    return result;
}

void ContentBrowserPanel::clearFolderDropHighlight(Context &ctx)
{
    if (highlightedDropFolder)
        ctx.setTreeViewItemHighlighted(folderTree, highlightedDropFolder, false);
    highlightedDropFolder = {};
}

std::optional<AssetDropFeedback> ContentBrowserPanel::folderDrop(Context &ctx,
                                                                 Engine &engine,
                                                                 Scribe::Session &session,
                                                                 const Assets::AssetRecord &asset,
                                                                 bool released,
                                                                 DrawList &feedback)
{
    const auto *project = engine.getProject();
    if (!project || !bound || boundProject != project->getProjectFilePath())
        return std::nullopt;

    const auto pointer = ctx.input().mouse.position;
    const auto entries = index.entries();
    const ContentBrowserEntry *folder = nullptr;
    TreeViewItemId row{};
    Rect tileRect{};

    if (ctx.isHovered(folderTree) && ctx.visibleRect(folderTree).contains(pointer))
    {
        const auto *state = ctx.tree().treeViewState(folderTree);
        const auto item = state ? state->hovered : TreeViewItemId{};
        if (ctx.treeViewItemExists(folderTree, item))
        {
            const auto entry = ctx.treeViewItemUserValue(folderTree, item);
            if (entry < entries.size() && entry < folderItems.size() && folderItems[entry] == item)
            {
                folder = &entries[entry];
                row = item;
            }
        }
    }
    else
    {
        for (const Tile &tile : tiles)
        {
            if (tile.entry >= entries.size() || !entries[tile.entry].folder || !ctx.isHovered(tile.button))
                continue;

            tileRect = ctx.visibleRect(tile.button);
            if (tileRect.contains(pointer))
                folder = &entries[tile.entry];
            break;
        }
    }

    if (!folder)
        return std::nullopt;
    if (folder->missing)
        return AssetDropFeedback{false, "The destination folder is unavailable.", released};

    const std::string_view path = asset.path;
    const auto slash = path.find_last_of('/');
    if (slash != std::string_view::npos && path.substr(0, slash + 1) == folder->path)
        return AssetDropFeedback{false, "Already in this folder."};

    if (!released)
    {
        if (row)
        {
            ctx.setTreeViewItemHighlighted(folderTree, row, true);
            highlightedDropFolder = row;
        }
        else
        {
            feedback.addRectOutline(tileRect.shrink(1.0f), ctx.theme().focus, 2.0f);
        }

        const auto name = folder->path == "res://" ? std::string_view{"project root"} : folder->name();
        return AssetDropFeedback{true, "Release to move into " + std::string(name) + "."};
    }

    const auto &registry = engine.getAssetManager().getRegistry();
    const auto result = moveAssetToFolder(ctx, *project, registry, session, asset, folder->path);
    if (!result.ok())
        return AssetDropFeedback{false, result.error, true};

    return AssetDropFeedback{true,
                             result.status == Scribe::Result::Status::Applied ? "Asset moved."
                                                                              : "Already in this folder."};
}

namespace
{
std::string trimSpaces(std::string_view text)
{
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])))
        ++start;
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])))
        --end;
    return std::string(text.substr(start, end - start));
}

bool validAssetStem(std::string_view stem, std::string &error)
{
    if (stem.empty())
    {
        error = "Enter an asset name.";
        return false;
    }
    if (stem == "." || stem == ".." || stem.back() == '.')
    {
        error = "Invalid asset name.";
        return false;
    }
    for (char c : stem)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
            c == '>' || c == '|')
        {
            error = "Name cannot contain path or reserved filename characters.";
            return false;
        }
    }
    return true;
}

void selectAllText(Context &ctx, NodeHandle input)
{
    if (TextInputState *state = ctx.tree().textInputState(input))
    {
        state->selectionAnchor = 0;
        state->cursor = static_cast<u32>(ctx.text(input).size());
    }
    ctx.setFocused(input);
}
} // namespace

Scribe::Result ContentBrowserPanel::createDefaultAssetInCurrentFolder(Context &ctx,
                                                                      const Project::Project &project,
                                                                      const Assets::AssetRegistry &registry,
                                                                      Scribe::Session &session,
                                                                      Assets::AssetType type)
{
    const auto *desc = assetEditorRegistry().find(type);
    if (!desc || !desc->canCreate())
        return Scribe::Result::failed("This asset type cannot be created here.");

    const auto folderIndex = index.findFolder(currentFolder);
    if (!folderIndex || index.entries()[*folderIndex].missing)
        return Scribe::Result::failed("The current folder is unavailable. Refresh and try again.");

    const auto &folderPath = index.entries()[*folderIndex].path;
    std::string destination;
    for (std::size_t suffix = 1;; ++suffix)
    {
        const std::string candidateStem =
            suffix == 1 ? std::string(desc->defaultBaseName)
                        : std::string(desc->defaultBaseName) + std::to_string(suffix);
        const std::string candidatePath = folderPath + candidateStem + std::string(desc->extension);
        const auto resolved = project.resolveResourcePath(candidatePath);
        std::error_code error;
        const bool existsOnDisk = resolved && std::filesystem::exists(*resolved, error);
        if (!registry.findByPath(candidatePath) && !existsOnDisk)
        {
            destination = candidatePath;
            break;
        }
    }

    const auto created = desc->createAsset(session, destination);
    if (created.ok() && created.id.isValid())
    {
        ctx.setText(searchInput, "");
        searchText.clear();
        appliedType = 0;
        ctx.setComboBoxSelectedIndex(typeFilter, 0);
        selectedAsset = created.id;
        selectedFolder.clear();
        pendingTileRenameAsset = created.id;
    }
    return created.result;
}

void ContentBrowserPanel::activatePendingTileRename(Context &ctx,
                                                    const Assets::AssetRegistry &registry,
                                                    bool canEdit)
{
    if (!pendingTileRenameAsset.isValid() || ctx.isValid(renameInput) || pendingAsset.isValid())
        return;
    if (!canEdit)
    {
        pendingTileRenameAsset = {};
        return;
    }
    // Wait until a pending catalog reload has built the new tile.
    if (catalogPending)
        return;

    const auto *record = registry.findById(pendingTileRenameAsset);
    if (!record || record->missing)
    {
        pendingTileRenameAsset = {};
        return;
    }
    const auto entries = index.entries();
    for (const Tile &tile : tiles)
    {
        if (tile.entry >= entries.size())
            continue;
        const auto &entry = entries[tile.entry];
        if (!entry.folder && entry.assetId == pendingTileRenameAsset && entry.path == record->path)
        {
            pendingTileRenameAsset = {};
            select(ctx, tile.entry);
            (void)beginTileRename(ctx, tile, entry);
            return;
        }
    }
    // If the newly created asset isn't in the catalog yet, wait for next frame's AssetCreated reload.
    for (const auto &entry : entries)
    {
        if (!entry.folder && entry.assetId == pendingTileRenameAsset)
        {
            pendingTileRenameAsset = {};
            return;
        }
    }
}

bool ContentBrowserPanel::beginTileRename(Context &ctx, const Tile &tile, const ContentBrowserEntry &entry)
{
    if (entry.folder || entry.missing || !entry.assetId.isValid() || !ctx.isValid(tile.button))
        return false;

    closeTileRename(ctx);
    const std::string_view fileName = entry.name();
    const std::size_t dot = fileName.find_last_of('.');
    const std::string stem(dot == std::string_view::npos ? fileName : fileName.substr(0, dot));
    renameInput = ctx.createTextInput(tile.button, stem);
    if (!ctx.isValid(renameInput))
        return false;

    renameAsset = entry.assetId;
    renameSourcePath = entry.path;
    renameLabel = tile.label;
    renameLocation = tile.location;
    if (ctx.isValid(renameLabel))
        ctx.setVisible(renameLabel, false);
    if (ctx.isValid(renameLocation))
        ctx.setVisible(renameLocation, false);
    styleInputField(ctx, renameInput, *themeSpec);
    auto inputLayout = ctx.layoutStyle(renameInput);
    inputLayout.minSize = Vec2{100.0f, 22.0f};
    inputLayout.preferredSize = Vec2{100.0f, 22.0f};
    inputLayout.maxSize = Vec2{100.0f, 22.0f};
    inputLayout.padding = Padding{4.0f, 1.0f};
    selectAllText(ctx, renameInput);
    lastFolderClick.clear();
    return true;
}

void ContentBrowserPanel::closeTileRename(Context &ctx)
{
    if (ctx.isValid(renameInput))
    {
        if (ctx.isFocused(renameInput))
            ctx.clearFocus();
        ctx.destroyNode(renameInput);
    }
    if (ctx.isValid(renameLabel))
        ctx.setVisible(renameLabel, true);
    if (ctx.isValid(renameLocation))
        ctx.setVisible(renameLocation, true);
    renameInput = {};
    renameLabel = {};
    renameLocation = {};
    renameAsset = {};
    renameSourcePath.clear();
}

Scribe::Result ContentBrowserPanel::commitTileRename(const Project::Project &project,
                                                     const Assets::AssetRegistry &registry,
                                                     Scribe::Session &session,
                                                     std::string_view stemInput)
{
    const auto *record = registry.findById(renameAsset);
    if (!record || record->path != renameSourcePath || record->missing)
        return Scribe::Result::failed("Asset changed. Refresh and select it again.");

    const std::string stem = trimSpaces(stemInput);
    std::string error;
    if (!validAssetStem(stem, error))
        return Scribe::Result::failed(std::move(error));

    const std::size_t slash = record->path.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= record->path.size())
        return Scribe::Result::failed("Invalid source asset path.");
    const std::string_view fileName = std::string_view(record->path).substr(slash + 1);
    const std::size_t dot = fileName.find_last_of('.');
    const std::string_view extension = dot == std::string_view::npos ? std::string_view{} : fileName.substr(dot);
    const std::string destination = record->path.substr(0, slash + 1) + stem + std::string(extension);
    if (destination == record->path)
        return Scribe::Result::noChange();

    const auto file = project.resolveResourcePath(destination);
    if (!file)
        return Scribe::Result::failed("The destination is outside the project.");
    if (registry.findByPath(destination))
        return Scribe::Result::failed("An asset with this name already exists.");
    std::error_code fsError;
    if (std::filesystem::exists(*file, fsError) || fsError)
        return Scribe::Result::failed(fsError ? "Could not check destination: " + fsError.message()
                                              : "A file with this name already exists in this folder.");

    const auto id = record->id;
    auto result = session.moveAsset(id, destination);
    if (result.status == Scribe::Result::Status::Applied)
        selectedAsset = id;
    return result;
}
} // namespace Cthulhu::Editor
