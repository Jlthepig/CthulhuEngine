#include <algorithm>
#include <cmath>

#include "assetRegistry.hpp"
#include "assetEditorRegistry.hpp"
#include "contentBrowserPanel.hpp"
#include "editorMetrics.hpp"
#include "editorPanels.hpp"
#include "editorTheme.hpp"
#include "project.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
namespace
{
constexpr float TileWidth = 112.0f;
constexpr float TileHeight = 88.0f;
constexpr float TileGap = SpaceM;
constexpr float GridInset = 6.0f;
constexpr float TileIconSize = 44.0f;

void fixed(Context &ctx, NodeHandle node, float width, float height)
{
    auto layout = ctx.layoutStyle(node);
    layout.minSize = Vec2{width, height};
    layout.preferredSize = Vec2{width, height};
    layout.maxSize = Vec2{width, height};
}

void fillPane(Context &ctx, NodeHandle pane)
{
    auto layout = ctx.layoutStyle(pane);
    layout.mode = LayoutMode::Stack;
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Stretch;
    layout.padding = Padding{};
    layout.gap = 0.0f;
    layout.clip = true;

    auto style = ctx.style(pane);
    style.all.background = Color::transparent();
    style.all.border = Color::transparent();
    style.shadow = ShadowStyle{};
}

NodeHandle bar(Context &ctx, NodeHandle parent, float height)
{
    const NodeHandle node = ctx.createContainer(parent);
    auto layout = ctx.layoutStyle(node);
    layout.mode = LayoutMode::Horizontal;
    layout.verticalAlignment = Alignment::Center;
    layout.padding = Padding{SpaceM, SpaceXs};
    layout.gap = SpaceS;
    layout.minSize = Vec2{0.0f, height};
    layout.preferredSize = Vec2{0.0f, height};
    layout.maxSize = Vec2{InfiniteLayoutSize, height};
    layout.clip = true;
    return node;
}

NodeHandle disabledIconButton(Context &ctx, NodeHandle parent, std::string_view name, NodeHandle *iconOut = nullptr)
{
    const NodeHandle button = ctx.createButton(parent, "");
    fixed(ctx, button, IconButtonSize, IconButtonSize);

    auto layout = ctx.layoutStyle(button);
    layout.mode = LayoutMode::Horizontal;
    layout.horizontalAlignment = Alignment::Center;
    layout.verticalAlignment = Alignment::Center;
    layout.padding = Padding{};

    const NodeHandle icon = ctx.createIcon(button, name);
    ctx.setIconSize(icon, IconSize);
    ctx.setIconColor(icon, ctx.theme().textMuted);
    if (iconOut)
        *iconOut = icon;
    ctx.setEnabled(button, false);
    styleGhostButton(ctx, button);
    return button;
}

NodeHandle flexibleLabel(Context &ctx, NodeHandle parent)
{
    const NodeHandle host = ctx.createContainer(parent);
    auto layout = ctx.layoutStyle(host);
    layout.mode = LayoutMode::Stack;
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Stretch;
    layout.clip = true;
    layout.minSize = Vec2{0.0f, RowHeight};
    layout.preferredSize = Vec2{0.0f, RowHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, RowHeight};

    const NodeHandle label = ctx.createLabel(host, "");
    ctx.style(label).all.text = ctx.theme().textMuted;
    return label;
}

Color assetTypeColor(const ContentBrowserEntry &entry, const EditorThemeSpec &spec)
{
    if (entry.folder)
        return Color::transparent();
    if (entry.missing)
        return spec.dangerColor;

    if (const auto *desc = assetEditorRegistry().find(entry.type))
        return desc->accentColor;

    return Color::fromRGBA8(120, 130, 128);
}

std::string_view entryIcon(const ContentBrowserEntry &entry)
{
    if (entry.missing)
        return "warning";
    if (entry.folder)
        return "FileFolder";
    if (const auto *desc = assetEditorRegistry().find(entry.type); desc && !desc->icon.empty())
        return desc->icon;
    return "file";
}
} // namespace

void ContentBrowserPanel::build(Context &ctx, NodeHandle parent)
{
    fillPane(ctx, parent);
    panel = ctx.createPanel(parent);

    auto layout = ctx.layoutStyle(panel);
    layout.mode = LayoutMode::Vertical;
    layout.horizontalAlignment = Alignment::Stretch;
    layout.padding = Padding{};
    layout.gap = 0.0f;
    layout.clip = true;
    ctx.style(panel).shadow = PanelShadow;
    ctx.style(panel).all.border = ctx.theme().border;
    ctx.style(panel).borderWidth = 1.0f;

    toolbar = bar(ctx, panel, ToolbarHeight);
    titleIcon = ctx.createIcon(toolbar, "folder");
    ctx.setIconSize(titleIcon, IconSize);
    ctx.setIconColor(titleIcon, ctx.theme().textMuted);

    constexpr std::string_view titleText = "Content Browser";
    title = ctx.createLabel(toolbar, titleText);
    ctx.setFontSlot(title, FontSlot::Secondary);
    const float titleWidth = std::ceil(ctx.font(FontSlot::Secondary).measureText(titleText).x) + 18.0f;
    fixed(ctx, title, titleWidth, ControlHeight);
    ctx.style(title).all.text = ctx.theme().textMuted;

    const NodeHandle titleSpacer = ctx.createContainer(toolbar);
    fixed(ctx, titleSpacer, SpaceS, ControlHeight);

    createButton = ctx.createButton(toolbar, "Create");
    fixed(ctx, createButton, 84.0f, ControlHeight);
    {
        auto createLayout = ctx.layoutStyle(createButton);
        createLayout.mode = LayoutMode::Horizontal;
        createLayout.horizontalAlignment = Alignment::Start;
        createLayout.verticalAlignment = Alignment::Center;
        createLayout.padding = Padding{SpaceM, 0.0f};

        ctx.setTextAlign(createButton, TextAlign::End, TextAlign::Center);

        createIcon = ctx.createIcon(createButton, "plus");
        ctx.setIconSize(createIcon, IconSize);
        ctx.setIconColor(createIcon, ctx.theme().textMuted);
        fixed(ctx, createIcon, IconSize, IconSize);
    }
    ctx.setEnabled(createButton, false);
    ctx.setTooltip(createButton, "Create a new asset in the current folder.");

    importButton = ctx.createButton(toolbar, "Import");
    fixed(ctx, importButton, 84.0f, ControlHeight);
    {
        auto importLayout = ctx.layoutStyle(importButton);
        importLayout.mode = LayoutMode::Horizontal;
        importLayout.horizontalAlignment = Alignment::Start;
        importLayout.verticalAlignment = Alignment::Center;
        importLayout.padding = Padding{SpaceM, 0.0f};

        ctx.setTextAlign(importButton, TextAlign::End, TextAlign::Center);

        importIcon = ctx.createIcon(importButton, "plus");
        ctx.setIconSize(importIcon, IconSize);
        ctx.setIconColor(importIcon, ctx.theme().textMuted);
        fixed(ctx, importIcon, IconSize, IconSize);
    }
    ctx.setEnabled(importButton, false);
    ctx.setTooltip(importButton, "Import one asset into the current folder.");

    searchInput = ctx.createTextInput(toolbar, "", "Search assets...");
    auto searchLayout = ctx.layoutStyle(searchInput);
    searchLayout.padding = Padding{SpaceM, SpaceXs};
    searchLayout.minSize = Vec2{64.0f, ControlHeight};
    searchLayout.preferredSize = Vec2{0.0f, ControlHeight};
    searchLayout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    ctx.setEnabled(searchInput, false);

    std::vector<std::string> filterLabels{"All types"};
    filterTypes.clear();
    for (const auto &desc : assetEditorRegistry().all())
    {
        filterLabels.emplace_back(desc.pluralName);
        filterTypes.push_back(desc.type);
    }
    typeFilter = ctx.createComboBox(toolbar, filterLabels, 0);
    fixed(ctx, typeFilter, 108.0f, ControlHeight);
    ctx.layoutStyle(typeFilter).padding = Padding{SpaceM, SpaceXs};
    ctx.setEnabled(typeFilter, false);

    refreshButton = disabledIconButton(ctx, toolbar, "refresh", &navIcons[0]);
    ctx.setTooltip(refreshButton, "Refresh project assets and folders.");

    toolbarSeparator = ctx.createSeparator(panel);
    ctx.setSeparatorOrientation(toolbarSeparator, SeparatorOrientation::Horizontal);

    navigationBar = bar(ctx, panel, PanelHeaderHeight);
    backButton = disabledIconButton(ctx, navigationBar, "chevron-left", &navIcons[1]);
    forwardButton = disabledIconButton(ctx, navigationBar, "chevron-right", &navIcons[2]);
    upButton = disabledIconButton(ctx, navigationBar, "chevron-up", &navIcons[3]);
    ctx.setTooltip(backButton, "Previous folder");
    ctx.setTooltip(forwardButton, "Next folder");
    ctx.setTooltip(upButton, "Parent folder");

    breadcrumbs = ctx.createContainer(navigationBar);
    auto breadcrumbLayout = ctx.layoutStyle(breadcrumbs);
    breadcrumbLayout.mode = LayoutMode::Horizontal;
    breadcrumbLayout.verticalAlignment = Alignment::Center;
    breadcrumbLayout.clip = true;
    breadcrumbLayout.minSize = Vec2{0.0f, RowHeight};
    breadcrumbLayout.preferredSize = Vec2{0.0f, RowHeight};
    breadcrumbLayout.maxSize = Vec2{InfiniteLayoutSize, RowHeight};

    breadcrumbLabel = ctx.createLabel(breadcrumbs, "res://");
    ctx.style(breadcrumbLabel).all.text = ctx.theme().textMuted;
    ctx.setFontSlot(breadcrumbLabel, FontSlot::Monospace);

    errorLabel = ctx.createLabel(panel, "");
    auto errorLayout = ctx.layoutStyle(errorLabel);
    errorLayout.minSize = Vec2{0.0f, RowHeight};
    errorLayout.preferredSize = Vec2{0.0f, RowHeight};
    errorLayout.maxSize = Vec2{InfiniteLayoutSize, RowHeight};
    errorLayout.padding = Padding{SpaceM, 0.0f};
    errorLayout.clip = true;
    ctx.setVisible(errorLabel, false);

    actionBar = ctx.createContainer(panel);
    auto actionLayout = ctx.layoutStyle(actionBar);
    actionLayout.mode = LayoutMode::Vertical;
    actionLayout.horizontalAlignment = Alignment::Stretch;
    actionLayout.padding = Padding{SpaceM, SpaceXs};
    actionLayout.gap = SpaceXs;
    actionLayout.minSize = Vec2{0.0f, 56.0f};
    actionLayout.preferredSize = Vec2{0.0f, 56.0f};
    actionLayout.maxSize = Vec2{InfiniteLayoutSize, 56.0f};
    actionLayout.clip = true;

    moveRow = bar(ctx, actionBar, ControlHeight);
    ctx.layoutStyle(moveRow).padding = Padding{};
    moveLabel = ctx.createLabel(moveRow, "Move to");
    fixed(ctx, moveLabel, 72.0f, ControlHeight);

    moveDestination = ctx.createComboBox(moveRow, {}, -1);
    auto moveLayout = ctx.layoutStyle(moveDestination);
    moveLayout.minSize = Vec2{0.0f, ControlHeight};
    moveLayout.preferredSize = Vec2{0.0f, ControlHeight};
    moveLayout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    moveLayout.padding = Padding{SpaceM, SpaceXs};
    ctx.style(moveDestination).focusRing = FocusRingStyle{};
    ctx.style(moveDestination).focused.border = ctx.theme().focus;
    ctx.setVisible(moveRow, false);

    const NodeHandle actionButtons = bar(ctx, actionBar, ControlHeight);
    ctx.layoutStyle(actionButtons).padding = Padding{};
    actionWarning = flexibleLabel(ctx, actionButtons);
    ctx.setText(actionWarning, "Clears scene Undo/Redo.");

    actionCancel = ctx.createButton(actionButtons, "Cancel");
    fixed(ctx, actionCancel, 68.0f, ControlHeight);

    actionConfirm = ctx.createButton(actionButtons, "Move");
    fixed(ctx, actionConfirm, 76.0f, ControlHeight);

    styleButtonRole(ctx, actionCancel, ButtonRole::Ghost);
    styleButtonRole(ctx, actionConfirm, ButtonRole::Primary);
    for (NodeHandle button : {actionCancel, actionConfirm})
    {
        ctx.layoutStyle(button).padding = Padding{SpaceM, SpaceXs};
        ctx.style(button).focusRing = FocusRingStyle{};
        ctx.style(button).focused.border = ctx.theme().focus;
    }
    ctx.setVisible(actionBar, false);

    const NodeHandle split = ctx.createSplitContainer(panel, SplitOrientation::Horizontal, 0.22f);
    ctx.setSplitMinimumSizes(split, 160.0f, 240.0f);
    styleSplitter(ctx, split);
    ctx.style(split).all.background = Color::transparent();
    ctx.style(split).shadow = ShadowStyle{};
    folderSplit = split;

    const NodeHandle foldersPane = ctx.splitFirstPane(split);
    const NodeHandle assetsPane = ctx.splitSecondPane(split);
    fillPane(ctx, foldersPane);
    fillPane(ctx, assetsPane);

    folderTree = ctx.createTreeView(foldersPane);
    auto treeLayout = ctx.layoutStyle(folderTree);
    treeLayout.minSize = Vec2{};
    treeLayout.preferredSize = Vec2{};
    treeLayout.clip = true;
    ctx.setTreeViewDragEnabled(folderTree, false);
    ctx.setTreeViewMaxIndentWidth(folderTree, 64.0f);
    ctx.style(folderTree).shadow = ShadowStyle{};
    ctx.style(folderTree).all.indicator = ctx.theme().focus;

    assetScroll = ctx.createContainer(assetsPane);
    auto scrollLayout = ctx.layoutStyle(assetScroll);
    scrollLayout.mode = LayoutMode::Vertical;
    scrollLayout.horizontalAlignment = Alignment::Stretch;
    scrollLayout.padding = Padding{6.0f, 6.0f, 18.0f, 6.0f};
    scrollLayout.gap = 0.0f;
    scrollLayout.scrollY = true;
    scrollLayout.clip = true;

    grid = ctx.createContainer(assetScroll);
    auto gridLayout = ctx.layoutStyle(grid);
    gridLayout.mode = LayoutMode::Vertical;
    gridLayout.horizontalAlignment = Alignment::Stretch;
    gridLayout.gap = TileGap;
    gridLayout.padding = Padding{GridInset};
    gridLayout.fitContentY = true;

    emptyLabel = ctx.createLabel(assetScroll, "No project open.");
    ctx.style(emptyLabel).all.text = ctx.theme().textMuted;
    ctx.layoutStyle(emptyLabel).clip = true;
    applyTheme(ctx, *themeSpec, {});
}

void ContentBrowserPanel::applyTheme(Context &ctx, const EditorThemeSpec &spec, const EditorThemeTextures &textures)
{
    themeSpec = &spec;
    if (!ctx.isValid(panel))
        return;

    stylePanelFrame(ctx, panel, spec, textures);

    auto toolbarStyle = ctx.style(toolbar);
    toolbarStyle.all.background = spec.panelBgSecondary;
    toolbarStyle.all.gradient = spec.headerGradient;
    toolbarStyle.borderWidth = 0.0f;
    toolbarStyle.cornerRadius = 0.0f;
    toolbarStyle.shadow = ShadowStyle{};
    toolbarStyle.bevel = BevelStyle{spec.panelBevel.topEdge, Color::transparent(), Color::transparent()};

    ctx.setIconColor(titleIcon, spec.ornamentPrimary);

    std::string fullTitle;
    if (!spec.browserPrefix.empty())
        fullTitle.append(spec.browserPrefix);
    fullTitle.append("Content Browser");
    if (ctx.text(title) != fullTitle)
        ctx.setText(title, fullTitle);
    const float titleWidth = std::ceil(ctx.font(FontSlot::Secondary).measureText(fullTitle).x) + 18.0f;
    fixed(ctx, title, titleWidth, ControlHeight);
    ctx.style(title).all.text = spec.panelTitleText;

    styleButtonRole(ctx, createButton, ButtonRole::Neutral, spec);
    ctx.setIconColor(createIcon, spec.base.text);
    styleButtonRole(ctx, importButton, ButtonRole::Neutral, spec);
    ctx.setIconColor(importIcon, spec.base.text);

    styleInputField(ctx, searchInput, spec);
    styleInputField(ctx, typeFilter, spec);
    styleInputField(ctx, moveDestination, spec);

    for (const NodeHandle button : {refreshButton, backButton, forwardButton, upButton})
        styleGhostButton(ctx, button, spec);
    for (const NodeHandle icon : navIcons)
        ctx.setIconColor(icon, spec.base.textMuted);

    {
        auto sepStyle = ctx.style(toolbarSeparator);
        sepStyle.borderWidth = 1.0f;
        sepStyle.all.indicator = spec.base.border.withAlpha(spec.base.border.a * 0.70f);
        sepStyle.all.background = Color::transparent();
        sepStyle.all.border = Color::transparent();
    }

    auto navStyle = ctx.style(navigationBar);
    navStyle.all.background = spec.panelBgSecondary;
    navStyle.all.gradient = LinearGradient{};
    navStyle.borderWidth = 0.0f;
    navStyle.cornerRadius = 0.0f;
    navStyle.accentEdge = AccentEdgeStyle{spec.base.border, 1.0f, 0.0f, AccentEdgeSide::Bottom};

    if (ctx.isValid(breadcrumbLabel))
    {
        ctx.setFontSlot(breadcrumbLabel, FontSlot::Monospace);
        ctx.style(breadcrumbLabel).all.text = spec.base.textMuted;
    }
    ctx.style(errorLabel).all.text = spec.dangerColor;
    ctx.style(moveLabel).all.text = spec.base.textMuted;
    ctx.style(actionWarning).all.text = spec.base.textMuted;
    ctx.style(emptyLabel).all.text = spec.base.textMuted;

    styleButtonRole(ctx, actionCancel, ButtonRole::Ghost, spec);
    styleButtonRole(ctx, actionConfirm, ButtonRole::Primary, spec);
    styleSplitter(ctx, folderSplit, spec);

    auto treeStyle = ctx.style(folderTree);
    treeStyle.all.background = Color::transparent();
    treeStyle.all.gradient = LinearGradient{};
    treeStyle.all.border = Color::transparent();
    treeStyle.borderWidth = 0.0f;
    treeStyle.cornerRadius = 0.0f;
    treeStyle.bevel = BevelStyle{};
    treeStyle.shadow = ShadowStyle{};
    treeStyle.shadow = ShadowStyle{};
    treeStyle.all.indicator = spec.treeSelectionAccent;
    treeStyle.all.text = spec.base.text;

    for (const NodeHandle node : {assetScroll, grid})
    {
        auto s = ctx.style(node);
        s.all.background = Color::transparent();
        s.all.gradient = LinearGradient{};
        s.all.border = Color::transparent();
        s.borderWidth = 0.0f;
        s.bevel = BevelStyle{};
        s.surfaceTexture = SurfaceTextureStyle{};
        s.shadow = ShadowStyle{};
    }

    crumbPaths.clear();
    crumbsDirty = true;
    tilesDirty = true;
}

void ContentBrowserPanel::clearTiles(Context &ctx)
{
    renameInput = {};
    renameLabel = {};
    renameLocation = {};
    renameAsset = {};
    renameSourcePath.clear();
    for (NodeHandle row : rows)
    {
        ctx.destroyNode(row);
    }
    rows.clear();
    tiles.clear();
    columns = 0;
    tilesDirty = true;
}

void ContentBrowserPanel::bindProject(Context &ctx,
                                      const Project::Project *project,
                                      const Assets::AssetRegistry &registry)
{
    cancelAction(ctx);
    closeTileRename(ctx);
    pendingTileRenameAsset = {};
    deleteRequest = {};
    assetOpenRequest = {};
    actionError.clear();

    bound = true;
    catalogPending = false;
    history.clear();
    historyCursor = 0;
    searchText.clear();
    appliedType = 0;
    ctx.setText(searchInput, "");
    ctx.setComboBoxSelectedIndex(typeFilter, 0);

    for (NodeHandle node : crumbNodes)
        ctx.destroyNode(node);
    crumbNodes.clear();
    crumbs.clear();
    crumbPaths.clear();
    crumbWidths.clear();
    crumbsDirty = true;

    if (!ctx.isValid(breadcrumbLabel))
    {
        breadcrumbLabel = ctx.createLabel(breadcrumbs, "");
        ctx.style(breadcrumbLabel).all.text = ctx.theme().textMuted;
    }
    boundProject = project ? project->getProjectFilePath() : std::filesystem::path{};

    clearTiles(ctx);
    ctx.clearTreeView(folderTree);
    index = ContentBrowserIndex{};
    folderItems.clear();
    visible.clear();
    currentFolder = "res://";
    selectedAsset = {};
    selectedFolder.clear();
    lastFolderClick.clear();
    ctx.setTooltip(breadcrumbs, "");
    std::string error;

    if (project && index.rebuild(*project, registry, error))
    {
        rebuildTree(ctx, *project);
        showFolder(ctx, currentFolder);
    }
    else
    {
        ctx.setText(breadcrumbLabel, project ? "res://" : "No project");
        ctx.setText(emptyLabel, project ? "Assets are unavailable." : "No project open.");
        ctx.setVisible(emptyLabel, true);
        ctx.setVisible(grid, false);
    }

    ctx.setText(errorLabel, error);
    ctx.setTooltip(errorLabel, error);
    ctx.setVisible(errorLabel, !error.empty());
}

void ContentBrowserPanel::rebuildTree(Context &ctx, const Project::Project &project)
{
    const auto entries = index.entries();
    folderItems.assign(entries.size(), TreeViewItemId{});

    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const ContentBrowserEntry &entry = entries[i];
        if (!entry.folder)
            continue;

        TreeViewItemId parent{};
        if (const auto parentIndex = index.findFolder(entry.parent()))
        {
            parent = folderItems[*parentIndex];
        }

        std::string label = entry.path == "res://" ? project.getConfig().name : std::string(entry.name());
        if (label.empty())
            label = "Project";
        if (entry.missing)
            label += " (missing)";

        folderItems[i] = ctx.addTreeViewItem(folderTree, parent, label, static_cast<u64>(i));
        ctx.setTreeViewItemExpanded(folderTree, folderItems[i], entry.path == "res://" || entry.parent() == "res://");
    }
}

void ContentBrowserPanel::select(Context &ctx, std::size_t entryIndex)
{
    const auto entries = index.entries();
    if (entryIndex >= entries.size())
        return;

    const ContentBrowserEntry &entry = entries[entryIndex];
    selectedAsset = entry.folder ? Assets::AssetId{} : entry.assetId;
    selectedFolder = entry.folder ? entry.path : std::string{};
    styleSelection(ctx);
}

void ContentBrowserPanel::styleSelection(Context &ctx)
{
    const auto entries = index.entries();
    const EditorThemeSpec &spec = *themeSpec;
    const Theme &theme = spec.base;

    for (const Tile &tile : tiles)
    {
        if (tile.entry >= entries.size())
            continue;

        const ContentBrowserEntry &entry = entries[tile.entry];
        const bool selected = entry.folder ? selectedFolder == entry.path : selectedAsset == entry.assetId;
        const Color baseBorder = entry.missing ? spec.dangerColor : theme.border;

        auto style = ctx.style(tile.button);
        style.all.gradient = LinearGradient{};
        style.borderWidth = 1.0f;
        style.cornerRadius = theme.controlRadius;
        style.cornerStyle = spec.cornerStyle;
        style.bevel = spec.panelBevel;
        style.pressedOffsetY = 0.0f;
        style.normal.background = selected ? theme.accent.withAlpha(0.18f) : spec.panelBgSecondary;
        style.normal.border = selected ? theme.focus : baseBorder;
        style.hovered.background = selected ? theme.accent.withAlpha(0.26f) : theme.surfaceHovered;
        style.hovered.border = selected ? theme.focus : theme.borderStrong;
        style.active.background = theme.surfaceActive;
        style.active.border = theme.focus;
        style.focused.background = style.normal.background;
        style.focused.border = selected ? theme.focus : theme.borderStrong;
        style.shadow = selected ? spec.activeGlowShadow : ShadowStyle{};
    }
}

void ContentBrowserPanel::rebuildTiles(Context &ctx)
{
    const bool filtered = appliedType != 0 || searchText.find_first_not_of(" \t\r\n") != std::string::npos;
    const float tileHeight = filtered ? 112.0f : TileHeight;
    const float width = ctx.tree().rect(assetScroll).w - 24.0f - GridInset * 2.0f;
    if (!std::isfinite(width) || width <= 0.0f)
        return;

    const auto wanted =
        static_cast<std::size_t>(std::clamp(std::floor((width + TileGap) / (TileWidth + TileGap)), 1.0f, 256.0f));
    if (!tilesDirty && columns == wanted)
        return;

    // Keep a pressed tile intact until its release has been processed
    if (ctx.isValid(renameInput))
        return;
    for (const Tile &tile : tiles)
    {
        if (ctx.isActive(tile.button))
            return;
    }

    clearTiles(ctx);
    columns = wanted;
    const auto entries = index.entries();
    tiles.reserve(visible.size());
    NodeHandle row{};

    for (std::size_t i = 0; i < visible.size(); ++i)
    {
        const std::size_t entryIndex = visible[i];
        if (entryIndex >= entries.size())
            break;

        const ContentBrowserEntry &entry = entries[entryIndex];

        if (i % columns == 0)
        {
            row = ctx.createContainer(grid);
            rows.push_back(row);

            auto layout = ctx.layoutStyle(row);
            layout.mode = LayoutMode::Horizontal;
            layout.verticalAlignment = Alignment::Center;
            layout.gap = TileGap;
            layout.minSize = Vec2{0.0f, tileHeight};
            layout.preferredSize = Vec2{0.0f, tileHeight};
            layout.maxSize = Vec2{InfiniteLayoutSize, tileHeight};
        }

        const NodeHandle button = ctx.createButton(row, "");
        fixed(ctx, button, TileWidth, tileHeight);

        auto layout = ctx.layoutStyle(button);
        layout.mode = LayoutMode::Vertical;
        layout.horizontalAlignment = Alignment::Center;
        layout.verticalAlignment = Alignment::Center;
        layout.padding = Padding{6.0f};
        layout.gap = 4.0f;
        layout.clip = true;

        auto style = ctx.style(button);
        style.cornerRadius = ctx.theme().smallRadius;
        style.shadow = ShadowStyle{};
        style.hovered.background = ctx.theme().surfaceHovered;
        style.active.background = ctx.theme().surfaceActive;

        if (const Color typeColor = assetTypeColor(entry, *themeSpec); !typeColor.isTransparent())
        {
            AccentEdgeStyle strip;
            strip.color = typeColor;
            strip.width = 2.0f;
            strip.inset = SpaceM;
            strip.side = AccentEdgeSide::Bottom;
            style.accentEdge = strip;
        }

        const NodeHandle icon = ctx.createIcon(button, entryIcon(entry));
        ctx.setIconSize(icon, TileIconSize);
        if (!entry.folder || entry.missing)
        {
            ctx.setIconColor(icon, ctx.theme().textMuted);
        }

        const NodeHandle label = ctx.createLabel(button, caption(ctx, entry.name(), TileWidth - 12.0f));
        fixed(ctx, label, TileWidth - 12.0f, 22.0f);
        ctx.layoutStyle(label).clip = true;
        ctx.setTextAlign(label, TextAlign::Center, TextAlign::Center);
        ctx.style(label).all.text = entry.missing ? ctx.theme().textMuted : ctx.theme().text;

        NodeHandle location{};
        if (filtered)
        {
            std::string_view relative = entry.parent();
            relative.remove_prefix(currentFolder.size());
            if (relative.empty())
                relative = ".";

            location = ctx.createLabel(button, caption(ctx, relative, TileWidth - 12.0f));
            fixed(ctx, location, TileWidth - 12.0f, 22.0f);
            ctx.layoutStyle(location).clip = true;
            ctx.setTextAlign(location, TextAlign::Center, TextAlign::Center);
            ctx.style(location).all.text = ctx.theme().textMuted;
        }

        std::string tooltip = entry.missing ? "Missing | " : "";
        tooltip += entry.folder ? "Folder" : std::string(Assets::assetTypeName(entry.type));
        tooltip += " | " + entry.path;
        ctx.setTooltip(button, tooltip);

        tiles.push_back(Tile{button, label, location, entryIndex});
    }

    tilesDirty = false;
    styleSelection(ctx);
}

} // namespace Cthulhu::Editor
