#pragma once

#include "../testCommon.hpp"
#include "gameplayInput.hpp"
#include "input.hpp"

#include <GLFW/glfw3.h>

namespace Cthulhu::Validation
{
inline void validateGameplayInput(Engine &engine, Results &r)
{
    using Core::GameplayInput;
    using Core::Input;
    using Project::InputControl;

    const auto tapKey = [](int key, int times) {
        for (int i = 0; i < times; ++i)
        {
            Input::key_callback(nullptr, key, 0, GLFW_PRESS, 0);
            Input::key_callback(nullptr, key, 0, GLFW_RELEASE, 0);
        }
    };

    GameplayInput input;
    input.setMap(Project::defaultProjectInput());
    const auto jump = [&input]() { return input.control(InputControl::Jump); };
    const auto fire = [&input]() { return input.control(InputControl::Fire); };

    tapKey(GLFW_KEY_SPACE, 1);
    input.gather(); // frame with no fixed step
    input.gather(); // next frame
    input.beginStep();
    check(r, jump().pressCount == 1 && jump().releaseCount == 1 && jump().down,
          "GI1 a tap survives a frame with no fixed steps");

    tapKey(GLFW_KEY_SPACE, 1);
    input.gather();
    int delivered = 0;
    for (int step = 0; step < 3; ++step)
    {
        input.beginStep();
        delivered += jump().pressCount;
    }
    check(r, delivered == 1, "GI2 a frame with several steps delivers a press once");

    tapKey(GLFW_KEY_SPACE, 3);
    input.gather();
    input.beginStep();
    check(r, jump().pressCount == 3 && jump().releaseCount == 3,
          "GI3 several taps in one frame are counted on the next step");

    tapKey(GLFW_KEY_SPACE, 1);
    input.discard();
    input.gather();
    input.beginStep();
    check(r, jump().pressCount == 0 && !jump().down, "GI4 releasing capture discards buffered presses");

    Input::mouse_button_callback(nullptr, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
    Input::suppressMouseButtonUntilRelease(GLFW_MOUSE_BUTTON_LEFT);
    Input::mouse_button_callback(nullptr, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);
    input.gather();
    input.beginStep();
    check(r, fire().pressCount == 0 && fire().releaseCount == 0, "GI5 the capture click never reaches gameplay");

    Input::mouse_button_callback(nullptr, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
    input.gather();
    input.beginStep();
    check(r, fire().pressCount == 1, "GI6 the next click after capture fires");
    Input::mouse_button_callback(nullptr, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);

    auto shared = Project::defaultProjectInput();
    const auto interactId = shared.assignments[static_cast<std::size_t>(InputControl::Interact)];
    for (auto &action : shared.actions)
    {
        if (action.id == interactId)
            action.bindings = {{Project::InputDevice::Key, GLFW_KEY_SPACE}};
    }
    input.setMap(shared);
    tapKey(GLFW_KEY_SPACE, 1);
    input.gather();
    input.beginStep();
    check(r, jump().pressCount == 1 && input.control(InputControl::Interact).pressCount == 1,
          "GI7 actions sharing a binding both receive the press");

    check(r, engine.getGameplayInput().map() == engine.getProject()->getConfig().input,
          "GI8 gameplay uses the saved project map");

    const auto previousMode = engine.getWorldMode();
    const auto previousSimulation = engine.getSimulationState();

    if (!engine.createEmptyScene("V_GameplayInput"))
    {
        check(r, false, "GI9 gameplay input scene setup");
        return;
    }

    engine.setWorldMode(WorldMode::Play);
    engine.setSimulationState(SimulationState::Paused);
    tapKey(GLFW_KEY_SPACE, 1);

    if (engine.prepareFrame())
    {
        engine.stepSimulation();
        engine.advanceSimulation(true);
    }

    const auto &engineJump = engine.getGameplayInput().control(InputControl::Jump);
    check(r, engineJump.pressCount == 0 && !engineJump.down && engine.getSimulationState() == SimulationState::Paused,
          "GI9 a paused Step runs with neutral input");

    Input::clearButtonEdges();
    engine.setWorldMode(previousMode);
    engine.setSimulationState(previousSimulation);
    check(r, engine.loadScene(SAVE_PATH), "GI10 restore validation scene");
}

inline void validateMouseLook(Engine &engine, Results &r)
{
    using Core::Input;
    const auto previousMode = engine.getWorldMode();
    const auto previousSimulation = engine.getSimulationState();

    if (!engine.createEmptyScene("V_MouseLook"))
    {
        check(r, false, "ML0 mouse look scene setup");
        return;
    }

    auto *scene = engine.getActiveScene();
    auto player = scene->createEntity("V_LookPlayer");
    player.add<CS::TagPlayer>();
    auto authored = player.get<CS::TransformComponent>();
    authored.rotation.y = glm::radians(90.0f);
    player.set(authored);

    auto camera = scene->createEntity("V_LookCamera");
    camera.set(CS::CameraComponent{});
    scene->setParent(idOf(camera), idOf(player));

    engine.setWorldMode(WorldMode::Play);
    engine.setSimulationState(SimulationState::Running);
    engine.refreshSceneTransforms();

    CS::Camera view = *engine.getCamera();
    check(r, view.updateFromScene(*scene) == CS::GameCameraStatus::Ready &&
                 glm::length(view.getFront() - glm::vec3(-1.0f, 0.0f, 0.0f)) < 1.0e-4f,
          "ML1 the view starts facing the player's authored rotation");

    const auto look = engine.getGameplayInput().map().look;
    const float step = glm::radians(look.sensitivity);
    const auto move = [&](double x, double y) {
        if (!engine.prepareFrame())
            return false;
        Input::resetMouseTracking();
        Input::mouse_callback(nullptr, 0.0, 0.0);
        (void)Input::getMouseDeltaX();
        (void)Input::getMouseDeltaY();
        Input::mouse_callback(nullptr, x, y);
        engine.advanceSimulation(true);
        return true;
    };

    const bool moved = move(10.0, -4.0); // right 10, up 4
    const float expectedYaw = glm::radians(90.0f) - 10.0f * step;
    const float expectedPitch = (look.invertY ? -4.0f : 4.0f) * step;
    check(r, moved && std::abs(player.get<CS::TransformComponent>().rotation.y - expectedYaw) < 1.0e-5f &&
                 std::abs(camera.get<CS::TransformComponent>().rotation.x - expectedPitch) < 1.0e-5f &&
                 camera.get<CS::TransformComponent>().rotation.y == 0.0f,
          "ML2 mouse turns the player body left/right and tilts the camera up/down");

    const bool clamped = move(0.0, -100000.0);
    check(r, clamped && std::abs(camera.get<CS::TransformComponent>().rotation.x) <= glm::radians(89.0f) + 1.0e-5f,
          "ML3 looking up or down stops short of vertical");

    engine.refreshSceneTransforms();
    const float yaw = player.get<CS::TransformComponent>().rotation.y;
    const float pitch = camera.get<CS::TransformComponent>().rotation.x;
    const glm::vec3 expectedFront{-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    check(r, view.updateFromScene(*scene) == CS::GameCameraStatus::Ready &&
                 glm::length(view.getFront() - expectedFront) < 1.0e-4f,
          "ML4 the game view follows mouse look");

    engine.setSimulationState(SimulationState::Paused);
    const float pausedYaw = player.get<CS::TransformComponent>().rotation.y;
    (void)move(50.0, 0.0);
    check(r, player.get<CS::TransformComponent>().rotation.y == pausedYaw, "ML5 paused Play ignores the mouse");

    Input::resetMouseTracking();
    engine.setWorldMode(previousMode);
    engine.setSimulationState(previousSimulation);
    check(r, engine.loadScene(SAVE_PATH), "ML6 restore validation scene");
}
} // namespace Cthulhu::Validation