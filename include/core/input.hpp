#pragma once

#include <vec2.hpp>

#include <GLFW/glfw3.h>
#include <glad.h>

namespace Cthulhu::Core
{
class Input
{
  public:
    static void init(GLFWwindow *window, glm::vec2 resolution);
    static GLFWwindow *getWindowHandle();
    static void update();

    static void shutdown();

    static bool isKeyDown(int key);
    static bool isKeyPressed(int key);
    static bool isKeyReleased(int key);

    static bool isMouseButtonDown(int button);
    static bool isMouseButtonPressed(int button);

    static void mouse_callback(GLFWwindow *window, double xposIn, double yposIn);
    static void mouse_button_callback(GLFWwindow *window, int button, int action, int mods);

    static void scroll_callback(GLFWwindow *window, double xoffset, double yoffset);

    static void key_callback(GLFWwindow *window, int key, int scancode, int action, int mods);

    struct ButtonEdges
    {
        std::uint16_t presses{};
        std::uint16_t releases{};
    };

    [[nodiscard]] static ButtonEdges getKeyEdges(int key) noexcept;
    [[nodiscard]] static ButtonEdges getMouseButtonEdges(int button) noexcept;
    static void clearButtonEdges() noexcept;

    static bool setEnabled(bool value) noexcept;
    static void suppressMouseButtonUntilRelease(int button) noexcept;
    static void setKeyState(int key, bool down) noexcept;

    static float getMouseX();
    static float getMouseY();
    static float getMouseDeltaX();
    static float getMouseDeltaY();
    static float getScrollDeltaY();
    static void resetMouseTracking();

  private:
    static GLFWwindow *windowHandle;
    static bool enabled;
    static bool currentKeys[GLFW_KEY_LAST + 1];
    static bool previousKeys[GLFW_KEY_LAST + 1];
    static bool currentMouseButtons[GLFW_MOUSE_BUTTON_LAST + 1];
    static bool previousMouseButtons[GLFW_MOUSE_BUTTON_LAST + 1];
    static bool suppressedMouseButtons[GLFW_MOUSE_BUTTON_LAST + 1];
    static ButtonEdges keyEdges[GLFW_KEY_LAST + 1];
    static ButtonEdges mouseButtonEdges[GLFW_MOUSE_BUTTON_LAST + 1];
    static bool firstMouse;
    static float mouseDeltaX;
    static float mouseDeltaY;
    static float lastX;
    static float lastY;
    static float scrollDeltaY;
};
} // namespace Cthulhu::Core
