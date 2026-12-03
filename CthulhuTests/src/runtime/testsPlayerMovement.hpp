#pragma once

#include <algorithm>
#include <cmath>

#include <GLFW/glfw3.h>

#include "../testCommon.hpp"
#include "input.hpp"

namespace Cthulhu::Validation
{
inline void validatePlayerMovement(Engine &engine, Results &r)
{
    using Core::Input;

    const auto previousMode = engine.getWorldMode();
    const auto previousSimulation = engine.getSimulationState();
    const float fixedDt = engine.getPhysicsWorld().fixedDeltaTime();

    const auto clearKeys = []() {
        for (const int key : {GLFW_KEY_W, GLFW_KEY_A, GLFW_KEY_S, GLFW_KEY_D, GLFW_KEY_SPACE})
            Input::setKeyState(key, false);
        Input::clearButtonEdges();
        Input::resetMouseTracking();
    };

    const auto setupArena = [&](float yawRadians, bool withCeiling = false) -> flecs::entity {
        clearKeys();
        if (!engine.createEmptyScene("V_PlayerMovement"))
            return {};

        auto *scene = engine.getActiveScene();
        auto floor = scene->createEntity("V_Floor");
        auto floorTransform = floor.get<CS::TransformComponent>();
        floorTransform.position = glm::vec3(0.0f, -0.5f, 0.0f);
        floor.set(floorTransform);
        floor.set(CS::PhysicsComponent{CS::PhysicsBodyType::Static, glm::vec3(50.0f, 0.5f, 50.0f), 1.0f});

        if (withCeiling)
        {
            auto ceiling = scene->createEntity("V_Ceiling");
            auto ceilingTransform = ceiling.get<CS::TransformComponent>();
            ceilingTransform.position = glm::vec3(0.0f, 3.3f, 0.0f);
            ceiling.set(ceilingTransform);
            ceiling.set(CS::PhysicsComponent{CS::PhysicsBodyType::Static, glm::vec3(10.0f, 0.5f, 10.0f), 1.0f});
        }

        auto player = scene->createEntity("V_MovePlayer");
        auto playerTransform = player.get<CS::TransformComponent>();
        playerTransform.rotation.y = yawRadians;
        player.set(playerTransform);
        player.set(CS::CharacterControllerComponent{});
        player.add<CS::TagPlayer>();

        engine.setWorldMode(WorldMode::Play);
        engine.setSimulationState(SimulationState::Running);
        engine.refreshSceneTransforms();

        // Settle onto the static floor so ground state is OnGround.
        for (int i = 0; i < 2; ++i)
            engine.advanceSimulation(true, fixedDt);

        return player;
    };

    // PM1: Forward and strafe follow authored player yaw.
    {
        auto player = setupArena(glm::radians(90.0f)); // facing -X, right is -Z
        if (!player)
        {
            check(r, false, "PM0 movement arena setup");
            return;
        }

        Input::setKeyState(GLFW_KEY_W, true);
        for (int i = 0; i < 30; ++i)
            engine.advanceSimulation(true, fixedDt);
        Input::setKeyState(GLFW_KEY_W, false);

        const glm::vec3 afterForward = player.get<CS::CharacterControllerRuntimeComponent>().currentPos;
        check(r,
              std::abs(afterForward.x - (-2.5f)) < 0.05f && std::abs(afterForward.z) < 0.02f &&
                  std::abs(afterForward.y) < 0.02f,
              "PM1 MoveForward moves along the player's authored facing");

        Input::setKeyState(GLFW_KEY_D, true);
        for (int i = 0; i < 30; ++i)
            engine.advanceSimulation(true, fixedDt);
        Input::setKeyState(GLFW_KEY_D, false);

        const glm::vec3 afterStrafe = player.get<CS::CharacterControllerRuntimeComponent>().currentPos;
        check(r,
              std::abs(afterStrafe.x - afterForward.x) < 0.02f &&
                  std::abs(afterStrafe.z - (-2.5f)) < 0.05f && std::abs(afterStrafe.y) < 0.02f,
              "PM1 MoveRight strafes perpendicular to the player's facing");
    }

    // PM2: Diagonal input is normalized and opposing directions cancel.
    {
        auto player = setupArena(0.0f); // facing -Z, right is +X
        Input::setKeyState(GLFW_KEY_W, true);
        Input::setKeyState(GLFW_KEY_D, true);
        for (int i = 0; i < 30; ++i)
            engine.advanceSimulation(true, fixedDt);
        Input::setKeyState(GLFW_KEY_W, false);
        Input::setKeyState(GLFW_KEY_D, false);

        const glm::vec3 diag = player.get<CS::CharacterControllerRuntimeComponent>().currentPos;
        const float horizDist = std::sqrt(diag.x * diag.x + diag.z * diag.z);
        check(r,
              std::abs(horizDist - 2.5f) < 0.05f && diag.x > 1.5f && diag.z < -1.5f &&
                  std::abs(diag.x + diag.z) < 0.02f,
              "PM2 diagonal movement stays normalized to moveSpeed");

        Input::setKeyState(GLFW_KEY_W, true);
        Input::setKeyState(GLFW_KEY_S, true);
        for (int i = 0; i < 15; ++i)
            engine.advanceSimulation(true, fixedDt);
        Input::setKeyState(GLFW_KEY_W, false);
        Input::setKeyState(GLFW_KEY_S, false);

        const glm::vec3 afterCancel = player.get<CS::CharacterControllerRuntimeComponent>().currentPos;
        check(r, glm::length(afterCancel - diag) < 0.001f, "PM2 opposing movement keys cancel cleanly");
    }

    // PM3: One-shot grounded jump, no mid-air jump, no repeat while held.
    {
        auto player = setupArena(0.0f);
        Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_PRESS, 0);
        Input::setKeyState(GLFW_KEY_SPACE, true);

        float maxY = 0.0f;
        bool midAirBlocked = false;
        for (int tick = 0; tick < 80; ++tick)
        {
            if (tick == 15)
            {
                const float velBefore = player.get<CS::CharacterControllerRuntimeComponent>().verticalVelocity;
                Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_PRESS, 0);
                engine.advanceSimulation(true, fixedDt);
                const float velAfter = player.get<CS::CharacterControllerRuntimeComponent>().verticalVelocity;
                midAirBlocked = velAfter < velBefore;
            }
            else
            {
                engine.advanceSimulation(true, fixedDt);
            }
            maxY = std::max(maxY, player.get<CS::CharacterControllerRuntimeComponent>().currentPos.y);
        }

        const auto &landed = player.get<CS::CharacterControllerRuntimeComponent>();
        const bool landedCleanly = std::abs(landed.currentPos.y) < 0.02f && landed.verticalVelocity == 0.0f;

        // Keep Space held for 10 more ticks: must not pogo-jump again.
        float heldMaxY = landed.currentPos.y;
        for (int i = 0; i < 10; ++i)
        {
            engine.advanceSimulation(true, fixedDt);
            heldMaxY = std::max(heldMaxY, player.get<CS::CharacterControllerRuntimeComponent>().currentPos.y);
        }

        Input::setKeyState(GLFW_KEY_SPACE, false);
        Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_RELEASE, 0);

        check(r,
              maxY > 1.0f && midAirBlocked && landedCleanly && heldMaxY < 0.02f,
              "PM3 Jump fires once from ground, ignores mid-air taps, lands cleanly, and does not repeat while held");
    }

    // PM4: Ceiling bump cancels upward velocity instead of sticking.
    {
        auto player = setupArena(0.0f, true);
        Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_PRESS, 0);
        Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_RELEASE, 0);

        for (int i = 0; i < 10; ++i)
            engine.advanceSimulation(true, fixedDt);

        const auto &rt = player.get<CS::CharacterControllerRuntimeComponent>();
        check(r, rt.currentPos.y < 0.3f && rt.verticalVelocity <= 0.0f,
              "PM4 hitting a ceiling cancels upward velocity");
    }

    // PM5: Uncaptured input, paused Step, and non-player controllers stay isolated.
    {
        auto player = setupArena(0.0f);
        auto npc = engine.getActiveScene()->createEntity("V_NpcCharacter");
        auto npcTransform = npc.get<CS::TransformComponent>();
        npcTransform.position = glm::vec3(5.0f, 0.0f, 0.0f);
        npc.set(npcTransform);
        npc.set(CS::CharacterControllerComponent{});

        for (int i = 0; i < 2; ++i)
            engine.advanceSimulation(true, fixedDt);

        const glm::vec3 startPlayer = player.get<CS::CharacterControllerRuntimeComponent>().currentPos;
        const glm::vec3 startNpc = npc.get<CS::CharacterControllerRuntimeComponent>().currentPos;

        Input::setKeyState(GLFW_KEY_W, true);
        Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_PRESS, 0);
        Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_RELEASE, 0);
        for (int i = 0; i < 15; ++i)
            engine.advanceSimulation(false, fixedDt);

        check(r,
              glm::length(player.get<CS::CharacterControllerRuntimeComponent>().currentPos - startPlayer) < 0.001f,
              "PM5 uncaptured input does not move or jump the player");

        engine.setSimulationState(SimulationState::Paused);
        engine.stepSimulation();
        engine.advanceSimulation(true, fixedDt);
        check(r,
              glm::length(player.get<CS::CharacterControllerRuntimeComponent>().currentPos - startPlayer) < 0.001f &&
                  engine.getSimulationState() == SimulationState::Paused,
              "PM5 paused Step runs with neutral movement input");

        engine.setSimulationState(SimulationState::Running);
        for (int i = 0; i < 15; ++i)
            engine.advanceSimulation(true, fixedDt);
        Input::setKeyState(GLFW_KEY_W, false);

        check(r,
              glm::length(npc.get<CS::CharacterControllerRuntimeComponent>().currentPos - startNpc) < 0.01f &&
                  glm::length(player.get<CS::CharacterControllerRuntimeComponent>().currentPos - startPlayer) > 0.5f,
              "PM5 player input drives only TagPlayer controllers");
    }

    // PM6: Equivalent move + jump + landing across 30 Hz and 120 Hz render rates.
    {
        struct RunResult
        {
            glm::vec3 physicalPos{};
            glm::vec3 renderedPos{};
            float maxY{};
        };

        const auto runAtRate = [&](float frameDt, int settleFrames, int moveFrames, int coastFrames) -> RunResult {
            clearKeys();
            if (!engine.createEmptyScene("V_PlayerRate"))
                return {};

            auto *scene = engine.getActiveScene();
            auto floor = scene->createEntity("V_Floor");
            auto floorTransform = floor.get<CS::TransformComponent>();
            floorTransform.position = glm::vec3(0.0f, -0.5f, 0.0f);
            floor.set(floorTransform);
            floor.set(CS::PhysicsComponent{CS::PhysicsBodyType::Static, glm::vec3(50.0f, 0.5f, 50.0f), 1.0f});

            auto player = scene->createEntity("V_RatePlayer");
            auto playerTransform = player.get<CS::TransformComponent>();
            playerTransform.rotation.y = glm::radians(35.0f);
            player.set(playerTransform);
            player.set(CS::CharacterControllerComponent{});
            player.add<CS::TagPlayer>();

            engine.setWorldMode(WorldMode::Play);
            engine.setSimulationState(SimulationState::Running);
            engine.refreshSceneTransforms();

            for (int i = 0; i < settleFrames; ++i)
                engine.advanceSimulation(true, frameDt);

            RunResult result{};
            Input::setKeyState(GLFW_KEY_W, true);
            Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_PRESS, 0);
            Input::key_callback(nullptr, GLFW_KEY_SPACE, 0, GLFW_RELEASE, 0);

            for (int i = 0; i < moveFrames; ++i)
            {
                engine.advanceSimulation(true, frameDt);
                result.maxY = std::max(result.maxY, player.get<CS::CharacterControllerRuntimeComponent>().currentPos.y);
            }

            Input::setKeyState(GLFW_KEY_W, false);
            for (int i = 0; i < coastFrames; ++i)
            {
                engine.advanceSimulation(true, frameDt);
                result.maxY = std::max(result.maxY, player.get<CS::CharacterControllerRuntimeComponent>().currentPos.y);
            }

            result.physicalPos = player.get<CS::CharacterControllerRuntimeComponent>().currentPos;
            result.renderedPos = player.get<CS::TransformComponent>().position;
            return result;
        };

        // Both runs execute 2 settle ticks, 40 move ticks, and 40 coast/landing ticks.
        const RunResult run30 = runAtRate(2.0f * fixedDt, 1, 20, 20);
        const RunResult run120 = runAtRate(0.5f * fixedDt, 4, 80, 80);

        check(r,
              run30.maxY > 1.0f && run120.maxY > 1.0f && std::abs(run30.maxY - run120.maxY) < 0.02f &&
                  std::abs(run30.physicalPos.y) < 0.02f && std::abs(run120.physicalPos.y) < 0.02f &&
                  glm::length(run30.physicalPos - run120.physicalPos) < 1.0e-4f &&
                  glm::length(run30.renderedPos - run120.renderedPos) < 1.0e-4f,
              "PM6 movement, jump apex, and landing match between 30 Hz and 120 Hz render rates");
    }

    // PM7: Play/Stop restores authored player position after movement.
    {
        clearKeys();
        engine.setWorldMode(WorldMode::Edit);
        if (engine.createEmptyScene("V_PlayerPlayStop"))
        {
            auto *scene = engine.getActiveScene();
            auto floor = scene->createEntity("V_Floor");
            auto floorTransform = floor.get<CS::TransformComponent>();
            floorTransform.position = glm::vec3(0.0f, -0.5f, 0.0f);
            floor.set(floorTransform);
            floor.set(CS::PhysicsComponent{CS::PhysicsBodyType::Static, glm::vec3(50.0f, 0.5f, 50.0f), 1.0f});

            auto player = scene->createEntity("V_PlayStopPlayer");
            const CS::EntityId playerId = idOf(player);
            auto authored = player.get<CS::TransformComponent>();
            authored.position = glm::vec3(1.0f, 0.0f, 2.0f);
            player.set(authored);
            player.set(CS::CharacterControllerComponent{});
            player.add<CS::TagPlayer>();

            bool movedInPlay = false;
            bool restoredOnStop = false;
            if (engine.play())
            {
                Input::setKeyState(GLFW_KEY_W, true);
                for (int i = 0; i < 20; ++i)
                    engine.advanceSimulation(true, fixedDt);
                Input::setKeyState(GLFW_KEY_W, false);

                if (const auto playPlayer = engine.getActiveScene()->findEntity(playerId))
                    movedInPlay = glm::length(playPlayer->get<CS::TransformComponent>().position - authored.position) > 0.5f;

                if (engine.stop())
                {
                    if (const auto editPlayer = engine.getActiveScene()->findEntity(playerId))
                        restoredOnStop =
                            glm::length(editPlayer->get<CS::TransformComponent>().position - authored.position) < 1.0e-5f;
                }
            }
            check(r, movedInPlay && restoredOnStop, "PM7 Play moves the player and Stop restores authored position");
        }
    }

    clearKeys();
    engine.setWorldMode(previousMode);
    engine.setSimulationState(previousSimulation);
    check(r, engine.loadScene(SAVE_PATH), "PM8 restore validation scene");
}
} // namespace Cthulhu::Validation