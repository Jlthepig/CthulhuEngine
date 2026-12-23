#include "assetEditorWindow.hpp"

#include <algorithm>
#include <cmath>

#include "assetEditorRegistry.hpp"
#include "assetRegistry.hpp"
#include "editorMetrics.hpp"
#include "editorPanels.hpp"
#include "engine.hpp"
#include "session.hpp"
#include "window.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
namespace
{
constexpr float TabMinWidth = 112.0f;
constexpr float TabMaxWidth = 220.0f;
constexpr float TabHeight = SceneTabHeight;
constexpr float TabGap = 1.0f;
constexpr std::string_view DirtyDot = " \xE2\x80\xA2";

void styleFlatTabButton(Context &ctx, NodeHandle button)
{
    auto style = ctx.style(button);
    style.all.background = Color::transparent();
    style.all.gradient = LinearGradient{};
    style.all.border = Color::transparent();
    style.borderWidth = 0.0f;
    style.cornerRadius = 0.0f;
    style.bevel = BevelStyle{};
    style.shadow = ShadowStyle{};
    style.focusRing = FocusRingStyle{};
    style.pressedOffsetY = 0.0f;
}
} // namespace

bool AssetEditorWindow::openAsset(const Core::Window &parent,
                                  const std::filesystem::path &resources,
                                  Engine &engine,
                                  Assets::AssetId id,
                                  EditorThemeId theme,
                                  std::string &error)
{
    if (const auto existing = findTab(id))
    {
        selectTab(*existing);
        if (window)
            window->focus();
        return true;
    }

    const auto *record = engine.getAssetManager().getRegistry().findById(id);
    if (!record || record->missing)
    {
        error = "Asset is unavailable or missing.";
        return false;
    }

    auto editor = assetEditorRegistry().createEditor(record->type, id, record->path);
    if (!editor)
    {
        error = "No editor is registered for this asset type.";
        return false;
    }

    if (!editor->load(engine, error))
        return false;

    if (!ensureWindow(parent, resources, theme))
    {
        error = "Could not open the Asset Editor window.";
        return false;
    }

    auto &ctx = ui->context();
    const EditorThemeSpec &spec = ui->themeSpec();
    const auto *desc = assetEditorRegistry().find(record->type);
    const std::string_view iconName = (desc && !desc->icon.empty()) ? desc->icon : std::string_view{"file"};

    Tab tab;
    tab.id = id;
    tab.editor = std::move(editor);

    tab.tabRoot = ctx.createContainer(tabBar);
    auto rootLayout = ctx.layoutStyle(tab.tabRoot);
    rootLayout.mode = LayoutMode::Horizontal;
    rootLayout.verticalAlignment = Alignment::Stretch;
    rootLayout.minSize = Vec2{TabMinWidth, TabHeight};
    rootLayout.preferredSize = Vec2{148.0f, TabHeight};
    rootLayout.maxSize = Vec2{TabMaxWidth, TabHeight};
    rootLayout.gap = 0.0f;

    tab.tabButton = ctx.createButton(tab.tabRoot, "");
    auto btnLayout = ctx.layoutStyle(tab.tabButton);
    btnLayout.mode = LayoutMode::Horizontal;
    btnLayout.horizontalAlignment = Alignment::Start;
    btnLayout.verticalAlignment = Alignment::Center;
    btnLayout.padding = Padding{SpaceM, 0.0f, SpaceXs, 0.0f};
    btnLayout.gap = SpaceS;
    btnLayout.minSize = Vec2{0.0f, TabHeight};
    btnLayout.preferredSize = Vec2{0.0f, TabHeight};
    btnLayout.maxSize = Vec2{InfiniteLayoutSize, TabHeight};
    btnLayout.clip = true;

    tab.tabIcon = ctx.createIcon(tab.tabButton, iconName);
    ctx.setIconSize(tab.tabIcon, IconSize);
    ctx.layoutStyle(tab.tabIcon).minSize = Vec2{IconSize, IconSize};
    ctx.layoutStyle(tab.tabIcon).preferredSize = Vec2{IconSize, IconSize};
    ctx.layoutStyle(tab.tabIcon).maxSize = Vec2{IconSize, IconSize};

    tab.tabLabel = ctx.createLabel(tab.tabButton, tab.editor->title());
    ctx.setTextAlign(tab.tabLabel, TextAlign::Start, TextAlign::Center);
    ctx.layoutStyle(tab.tabLabel).preferredSize = Vec2{0.0f, TabHeight};

    tab.tabClose = ctx.createButton(tab.tabRoot, "");
    auto closeLayout = ctx.layoutStyle(tab.tabClose);
    closeLayout.mode = LayoutMode::Horizontal;
    closeLayout.horizontalAlignment = Alignment::Center;
    closeLayout.verticalAlignment = Alignment::Center;
    closeLayout.minSize = Vec2{IconButtonSize, TabHeight};
    closeLayout.preferredSize = Vec2{IconButtonSize, TabHeight};
    closeLayout.maxSize = Vec2{IconButtonSize, TabHeight};
    ctx.setTooltip(tab.tabClose, "Close tab (Ctrl+W)");

    tab.tabCloseIcon = ctx.createIcon(tab.tabClose, "close");
    ctx.setIconSize(tab.tabCloseIcon, 12.0f);

    tab.page = ctx.createContainer(bodyHost);
    auto pageLayout = ctx.layoutStyle(tab.page);
    pageLayout.mode = LayoutMode::Horizontal;
    pageLayout.verticalAlignment = Alignment::Stretch;
    pageLayout.minSize = Vec2{0.0f, 0.0f};
    pageLayout.preferredSize = Vec2{0.0f, 0.0f};
    pageLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};

    tab.editor->build(ctx, tab.page);
    tab.editor->applyTheme(ctx, spec);

    ctx.style(tab.page).all.background = Color::transparent();
    ctx.style(tab.page).all.border = Color::transparent();
    ctx.style(tab.page).borderWidth = 0.0f;

    tabs.push_back(std::move(tab));
    selectTab(tabs.size() - 1);
    showNotice("");
    window->focus();
    return true;
}

bool AssetEditorWindow::ensureWindow(const Core::Window &parent,
                                     const std::filesystem::path &resources,
                                     EditorThemeId theme)
{
    if (window)
        return true;

    Core::WindowConfig config;
    config.resolution = {1160.0f, 700.0f};
    config.minimumSize = {720, 440};
    config.visible = false;

    GLFWwindow *previous = glfwGetCurrentContext();
    auto *created = Core::Window::createWindow(config, "Asset Editor", &parent);
    if (!created)
        return false;

    ui.emplace();
    if (!ui->init(created->getWindow(), resources, theme))
    {
        ui.reset();
        glfwMakeContextCurrent(previous);
        Core::Window::destroyWindow(created);
        return false;
    }

    window = created;
    buildChrome();
    applyWindowTheme();
    glfwMakeContextCurrent(previous);
    window->show();
    return true;
}

void AssetEditorWindow::buildChrome()
{
    auto &ctx = ui->context();
    const auto root = ctx.ensureRoot();
    ctx.layoutStyle(root).mode = LayoutMode::Stack;
    ctx.layoutStyle(root).horizontalAlignment = Alignment::Stretch;
    ctx.layoutStyle(root).verticalAlignment = Alignment::Stretch;

    contentRoot = ctx.createContainer(root);
    auto rootLayout = ctx.layoutStyle(contentRoot);
    rootLayout.mode = LayoutMode::Vertical;
    rootLayout.horizontalAlignment = Alignment::Stretch;
    rootLayout.gap = 0.0f;

    tabBar = ctx.createContainer(contentRoot);
    auto tabBarLayout = ctx.layoutStyle(tabBar);
    tabBarLayout.mode = LayoutMode::Horizontal;
    tabBarLayout.verticalAlignment = Alignment::Stretch;
    tabBarLayout.minSize = Vec2{0.0f, TabHeight};
    tabBarLayout.preferredSize = Vec2{0.0f, TabHeight};
    tabBarLayout.maxSize = Vec2{InfiniteLayoutSize, TabHeight};
    tabBarLayout.gap = TabGap;
    tabBarLayout.clip = true;

    toolbar = ctx.createContainer(contentRoot);
    auto toolLayout = ctx.layoutStyle(toolbar);
    toolLayout.mode = LayoutMode::Horizontal;
    toolLayout.verticalAlignment = Alignment::Center;
    toolLayout.padding = Padding{SpaceL, 0.0f};
    toolLayout.gap = SpaceM;
    toolLayout.minSize = Vec2{0.0f, ToolbarHeight};
    toolLayout.preferredSize = Vec2{0.0f, ToolbarHeight};
    toolLayout.maxSize = Vec2{InfiniteLayoutSize, ToolbarHeight};

    saveButton = ctx.createButton(toolbar, "Save");
    {
        auto layout = ctx.layoutStyle(saveButton);
        layout.mode = LayoutMode::Horizontal;
        layout.horizontalAlignment = Alignment::Start;
        layout.verticalAlignment = Alignment::Center;
        layout.padding = Padding{SpaceM, 0.0f};
        layout.minSize = Vec2{76.0f, ControlHeight};
        layout.preferredSize = Vec2{76.0f, ControlHeight};
        layout.maxSize = Vec2{76.0f, ControlHeight};
        ctx.setTextAlign(saveButton, TextAlign::End, TextAlign::Center);
        saveIcon = ctx.createIcon(saveButton, "save");
        ctx.setIconSize(saveIcon, IconSize);
        ctx.layoutStyle(saveIcon).minSize = Vec2{IconSize, IconSize};
        ctx.layoutStyle(saveIcon).preferredSize = Vec2{IconSize, IconSize};
        ctx.layoutStyle(saveIcon).maxSize = Vec2{IconSize, IconSize};
        ctx.setTooltip(saveButton, "Save asset to disk (Ctrl+S)");
    }

    revertButton = ctx.createButton(toolbar, "Revert");
    {
        auto layout = ctx.layoutStyle(revertButton);
        layout.minSize = Vec2{76.0f, ControlHeight};
        layout.preferredSize = Vec2{76.0f, ControlHeight};
        layout.maxSize = Vec2{76.0f, ControlHeight};
        ctx.setTooltip(revertButton, "Discard unsaved changes and reload from disk");
    }

    browseButton = ctx.createButton(toolbar, "Show in Browser");
    {
        auto layout = ctx.layoutStyle(browseButton);
        layout.mode = LayoutMode::Horizontal;
        layout.horizontalAlignment = Alignment::Start;
        layout.verticalAlignment = Alignment::Center;
        layout.padding = Padding{SpaceM, 0.0f};
        layout.minSize = Vec2{150.0f, ControlHeight};
        layout.preferredSize = Vec2{150.0f, ControlHeight};
        layout.maxSize = Vec2{150.0f, ControlHeight};
        ctx.setTextAlign(browseButton, TextAlign::End, TextAlign::Center);
        browseIcon = ctx.createIcon(browseButton, "search");
        ctx.setIconSize(browseIcon, IconSize);
        ctx.layoutStyle(browseIcon).minSize = Vec2{IconSize, IconSize};
        ctx.layoutStyle(browseIcon).preferredSize = Vec2{IconSize, IconSize};
        ctx.layoutStyle(browseIcon).maxSize = Vec2{IconSize, IconSize};
        ctx.setTooltip(browseButton, "Reveal this asset in the Content Browser");
    }

    const NodeHandle pathHost = ctx.createContainer(toolbar);
    auto pathHostLayout = ctx.layoutStyle(pathHost);
    pathHostLayout.mode = LayoutMode::Stack;
    pathHostLayout.horizontalAlignment = Alignment::Stretch;
    pathHostLayout.verticalAlignment = Alignment::Stretch;
    pathHostLayout.minSize = Vec2{0.0f, RowHeight};
    pathHostLayout.preferredSize = Vec2{0.0f, RowHeight};
    pathHostLayout.maxSize = Vec2{InfiniteLayoutSize, RowHeight};
    pathHostLayout.clip = true;

    pathLabel = ctx.createLabel(pathHost, "");
    ctx.setFontSlot(pathLabel, FontSlot::Monospace);
    ctx.setTextAlign(pathLabel, TextAlign::End, TextAlign::Center);

    toolbarSeparator = ctx.createSeparator(contentRoot);
    ctx.setSeparatorOrientation(toolbarSeparator, SeparatorOrientation::Horizontal);

    noticeBar = ctx.createPanel(contentRoot);
    auto noticeBarLayout = ctx.layoutStyle(noticeBar);
    noticeBarLayout.mode = LayoutMode::Horizontal;
    noticeBarLayout.verticalAlignment = Alignment::Center;
    noticeBarLayout.padding = Padding{SpaceL, SpaceXs};
    noticeBarLayout.minSize = Vec2{0.0f, RowHeight + SpaceS};
    noticeBarLayout.preferredSize = Vec2{0.0f, RowHeight + SpaceS};
    noticeBarLayout.maxSize = Vec2{InfiniteLayoutSize, RowHeight + SpaceS};

    noticeLabel = ctx.createLabel(noticeBar, "");
    ctx.layoutStyle(noticeLabel).preferredSize = Vec2{0.0f, RowHeight};
    ctx.layoutStyle(noticeLabel).maxSize = Vec2{InfiniteLayoutSize, RowHeight};
    ctx.layoutStyle(noticeLabel).clip = true;
    ctx.setVisible(noticeBar, false);

    bodyHost = ctx.createContainer(contentRoot);
    auto bodyLayout = ctx.layoutStyle(bodyHost);
    bodyLayout.mode = LayoutMode::Stack;
    bodyLayout.horizontalAlignment = Alignment::Stretch;
    bodyLayout.verticalAlignment = Alignment::Stretch;
    bodyLayout.minSize = Vec2{0.0f, 0.0f};
    bodyLayout.preferredSize = Vec2{0.0f, 0.0f};
    bodyLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};

    dialog.build(ctx, root, contentRoot, 480.0f);
}

void AssetEditorWindow::applyTheme(EditorThemeId theme)
{
    if (!window || !ui)
        return;

    GLFWwindow *native = window->getWindow();
    GLFWwindow *previous = glfwGetCurrentContext();
    glfwMakeContextCurrent(native);
    ui->applyTheme(theme);
    applyWindowTheme();
    glfwMakeContextCurrent(previous);
}

void AssetEditorWindow::applyWindowTheme()
{
    if (!ui)
        return;

    auto &ctx = ui->context();
    const EditorThemeSpec &spec = ui->themeSpec();

    auto makeTransparent = [&](NodeHandle n) {
        if (!ctx.isValid(n))
            return;
        auto s = ctx.style(n);
        s.all.background = Color::transparent();
        s.all.border = Color::transparent();
        s.borderWidth = 0.0f;
        s.shadow = ShadowStyle{};
    };
    makeTransparent(ctx.root());
    makeTransparent(contentRoot);
    makeTransparent(bodyHost);
    for (const auto &tab : tabs)
        makeTransparent(tab.page);

    auto tabBarStyle = ctx.style(tabBar);
    tabBarStyle.all.background = spec.panelBgSecondary;
    tabBarStyle.borderWidth = 0.0f;
    tabBarStyle.accentEdge = AccentEdgeStyle{spec.base.border, 1.0f, 0.0f, AccentEdgeSide::Bottom};

    auto toolbarStyle = ctx.style(toolbar);
    toolbarStyle.all.background = spec.panelBgSecondary;
    toolbarStyle.borderWidth = 0.0f;

    styleButtonRole(ctx, saveButton, ButtonRole::Primary, spec);
    ctx.setIconColor(saveIcon, spec.base.text);
    styleButtonRole(ctx, revertButton, ButtonRole::Ghost, spec);
    styleButtonRole(ctx, browseButton, ButtonRole::Ghost, spec);
    ctx.setIconColor(browseIcon, spec.base.textMuted);
    ctx.style(pathLabel).all.text = spec.base.textMuted;

    ctx.style(toolbarSeparator).all.background = spec.base.border;
    ctx.style(toolbarSeparator).all.border = spec.base.border;

    auto noticeStyle = ctx.style(noticeBar);
    noticeStyle.all.background = spec.panelBgSecondary;
    noticeStyle.borderWidth = 0.0f;
    noticeStyle.cornerRadius = 0.0f;
    noticeStyle.shadow = ShadowStyle{};
    ctx.style(noticeLabel).all.text = noticeIsError ? spec.dangerColor : spec.base.textMuted;

    dialog.applyTheme(ctx, spec);
    for (auto &tab : tabs)
        tab.editor->applyTheme(ctx, spec);
    styleTabs();
}

void AssetEditorWindow::styleTabs()
{
    if (!ui)
        return;

    auto &ctx = ui->context();
    const EditorThemeSpec &spec = ui->themeSpec();
    const Theme &theme = spec.base;

    for (std::size_t i = 0; i < tabs.size(); ++i)
    {
        auto &tab = tabs[i];
        const bool selected = i == activeTab;
        const bool dirty = tab.editor->isDirty();
        tab.lastDirty = dirty;

        std::string label(tab.editor->title());
        if (dirty)
            label.append(DirtyDot);
        if (ctx.text(tab.tabLabel) != label)
            ctx.setText(tab.tabLabel, label);
        ctx.setTooltip(tab.tabButton, tab.editor->assetPath());

        const float width = std::clamp(
            std::ceil(ctx.font().measureText(label).x) + SpaceM + IconSize + SpaceS + SpaceXs + IconButtonSize + 12.0f,
            TabMinWidth,
            TabMaxWidth);
        ctx.layoutStyle(tab.tabRoot).preferredSize = Vec2{width, TabHeight};

        const bool hovered = ctx.isHovered(tab.tabButton) || ctx.isHovered(tab.tabClose);
        const bool closeHovered = ctx.isHovered(tab.tabClose);
        Color background = Color::transparent();
        if (selected)
            background = hovered ? theme.surfaceHovered : theme.surfaceRaised;
        else if (ctx.isPressed(tab.tabButton))
            background = theme.surfaceActive;
        else if (hovered)
            background = theme.surfaceHovered.withAlpha(0.65f);
        auto rootStyle = ctx.style(tab.tabRoot);
        rootStyle.all.background = background;
        rootStyle.all.gradient = LinearGradient{};
        rootStyle.all.border = Color::transparent();
        rootStyle.borderWidth = 0.0f;
        rootStyle.bevel = BevelStyle{};
        rootStyle.shadow = ShadowStyle{};
        rootStyle.cornerRadius = selected ? theme.smallRadius : 0.0f;
        rootStyle.cornerStyle = spec.cornerStyle;
        AccentEdgeStyle edge;
        if (selected)
        {
            const auto *desc = assetEditorRegistry().find(tab.editor->assetType());
            edge.color = desc ? desc->accentColor : theme.focus;
            edge.width = 2.0f;
            edge.side = AccentEdgeSide::Top;
        }
        rootStyle.accentEdge = edge;
        styleFlatTabButton(ctx, tab.tabButton);
        ctx.style(tab.tabLabel).all.text = (selected || hovered) ? theme.text : theme.textMuted;
        styleFlatTabButton(ctx, tab.tabClose);
        ctx.setIconColor(tab.tabIcon, (selected || hovered) ? theme.text : theme.textMuted);
        ctx.setIconColor(tab.tabCloseIcon, closeHovered ? theme.text : theme.textMuted);
    }
}

void AssetEditorWindow::selectTab(std::size_t index)
{
    if (tabs.empty())
        return;

    activeTab = std::min(index, tabs.size() - 1);
    auto &ctx = ui->context();
    for (std::size_t i = 0; i < tabs.size(); ++i)
        ctx.setVisible(tabs[i].page, i == activeTab);

    ctx.setText(pathLabel, tabs[activeTab].editor->assetPath());
    ctx.setTooltip(pathLabel, tabs[activeTab].editor->assetPath());
    styleTabs();
    updateWindowTitle();
}

void AssetEditorWindow::removeTab(std::size_t index)
{
    if (index >= tabs.size() || !ui)
        return;

    auto &ctx = ui->context();
    ctx.destroyNode(tabs[index].tabRoot);
    ctx.destroyNode(tabs[index].page);
    tabs.erase(tabs.begin() + static_cast<std::ptrdiff_t>(index));

    if (tabs.empty())
    {
        activeTab = 0;
        return;
    }

    if (activeTab >= tabs.size())
        activeTab = tabs.size() - 1;
    else if (index < activeTab)
        --activeTab;

    selectTab(activeTab);
}

bool AssetEditorWindow::saveTab(std::size_t index, Engine &engine, Scribe::Session &session, std::string &error)
{
    if (index >= tabs.size() || !ui)
        return false;

    auto &tab = tabs[index];
    if (tab.missing)
    {
        error = "Source asset file is missing on disk.";
        return false;
    }

    auto &ctx = ui->context();
    ctx.clearFocus(); // Commit any active text/numeric input before reading values.
    if (!tab.editor->save(ctx, engine, session, error))
        return false;

    styleTabs();
    updateWindowTitle();
    return true;
}

void AssetEditorWindow::showNotice(std::string_view text, bool isError)
{
    noticeText.assign(text);
    noticeIsError = isError;
    if (!ui)
        return;

    auto &ctx = ui->context();
    ctx.setText(noticeLabel, noticeText);
    ctx.setTooltip(noticeLabel, noticeText);
    ctx.style(noticeLabel).all.text = noticeIsError ? ui->themeSpec().dangerColor : ui->themeSpec().base.textMuted;
    ctx.setVisible(noticeBar, !noticeText.empty());
}

void AssetEditorWindow::updateWindowTitle()
{
    if (!window || tabs.empty())
        return;

    const auto &tab = tabs[activeTab];
    std::string title(tab.editor->title());
    if (tab.editor->isDirty())
        title += " *";
    title += " - Asset Editor";

    if (title != lastWindowTitle)
    {
        lastWindowTitle = title;
        glfwSetWindowTitle(window->getWindow(), lastWindowTitle.c_str());
    }
}

void AssetEditorWindow::syncWithRegistry(const Assets::AssetRegistry &registry)
{
    if (!window || !ui || tabs.empty())
        return;

    bool changed = false;
    for (std::size_t i = tabs.size(); i-- > 0;)
    {
        auto &tab = tabs[i];
        const auto *record = registry.findById(tab.id);
        if (!record || record->missing)
        {
            if (!tab.editor->isDirty())
            {
                removeTab(i);
                changed = true;
            }
            else
            {
                tab.missing = true;
                changed = true;
            }
            continue;
        }

        tab.missing = false;
        if (tab.editor->assetPath() != record->path)
        {
            tab.editor->onAssetMoved(record->path);
            changed = true;
        }
    }

    if (tabs.empty())
    {
        close();
        return;
    }

    if (changed)
    {
        auto &ctx = ui->context();
        ctx.setText(pathLabel, tabs[activeTab].editor->assetPath());
        ctx.setTooltip(pathLabel, tabs[activeTab].editor->assetPath());
        styleTabs();
        updateWindowTitle();
    }
}

bool AssetEditorWindow::hasUnsavedAsset(Assets::AssetId id) const noexcept
{
    const auto index = findTab(id);
    return index && tabs[*index].editor->isDirty();
}

Assets::AssetId AssetEditorWindow::takeBrowseRequest()
{
    const auto request = browseRequest;
    browseRequest = {};
    return request;
}

bool AssetEditorWindow::deferQuit()
{
    if (!window || !anyDirty())
        return false;

    quitDeferred = true;
    closeWindowPending = !closingWindow;
    window->focus();
    return true;
}

void AssetEditorWindow::close()
{
    if (!window)
        return;

    GLFWwindow *native = window->getWindow();
    GLFWwindow *previous = glfwGetCurrentContext();
    glfwMakeContextCurrent(native);

    tabs.clear();
    activeTab = 0;
    closingTabIndex.reset();
    closingWindow = false;
    closeWindowPending = false;
    quitDeferred = false;
    noticeText.clear();
    noticeIsError = false;
    lastWindowTitle.clear();

    ui->shutdown();
    ui.reset();
    glfwMakeContextCurrent(previous == native ? nullptr : previous);
    Core::Window::destroyWindow(window);
    window = nullptr;
}

void AssetEditorWindow::frame(Engine &engine, Scribe::Session &session)
{
    if (!window || !ui)
        return;

    if (tabs.empty())
    {
        close();
        return;
    }

    GLFWwindow *native = window->getWindow();
    if (window->shouldClose())
    {
        glfwSetWindowShouldClose(native, GLFW_FALSE);
        closeWindowPending = true;
        window->focus();
    }

    int width = 0, height = 0;
    glfwGetFramebufferSize(native, &width, &height);
    if (glfwGetWindowAttrib(native, GLFW_ICONIFIED) || width <= 0 || height <= 0)
        return;

    GLFWwindow *previous = glfwGetCurrentContext();
    glfwMakeContextCurrent(native);
    if (glfwGetCurrentContext() != native)
    {
        glfwMakeContextCurrent(previous);
        return;
    }

    const auto *project = engine.getProject();
    const bool playing = engine.isPlaying();
    const bool canEdit = project && engine.getWorldMode() == WorldMode::Edit && !session.transformEditActive();
    const bool focused = glfwGetWindowAttrib(native, GLFW_FOCUSED) == GLFW_TRUE;
    auto &ctx = ui->context();
    (void)ui->beginFrame(engine.getDeltaTime(), !focused);

    bool finishWindowClose = false;

    if (closeWindowPending)
    {
        closeWindowPending = false;
        if (anyDirty())
        {
            closingWindow = true;
            closingTabIndex.reset();
            dialog.show(ctx,
                        "Save asset changes before closing?",
                        "One or more open assets have unsaved changes.",
                        "Save All",
                        "Discard",
                        "Cancel",
                        ButtonRole::Primary,
                        ButtonRole::Destructive);
        }
        else
        {
            finishWindowClose = true;
        }
    }
    else if (dialog.isOpen(ctx))
    {
        dialog.setPrimaryEnabled(ctx, canEdit);
        const auto choice = dialog.pollChoice(ctx);
        if (choice == DialogChoice::Cancel)
        {
            dialog.hide(ctx);
            closingTabIndex.reset();
            if (closingWindow)
                quitDeferred = false;
            closingWindow = false;
        }
        else if (choice == DialogChoice::Secondary)
        {
            dialog.hide(ctx);
            if (closingWindow)
            {
                finishWindowClose = true;
            }
            else if (closingTabIndex)
            {
                removeTab(*closingTabIndex);
                closingTabIndex.reset();
                if (tabs.empty())
                    finishWindowClose = true;
            }
            closingWindow = false;
        }
        else if (choice == DialogChoice::Primary && canEdit)
        {
            std::string error;
            bool allSaved = true;
            if (closingWindow)
            {
                for (std::size_t i = 0; i < tabs.size(); ++i)
                {
                    if (tabs[i].editor->isDirty() && !saveTab(i, engine, session, error))
                    {
                        allSaved = false;
                        break;
                    }
                }
                if (allSaved)
                {
                    dialog.hide(ctx);
                    finishWindowClose = true;
                    closingWindow = false;
                }
                else
                {
                    dialog.setError(ctx, error);
                }
            }
            else if (closingTabIndex)
            {
                if (saveTab(*closingTabIndex, engine, session, error))
                {
                    dialog.hide(ctx);
                    removeTab(*closingTabIndex);
                    closingTabIndex.reset();
                    if (tabs.empty())
                        finishWindowClose = true;
                }
                else
                {
                    dialog.setError(ctx, error);
                }
            }
        }
    }
    else
    {
        updateToolbar(engine, session, canEdit);
        if (tabs.empty())
            finishWindowClose = true;
        else
            tabs[activeTab].editor->update(ctx, engine, session, canEdit && !tabs[activeTab].missing);
    }

    if (finishWindowClose)
    {
        const bool quit = quitDeferred;
        ctx.endFrame();
        glfwMakeContextCurrent(previous);
        close();
        if (quit && engine.getWindow() && engine.getWindow()->getWindow())
            glfwSetWindowShouldClose(engine.getWindow()->getWindow(), GLFW_TRUE);
        return;
    }

    if (!tabs.empty())
    {
        styleTabs();
        updateWindowTitle();
        const auto &active = tabs[activeTab];
        const bool dirtyNow = active.editor->isDirty();
        if (dirtyNow != active.lastDirty)
        {
            styleTabs();
            updateWindowTitle();
        }

        if (active.missing)
            showNotice("Source asset file is missing on disk.", true);
        else if (playing)
            showNotice("Read-only during Play mode.", false);
        else if (!noticeIsError)
            showNotice("");
    }

    const auto background = ctx.theme().background;
    glClearColor(background.r, background.g, background.b, background.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    ctx.resolvePendingLayout();

    if (!tabs.empty())
    {
        tabs[activeTab].editor->renderViewport(*ui, engine, width, height);
    }

    ui->endFrame();
    glfwSwapBuffers(native);
    glfwMakeContextCurrent(previous);
}

void AssetEditorWindow::updateToolbar(Engine &engine, Scribe::Session &session, bool canEdit)
{
    if (tabs.empty() || !ui)
        return;

    auto &ctx = ui->context();
    bool ctrlSave = false;
    bool ctrlClose = false;
    for (const auto &event : ctx.input().events)
    {
        if (event.type != InputEventType::Key || event.action != KeyAction::Press)
            continue;
        if (event.modifiers.ctrl && !event.modifiers.alt && !event.modifiers.shift)
        {
            if (event.key == Key::S)
                ctrlSave = true;
            else if (event.key == Key::W)
                ctrlClose = true;
        }
    }

    // Tab clicks & close buttons
    std::optional<std::size_t> requestClose;
    for (std::size_t i = 0; i < tabs.size(); ++i)
    {
        if (ctx.isClicked(tabs[i].tabClose))
        {
            requestClose = i;
            break;
        }
        if (ctx.isClicked(tabs[i].tabButton))
        {
            selectTab(i);
            showNotice("");
            break;
        }
    }
    if (!requestClose && ctrlClose)
        requestClose = activeTab;

    if (requestClose)
    {
        const std::size_t idx = *requestClose;
        if (tabs[idx].editor->isDirty())
        {
            selectTab(idx);
            closingTabIndex = idx;
            closingWindow = false;
            dialog.show(ctx,
                        "Save changes to " + std::string(tabs[idx].editor->title()) + "?",
                        "This asset has unsaved changes.",
                        "Save",
                        "Discard",
                        "Cancel",
                        ButtonRole::Primary,
                        ButtonRole::Destructive);
        }
        else
        {
            removeTab(idx);
        }
        return;
    }

    auto &active = tabs[activeTab];
    const bool dirty = active.editor->isDirty();
    const bool writable = canEdit && !active.missing;
    const bool canSave = writable && dirty;
    const bool canBrowse = !active.missing;
    const Theme &theme = ui->themeSpec().base;
    ctx.setEnabled(saveButton, canSave);
    ctx.setIconColor(saveIcon, canSave ? theme.text : theme.textDisabled);
    ctx.setEnabled(revertButton, canSave);
    ctx.setEnabled(browseButton, canBrowse);
    ctx.setIconColor(browseIcon, canBrowse ? theme.textMuted : theme.textDisabled);

    if (writable && (ctx.isClicked(saveButton) || (ctrlSave && dirty)))
    {
        std::string error;
        if (saveTab(activeTab, engine, session, error))
            showNotice("Saved.", false);
        else
            showNotice(error, true);
    }
    else if (writable && dirty && ctx.isClicked(revertButton))
    {
        ctx.clearFocus();
        std::string error;
        if (active.editor->revert(ctx, engine, error))
        {
            styleTabs();
            updateWindowTitle();
            showNotice("Reverted to saved file.", false);
        }
        else
        {
            showNotice(error, true);
        }
    }
    else if (!active.missing && ctx.isClicked(browseButton))
    {
        browseRequest = active.id;
    }
}

std::optional<std::size_t> AssetEditorWindow::findTab(Assets::AssetId id) const noexcept
{
    for (std::size_t i = 0; i < tabs.size(); ++i)
    {
        if (tabs[i].id == id)
            return i;
    }
    return std::nullopt;
}

bool AssetEditorWindow::anyDirty() const noexcept
{
    return std::any_of(tabs.begin(), tabs.end(), [](const Tab &tab) { return tab.editor->isDirty(); });
}
} // namespace Cthulhu::Editor