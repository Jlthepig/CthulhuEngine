#pragma once

#include <filesystem>

#include "OctoGui/Context.h"
#include "OctoGui_OpenGL.h"

#include "editorShortcuts.hpp"
#include "editorTheme.hpp"

struct GLFWwindow;

namespace Cthulhu::Editor
{
struct PixelRect
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

class EditorUi
{
  public:
    bool init(GLFWwindow *window,
              const std::filesystem::path &resourceRoot,
              EditorThemeId initialTheme = EditorThemeId::Classic);
    void applyTheme(EditorThemeId id);
    void shutdown();

    [[nodiscard]] Shortcuts::Action beginFrame(float deltaTime, bool suppressInput = false);
    void endFrame(std::span<const octogui::DrawCommand> overlay = {});

    [[nodiscard]] octogui::Context &context() noexcept
    {
        return ctx;
    }

    [[nodiscard]] EditorThemeId activeThemeId() const noexcept
    {
        return currentTheme;
    }

    [[nodiscard]] const EditorThemeSpec &themeSpec() const noexcept
    {
        return editorThemeSpec(currentTheme);
    }

    [[nodiscard]] const EditorThemeTextures &themeTextures() const noexcept
    {
        return textures;
    }

    [[nodiscard]] bool wantsMouse() const noexcept
    {
        return mouseOverUi || ctx.contextMenuOwnsInput();
    }

    [[nodiscard]] bool wantsKeyboard() const noexcept;

    void setSceneNode(octogui::NodeHandle node) noexcept
    {
        sceneNode = node;
    }

    [[nodiscard]] PixelRect pixelRect(octogui::NodeHandle node) const;

  private:
    GLFWwindow *window = nullptr;
    octogui::Context ctx;
    octogui::OpenGLBackend renderer;
    octogui::NodeHandle sceneNode{};

    void destroyThemeTextures() noexcept;
    std::filesystem::path resourcesRoot;
    EditorThemeId currentTheme = EditorThemeId::Classic;
    EditorThemeTextures textures{};

    bool mouseOverUi = false;
    bool waitForMouseRelease = false;
    bool initialized = false;
};
} // namespace Cthulhu::Editor
