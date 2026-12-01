#include "editorUi.hpp"

#include <cmath>

#include "OctoGui_GLFW.h"
#include "editorTheme.hpp"
#include "log_utils.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Editor
{
namespace
{
constexpr octogui::u32 EditorFontSize = 15;
} 

bool EditorUi::init(GLFWwindow *glfwWindow, const std::filesystem::path &resourceRoot, EditorThemeId initialTheme)
{
    window = glfwWindow;
    resourcesRoot = resourceRoot;

    if (!renderer.init())
    {
        Log::Print("FAILED TO INITIALIZE OCTOGUI RENDERER", "Editor", LogType::LOG_ERROR);
        return false;
    }

    ctx.setTextureBackend(&renderer);

    const auto fontRoot = resourcesRoot / "editor" / "fonts";
    const auto fallbackBody = (fontRoot / "Roboto-Medium.ttf").string();
    const auto fallbackHeading = (fontRoot / "Roboto-SemiBold.ttf").string();
    if (!ctx.loadDefaultFont(fallbackBody, EditorFontSize) ||
        !ctx.loadFont(octogui::FontSlot::Secondary, fallbackHeading, EditorFontSize))
    {
        Log::Print("FAILED TO LOAD EDITOR FONTS: " + fallbackBody + " / " + fallbackHeading, "Editor", LogType::LOG_ERROR);
        ctx.font().shutdown();
        ctx.font(octogui::FontSlot::Secondary).shutdown();
        ctx.setTextureBackend(nullptr);
        renderer.shutdown();
        return false;
    }
    (void)ctx.loadFont(octogui::FontSlot::Monospace, fallbackBody, EditorFontSize);

    // Shared engine logo across all themes (per design directive).
    (void)ctx.loadIcon("Cthulhu",
                       (resourcesRoot / "editor" / "icons" / "cthulhu.png").string(),
                       octogui::IconColorMode::Original);

    (void)ctx.loadIcon("FileFolder",
                       (resourcesRoot / "editor" / "icons" / "folder_icon.png").string(),
                       octogui::IconColorMode::Original);

    applyTheme(initialTheme);

    octogui::glfw::initInput(window);

    initialized = true;
    return true;
}

void EditorUi::destroyThemeTextures() noexcept
{
    ctx.destroyTexture(textures.grain);
    ctx.destroyTexture(textures.corners);
    ctx.destroyTexture(textures.statusSigil);
    ctx.destroyTexture(textures.topBarRelief);
    ctx.destroyTexture(textures.inspectorRelief);
    textures = {};
}

void EditorUi::applyTheme(EditorThemeId id)
{
    currentTheme = id;
    const EditorThemeSpec &spec = editorThemeSpec(id);

    destroyThemeTextures();

    const auto fontRoot = resourcesRoot / "editor" / "fonts";
    const auto loadOrFallback = [&](octogui::FontSlot slot, std::string_view preferred,
                                    octogui::u32 size, std::string_view fallback) {
        const auto preferredPath = fontRoot / preferred;
        if (std::filesystem::exists(preferredPath) && ctx.loadFont(slot, preferredPath.string(), size))
            return;
        (void)ctx.loadFont(slot, (fontRoot / fallback).string(), size);
    };

    loadOrFallback(octogui::FontSlot::Default, spec.bodyFontFile, spec.bodyFontSize, "Roboto-Medium.ttf");
    loadOrFallback(octogui::FontSlot::Secondary, spec.headingFontFile, spec.headingFontSize, "Roboto-SemiBold.ttf");
    loadOrFallback(octogui::FontSlot::Monospace, spec.monoFontFile, spec.monoFontSize, "Roboto-Medium.ttf");

    const auto defaultAtlas = (resourcesRoot / "editor" / "icons" / "octogui_icons_v2.png").string();
    bool atlasLoaded = false;
    if (!spec.assetFolder.empty())
    {
        const auto themeDir = resourcesRoot / "editor" / "themes" / spec.assetFolder;
        const auto themeAtlas = themeDir / "icons.png";
        if (std::filesystem::exists(themeAtlas))
            atlasLoaded = ctx.loadDefaultIconAtlas(themeAtlas.string());

        if (spec.hasGrain)
            textures.grain = ctx.loadTexture((themeDir / "grain.png").string(), octogui::TextureWrap::Repeat);
        if (spec.hasCorners)
            textures.corners = ctx.loadTexture((themeDir / "corners.png").string(), octogui::TextureWrap::Clamp);
        if (spec.hasStatusSigil)
            textures.statusSigil = ctx.loadTexture((themeDir / "status_sigil.png").string(), octogui::TextureWrap::Clamp);
        if (spec.hasTopBarRelief)
            textures.topBarRelief = ctx.loadTexture((themeDir / "topbar_relief.png").string(), octogui::TextureWrap::Clamp);
        if (spec.hasInspectorRelief)
            textures.inspectorRelief = ctx.loadTexture((themeDir / "inspector_relief.png").string(), octogui::TextureWrap::Clamp);
    }

    if (!atlasLoaded && !ctx.loadDefaultIconAtlas(defaultAtlas))
    {
        Log::Print("EDITOR ICONS NOT LOADED: " + defaultAtlas, "Editor", LogType::LOG_WARNING);
    }

    ctx.setTheme(spec.base);

    auto panel = ctx.defaultStyle(octogui::NodeType::Container);
    panel.cornerStyle = spec.cornerStyle;
    panel.bevel = spec.panelBevel;
    panel.shadow = spec.panelShadow;
    if (textures.grain.isValid())
        panel.surfaceTexture = octogui::SurfaceTextureStyle{textures.grain, octogui::Vec2{128.0f, 128.0f}, octogui::Color::white()};
    else
        panel.surfaceTexture = octogui::SurfaceTextureStyle{};

    auto button = ctx.defaultStyle(octogui::NodeType::Button);
    button.cornerStyle = spec.cornerStyle;
    button.bevel = spec.controlBevel;
    button.shadow = spec.controlShadow;
    button.pressedOffsetY = spec.pressedOffsetY;
    button.normal.gradient = spec.buttonNormalGradient;
    button.hovered.gradient = spec.buttonHoverGradient;
    button.active.gradient = spec.buttonActiveGradient;
    button.focused.gradient = spec.buttonNormalGradient;

    const auto styleInputDefault = [&](octogui::NodeType type) {
        auto s = ctx.defaultStyle(type);
        s.cornerStyle = spec.cornerStyle;
        s.bevel = spec.wellBevel;
        s.all.background = spec.wellBg;
        s.disabled.background = spec.base.surfaceDisabled;
        s.normal.border = spec.wellBorder;
        s.hovered.border = spec.base.borderStrong;
        s.focused.border = spec.base.focus;
        s.active.border = spec.base.focus;
        s.all.text = spec.wellText;
        s.disabled.text = spec.base.textDisabled;
    };
    styleInputDefault(octogui::NodeType::TextInput);
    styleInputDefault(octogui::NodeType::NumericInput);
    styleInputDefault(octogui::NodeType::ComboBox);

    auto checkbox = ctx.defaultStyle(octogui::NodeType::Checkbox);
    checkbox.checkboxShape = spec.checkboxShape;
    checkbox.cornerStyle = spec.cornerStyle;
    checkbox.all.background = spec.wellBg;
    checkbox.normal.border = spec.base.borderStrong;

    auto tree = ctx.defaultStyle(octogui::NodeType::TreeView);
    tree.all.background = octogui::Color::transparent();
    tree.borderWidth = 0.0f;
    tree.shadow = octogui::ShadowStyle{};
    tree.surfaceTexture = octogui::SurfaceTextureStyle{};
    tree.all.indicator = spec.treeSelectionAccent;
}

void EditorUi::shutdown()
{
    if (!initialized)
    {
        return;
    }

    octogui::glfw::shutdownInput(window);
    destroyThemeTextures();
    ctx.font().shutdown();
    ctx.font(octogui::FontSlot::Secondary).shutdown();
    ctx.font(octogui::FontSlot::Monospace).shutdown();
    ctx.setTextureBackend(nullptr);
    renderer.shutdown();
    initialized = false;
}

Shortcuts::Action EditorUi::beginFrame(float deltaTime, bool suppressInput)
{
    octogui::glfw::updateInput(ctx, window);
    auto &input = ctx.input();
    const auto capturedShortcut = Shortcuts::read(input);
    const bool mouseDown =
        input.mouse.isDown(octogui::MouseButton::Left) ||
        input.mouse.isDown(octogui::MouseButton::Right) ||
        input.mouse.isDown(octogui::MouseButton::Middle);

    if (suppressInput)
        waitForMouseRelease = true;
    else if (!mouseDown)
        waitForMouseRelease = false;

    if (suppressInput || waitForMouseRelease)
    {
        input.events.clear();
        input.modifiers.clear();
        input.mouse.down.fill(false);
        input.mouse.previousDown.fill(false);
        input.mouse.wheel = {};
        input.mouse.position = {-1.0f, -1.0f};
        input.mouse.previousPosition = input.mouse.position;
    }

    ctx.beginFrame(deltaTime);
    ctx.layout();

    const bool overScene = ctx.isValid(sceneNode) && ctx.tree().rect(sceneNode).contains(ctx.input().mouse.position);

    const octogui::NodeHandle hovered = ctx.hovered();
    const bool overControl = ctx.isValid(hovered) && hovered != ctx.root() && hovered != sceneNode;

    mouseOverUi = !overScene || overControl;

    if (suppressInput)
        return capturedShortcut == Shortcuts::Action::TogglePlay ? capturedShortcut : Shortcuts::Action::None;

    return waitForMouseRelease ? Shortcuts::Action::None : Shortcuts::read(ctx);
}

void EditorUi::endFrame(std::span<const octogui::DrawCommand> overlay)
{
    ctx.paint();
    ctx.drawList().append(overlay);

    int framebufferWidth = 0;
    int framebufferHeight = 0;
    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);

    renderer.render(ctx.drawList(),
                    ctx.input().displaySize,
                    octogui::Vec2{static_cast<octogui::f32>(framebufferWidth),
                                  static_cast<octogui::f32>(framebufferHeight)});

    ctx.endFrame();
}

PixelRect EditorUi::pixelRect(octogui::NodeHandle node) const
{
    const octogui::Rect rect = ctx.tree().rect(node);

    int framebufferWidth = 0;
    int framebufferHeight = 0;
    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);

    const octogui::Vec2 display = ctx.input().displaySize;
    const float scaleX = display.x > 0.0f ? static_cast<float>(framebufferWidth) / display.x : 1.0f;
    const float scaleY = display.y > 0.0f ? static_cast<float>(framebufferHeight) / display.y : 1.0f;
    
    const int left = static_cast<int>(std::round(rect.x * scaleX));
    const int top = static_cast<int>(std::round(rect.y * scaleY));
    const int right = static_cast<int>(std::round((rect.x + rect.w) * scaleX));
    const int bottom = static_cast<int>(std::round((rect.y + rect.h) * scaleY));
    return {left, top, right - left, bottom - top};
}

bool EditorUi::wantsKeyboard() const noexcept
{
    return ctx.contextMenuOwnsInput() || ctx.isValid(ctx.focused());
}
} // namespace Cthulhu::Editor
