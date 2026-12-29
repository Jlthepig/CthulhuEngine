#include <algorithm>
#include <cstdlib>
#include <string>

#include <GLFW/glfw3.h>
#include <glad.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include "applicationPaths.hpp"
#include "assetType.hpp"
#include "audio.hpp"
#include "builtinComponents.hpp"
#include "camera.hpp"
#include "components.hpp"
#include "engine.hpp"
#include "input.hpp"
#include "jsonWriter.hpp"
#include "log_utils.hpp"
#include "pathEncoding.hpp"
#include "physics.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "sceneLoader.hpp"
#include "scopedFlag.hpp"
#include "systemRegistry.hpp"
#include "transformUtils.hpp"
#include "window.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

static void physicsFixedUpdateCallback(void *context, float fixedDt)
{
    static_cast<Cthulhu::Engine *>(context)->processFixedUpdate(fixedDt);
}

namespace Cthulhu
{

using Core::ScopedFlag;

bool Engine::transitionBlocked() const
{
    return progressingSimulation || dispatchingRegistrations || dispatchingEdits ||
           state == EngineState::ShuttingDown ||
           (activeScene && ecs_stage_is_readonly(activeScene->getWorld().c_ptr())) ||
           (activeScene && ecs_is_deferred(activeScene->getWorld().c_ptr()));
}

bool Engine::requestTransition(EngineTransition transition, std::string argument)
{
    if (!isInitialized() || state == EngineState::ShuttingDown)
    {
        return false;
    }

    if (pendingTransition)
    {
        Log::Print("A LIFECYCLE TRANSITION IS ALREADY QUEUED", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (transition == EngineTransition::LoadScene && argument.empty())
    {
        return false;
    }

    pendingTransition = TransitionRequest{transition, std::move(argument)};
    return true;
}

void Engine::applyPendingTransition()
{
    if (!pendingTransition || transitionBlocked() || state == EngineState::Uninitialized)
    {
        return;
    }

    TransitionRequest request = std::move(*pendingTransition);
    pendingTransition.reset();

    bool succeeded = true;
    switch (request.transition)
    {
        case EngineTransition::LoadScene:
            succeeded = loadScene(request.argument);
            break;
        case EngineTransition::CreateEmptyScene:
            succeeded = createEmptyScene(request.argument);
            break;
        case EngineTransition::UnloadScene:
            unloadScene();
            break;
        case EngineTransition::Play:
            succeeded = play();
            break;
        case EngineTransition::Stop:
            succeeded = stop();
            break;
        case EngineTransition::Shutdown:
            shutdown();
            break;
        default:
            succeeded = false;
            break;
    }

    if (!succeeded)
    {
        Log::Print("QUEUED LIFECYCLE TRANSITION FAILED", "ENGINE", LogType::LOG_ERROR);
    }
}

Engine::Engine()
{
    if (!Scene::registerBuiltinComponents(componentRegistry))
    {
        Log::Print("FAILED TO REGISTER BUILT-IN COMPONENTS", "ENGINE", LogType::LOG_ERROR);
    }
}

Engine::~Engine()
{
    shutdown();
}

bool Engine::init(const std::filesystem::path &projectFilePath, bool maximised)
{
    if (state != EngineState::Uninitialized)
    {
        Log::Print(" ENGINE IS ALREADY INITIALISED", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    auto openedProject = Cthulhu::Project::Project::open(projectFilePath);

    if (!openedProject)
    {
        Log::Print("FAILED TO OPEN PROJECT", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    project = std::move(*openedProject);
    if (!assetManager.setProject(&*project))
    {
        shutdown();
        return false;
    }
    assetManager.refreshRegistry();

    const auto &projectConfig = project->getConfig();

    auto executableDirectory = Core::getExecutableDirectory();

    if (!executableDirectory)
    {
        Log::Print("FAILED TO DETERMINE EXECUTABLE DIRECTORY", "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }

    engineResourceRoot = *executableDirectory / "EngineResources";

    if (!std::filesystem::is_directory(engineResourceRoot))
    {
        Log::Print("ENGINE RESOURCE DIRECTORY NOT FOUND: " + engineResourceRoot.string(), "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }

    glm::vec2 resolution(static_cast<float>(projectConfig.windowWidth), static_cast<float>(projectConfig.windowHeight));

    if (!glfwInit())
    {
        Log::Print("CANNOT INITIALIZE GLFW", "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }
    else
    {
        Log::Print("GLFW INITIALIZED SUCCESSFULLY", "ENGINE", LogType::LOG_SUCCESS);
        glfwInitialized = true;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    Cthulhu::Core::WindowConfig windowConfig;
    windowConfig.resolution = resolution;
    windowConfig.maximised = maximised;

    window = Cthulhu::Core::Window::createWindow(windowConfig, projectConfig.name.c_str());

    if (!window)
    {
        Log::Print("FAILED TO CREATE WINDOW", "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }

    glfwWindow = window->getWindow();
    if (glfwWindow == NULL)
    {
        Log::Print("WINDOW DOES NOT CONTAIN A VALID GLFW WINDOW", "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }
    else
    {
        Log::Print("WINDOW CREATED SUCCESSFULLY", "ENGINE", LogType::LOG_SUCCESS);
    }

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        Log::Print("FAILED TO INITIALISE GLAD", "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }
    else
    {
        Log::Print("GLAD INITIALISED SUCCESSFULLY", "ENGINE", LogType::LOG_SUCCESS);
    }

    Cthulhu::Physics::PhysicsConfig physicsConfig;
    Cthulhu::Rendering::RenderConfig renderConfig;

    renderConfig.engineResourceRoot = engineResourceRoot;
    renderConfig.rendering = projectConfig.rendering;
    renderConfig.clearColor = glm::vec4(projectConfig.rendering.clearColor[0],
                                        projectConfig.rendering.clearColor[1],
                                        projectConfig.rendering.clearColor[2],
                                        1.0f);
    /* Project rendering settings already carry the resolution.                                            */

    if (!physicsWorld.init(physicsConfig))
    {
        Log::Print("FAILED TO INITIALISE PHYSICS", "ENGINE", LogType::LOG_ERROR);
        shutdown();
        return false;
    }
    physicsInitialized = true;

    camera = Scene::Camera::init();

    Core::Input::init(glfwWindow, resolution);
    gameplayInput.setMap(projectConfig.input);

    if (!Core::Audio::init())
    {
        shutdown();
        return false;
    }
    audioInitialized = true;

    if (!renderer.init(glfwWindow, camera, renderConfig))
    {
        shutdown();
        return false;
    }
    rendererInitialized = true;
    renderer.setProject(&*project);

    int fbW, fbH;
    glfwGetFramebufferSize(glfwWindow, &fbW, &fbH);
    glViewport(0, 0, fbW, fbH);

    glfwSetInputMode(glfwWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    physicsWorld.onFixedUpdate = physicsFixedUpdateCallback;
    physicsWorld.onFixedUpdateContext = this;

    state = EngineState::Initialized;

    if (!createEmptyScene())
    {
        shutdown();
        return false;
    }

    Log::Print("ENGINE INITIALIZED FOR PROJECT: " + projectConfig.name, "ENGINE", LogType::LOG_SUCCESS);
    return true;
}

void Engine::shutdown()
{
    if (state == EngineState::ShuttingDown)
    {
        return;
    }

    if (transitionBlocked())
    {
        Log::Print("SHUTDOWN REQUIRES A FRAME BOUNDARY", "ENGINE", LogType::LOG_ERROR);
        return;
    }

    pendingTransition.reset();

    if (state == EngineState::Initialized && !glfwInitialized)
    {
        return;
    }

    state = EngineState::ShuttingDown;
    editSnapshot.reset();

    updateCallback = nullptr;
    updateContext = nullptr;

    raycastCallback = nullptr;
    raycastContext = nullptr;

    if (activeScene)
    {
        releaseActiveScene();
        ++sceneGeneration;
    }

    assetManager.shutdown();

    if (rendererInitialized)
    {
        renderer.shutdown();
        rendererInitialized = false;
    }

    if (audioInitialized)
    {
        Core::Audio::shutdown();
        audioInitialized = false;
    }

    if (physicsInitialized)
    {
        physicsWorld.shutdown();
        physicsInitialized = false;
    }

    Core::Input::shutdown();

    camera = nullptr;
    gameCameraStatus = Scene::GameCameraStatus::Editor;
    window = nullptr;
    glfwWindow = nullptr;

    project.reset();
    cachedEntitySkyPath.clear();
    cachedResolvedEntitySkyPath.clear();

    if (glfwInitialized)
    {
        Core::Window::destroyAll();
        glfwTerminate();
        glfwInitialized = false;
    }

    frameRenderables.clear();

    deltaTime = 0.0f;
    lastFrame = 0.0;

    state = EngineState::Uninitialized;
}

std::unique_ptr<Scene::Scene> Engine::createSceneInstance()
{
    auto newScene = std::make_unique<Scene::Scene>(componentRegistry);

    Scene::RegisterCoreSystems(newScene->getWorld(), this);

    {
        const ScopedFlag dispatch(dispatchingRegistrations);

        for (const auto &entry : systemRegistrations)
        {
            entry.registration(entry.contex, newScene->getWorld(), *this);
        }
    }

    return newScene;
}

std::unique_ptr<Scene::Scene> Engine::readScene(std::string_view resourcePath)
{
    if (!project)
    {
        Log::Print("CANNOT LOAD SCENE WITHOUT AN ACTIVE PROJECT", "ENGINE", LogType::LOG_ERROR);
        return nullptr;
    }

    if (Assets::getAssetType(resourcePath) != Assets::AssetType::Scene)
    {
        Log::Print("NOT A SCENE FILE: " + std::string(resourcePath), "ENGINE", LogType::LOG_ERROR);
        return nullptr;
    }

    auto resolvedPath = project->resolveResourcePath(resourcePath);
    if (!resolvedPath)
        return nullptr;

    auto newScene = createSceneInstance();
    if (!Scene::SceneLoader::load(Utils::pathToUtf8(*resolvedPath), *newScene, assetManager.getRegistry()))
    {
        Log::Print("FAILED TO LOAD SCENE: " + std::string(resourcePath), "ENGINE", LogType::LOG_ERROR);
        newScene.reset();
        assetManager.collectUnusedAssets();
        return nullptr;
    }

    newScene->setResourcePath(std::string(resourcePath));
    newScene->markClean();
    return newScene;
}

bool Engine::loadScene(std::string_view resourcePath)
{
    if (transitionBlocked())
    {
        Log::Print("LIFECYCLE TRANSITION REQUIRES A FRAME BOUNDARY", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    auto newScene = readScene(resourcePath);
    if (!newScene)
        return false;

    activateScene(std::move(newScene));
    Log::Print("ACTIVE SCENE CHANGED TO: " + activeScene->getName(), "ENGINE", LogType::LOG_SUCCESS);
    return true;
}

bool Engine::createEmptyScene(const std::string &name)
{
    if (transitionBlocked())
    {
        Log::Print("LIFECYCLE TRANSITION REQUIRES A FRAME BOUNDARY", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (!isInitialized())
    {
        Log::Print("CANNOT CREATE SCENE BEFORE ENGINE INITIALIZATION", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    auto newScene = createSceneInstance();

    newScene->setName(name.empty() ? "Untitled" : name);

    newScene->clearResourcePath();
    newScene->markClean();

    activateScene(std::move(newScene));
    return true;
}

bool Engine::restoreEditScene(const Scene::SceneSnapshot &snapshot)
{
    auto restored = createSceneInstance();
    if (!restored->restoreScene(snapshot))
    {
        restored.reset();
        assetManager.collectUnusedAssets();
        return false;
    }

    activateScene(std::move(restored));
    return true;
}

void Engine::activateScene(std::unique_ptr<Scene::Scene> newScene, bool newDocument)
{
    releaseActiveScene();
    physicsWorld.resetAccumulator();

    activeScene = std::move(newScene);
    if (newDocument)
    {
        ++sceneGeneration;
    }

    renderer.setScene(activeScene.get());

    renderer.setDirectionalLight(activeScene->getDirectionalLight());

    renderer.setPointLights(activeScene->getPointLights());

        renderer.resetSceneEnvironmentToProjectDefaults();
    frameRenderables.clear();
    syncedEntityDirLight = syncedEntityPointLights = syncedEntitySpotLights = syncedEntityAreaLights =
        syncedEntityEnvironment = false;

    applySimStateToSystems();
}

void Engine::unloadScene()
{
    if (transitionBlocked())
    {
        Log::Print("LIFECYCLE TRANSITION REQUIRES A FRAME BOUNDARY", "ENGINE", LogType::LOG_ERROR);
        return;
    }

    if (!activeScene)
        return;

    syncedEntityDirLight = syncedEntityPointLights = syncedEntitySpotLights = syncedEntityAreaLights =
        syncedEntityEnvironment = false;
    releaseActiveScene();
    ++sceneGeneration;
}

void Engine::releaseActiveScene()
{
    if (!activeScene)
        return;

    activeScene->clear();
    activeScene.reset();

    assetManager.collectUnusedAssets();

    renderer.setScene(nullptr);
    renderer.setPointLights({});
    renderer.setSpotLights({});
    renderer.setAreaLights({});
    renderer.setDirectionalLight(Rendering::DirectionalLight{});
    renderer.resetSceneEnvironmentToProjectDefaults();
    frameRenderables.clear();
}

std::optional<std::string_view> Engine::unsavedEditSceneName() const noexcept
{
    if (editSnapshot)
    {
        if (editSnapshot->dirty)
            return editSnapshot->name;

        return std::nullopt;
    }

    if (activeScene && activeScene->needsSave())
        return activeScene->getName();

    return std::nullopt;
}

bool Engine::saveActiveScene()
{
    if (!activeScene)
    {
        Log::Print("NO ACTIVE SCENE TO SAVE", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (isPlaying())
    {
        Log::Print("CANNOT SAVE WHILE PLAYING", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (!activeScene->hasResourcePath())
    {
        Log::Print("ACTIVE SCENE HAS NO RESOURCEPATH, SAVE AS IS REQUIRED", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    return saveActiveSceneAs(*activeScene->getResourcePath());
}

bool Engine::saveActiveSceneAs(std::string_view resourcePath)
{
    if (isPlaying())
    {
        Log::Print("CANNOT SAVE WHILE PLAYING", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (!project || !activeScene)
    {
        return false;
    }

    if (!resourcePath.starts_with("res://"))
    {
        Log::Print("SCENE PATH MUST USE res://", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (Assets::getAssetType(resourcePath) != Assets::AssetType::Scene)
    {
        Log::Print("SCENE FILE MUST USE .scene EXTENSION", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    auto resolvedPath = project->resolveResourcePath(resourcePath);

    if (!resolvedPath)
    {
        return false;
    }

    std::error_code error;

    std::filesystem::create_directories(resolvedPath->parent_path(), error);
    if (error)
    {
        Log::Print("FAILED TO CREATE SCENE DIRECTORY: " + resolvedPath->parent_path().string(),
                   "ENGINE",
                   LogType::LOG_ERROR);
        return false;
    }

    const std::string name = !activeScene->hasResourcePath() && activeScene->getName() == "Untitled"
                                 ? Utils::pathToUtf8(resolvedPath->stem())
                                 : activeScene->getName();

    if (!Scene::SceneWriter::writeScene(*activeScene,
                                        Utils::pathToUtf8(*resolvedPath),
                                        assetManager.getRegistry(),
                                        name))
    {
        return false;
    }

    activeScene->setName(name);
    activeScene->setResourcePath(std::string(resourcePath));
    activeScene->markClean();
    return true;
}

void Engine::processFixedUpdate(float fixedDt)
{
    gameplayInput.beginStep();

    if (!activeScene)
    {
        return;
    }

    activeScene->getWorld().each([this](flecs::entity entity,
                                        const Scene::PhysicsComponent &physics,
                                        const Scene::PhysicsRuntimeComponent &runtime,
                                        const Scene::TransformComponent &) {
        if (physics.type != Scene::PhysicsBodyType::Static || !runtime.bodyId ||
            entity.has<Scene::CharacterControllerComponent>())
        {
            return;
        }

        const Scene::WorldTransform world = Scene::getWorldTransform(entity);

        physicsWorld.setStaticBodyTransform(*runtime.bodyId,
                                            Physics::BodyTransform{
                                                glm::vec3(world.matrix[3]),
                                                world.rotation,
                                            });
    });

    const auto &moveForward = gameplayInput.control(Project::InputControl::MoveForward);
    const auto &moveBackward = gameplayInput.control(Project::InputControl::MoveBackward);
    const auto &moveLeft = gameplayInput.control(Project::InputControl::MoveLeft);
    const auto &moveRight = gameplayInput.control(Project::InputControl::MoveRight);
    const auto &jump = gameplayInput.control(Project::InputControl::Jump);

    const float forwardAxis = (moveForward.down ? 1.0f : 0.0f) - (moveBackward.down ? 1.0f : 0.0f);
    const float rightAxis = (moveRight.down ? 1.0f : 0.0f) - (moveLeft.down ? 1.0f : 0.0f);
    const bool jumpPressed = jump.pressCount > 0;

    activeScene->getWorld().each([forwardAxis, rightAxis, jumpPressed](
                                     flecs::entity entity,
                                     const Scene::CharacterControllerComponent &config,
                                     Scene::CharacterControllerRuntimeComponent &runtime) {
        if (!runtime.character || !entity.has<Scene::TagActive>() || !entity.has<Scene::TagPlayer>())
        {
            return;
        }

        glm::vec3 moveDirection{0.0f};
        if (forwardAxis != 0.0f || rightAxis != 0.0f)
        {
            const Scene::WorldTransform world = Scene::getWorldTransform(entity);
            glm::vec3 forward = world.rotation * glm::vec3(0.0f, 0.0f, -1.0f);
            forward.y = 0.0f;

            const float forwardLenSq = glm::dot(forward, forward);
            if (std::isfinite(forwardLenSq) && forwardLenSq > 1.0e-8f)
            {
                forward /= std::sqrt(forwardLenSq);
            }
            else
            {
                forward = glm::vec3(0.0f, 0.0f, -1.0f);
            }

            const glm::vec3 right = glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f));
            moveDirection = forward * forwardAxis + right * rightAxis;

            const float moveLenSq = glm::dot(moveDirection, moveDirection);
            if (std::isfinite(moveLenSq) && moveLenSq > 1.0e-8f)
            {
                moveDirection /= std::sqrt(moveLenSq);
            }
            else
            {
                moveDirection = glm::vec3(0.0f);
            }
        }

        const float speed = std::isfinite(config.moveSpeed) && config.moveSpeed > 0.0f ? config.moveSpeed : 0.0f;
        runtime.pendingMove = moveDirection * speed;
        runtime.pendingJump = jumpPressed;
    });

    activeScene->getWorld().each([fixedDt, this](const Scene::CharacterControllerComponent &config,
                                                 Scene::CharacterControllerRuntimeComponent &runtime) {
        if (!runtime.character)
        {
            return;
        }

        JPH::RVec3 charPos = runtime.character->GetPosition();
        runtime.prevPos = glm::vec3(charPos.GetX(), charPos.GetY(), charPos.GetZ());

        runtime.character->UpdateGroundVelocity();

        const bool isOnGround = runtime.character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;

        if (isOnGround)
        {
            runtime.verticalVelocity = 0.0f;
            if (runtime.pendingJump)
            {
                runtime.verticalVelocity = config.jumpVelocity;
            }
        }
        else
        {
            runtime.verticalVelocity += config.gravity * fixedDt;
        }

        const JPH::Vec3 velocity(runtime.pendingMove.x, runtime.verticalVelocity, runtime.pendingMove.z);

        runtime.character->SetLinearVelocity(velocity);

        JPH::CharacterVirtual::ExtendedUpdateSettings settings;

        runtime.character->ExtendedUpdate(fixedDt,
                                          JPH::Vec3(0.0f, config.gravity, 0.0f),
                                          settings,
                                          physicsWorld.getPhysicsSystem()->GetDefaultBroadPhaseLayerFilter(1),
                                          physicsWorld.getPhysicsSystem()->GetDefaultLayerFilter(1),
                                          {},
                                          {},
                                          *physicsWorld.getTempAllocator());

        charPos = runtime.character->GetPosition();

        runtime.currentPos = glm::vec3(charPos.GetX(), charPos.GetY(), charPos.GetZ());
        if (runtime.character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround)
        {
            runtime.verticalVelocity = 0.0f;
        }
        else if (runtime.verticalVelocity > 0.0f && fixedDt > 0.0f)
        {
            const float achievedVerticalVelocity = (runtime.currentPos.y - runtime.prevPos.y) / fixedDt;
            runtime.verticalVelocity = std::min(runtime.verticalVelocity, achievedVerticalVelocity);
        }
        runtime.pendingJump = false;
    });
}

void Engine::applyMouseLook()
{
    if (!activeScene)
        return;

    const auto choice = Scene::findGameCamera(*activeScene);
    const auto parentId = choice.camera ? activeScene->getParent(*choice.camera) : std::nullopt;
    auto head = choice.camera ? activeScene->findEntity(*choice.camera) : std::nullopt;
    auto body = parentId ? activeScene->findEntity(*parentId) : std::nullopt;

    if (!head || !body || !body->has<Scene::TagPlayer>() || !head->has<Scene::TransformComponent>() ||
        !body->has<Scene::TransformComponent>())
        return;

    constexpr float fullTurn = 6.283185307179586f;
    constexpr float maxPitch = 1.5533430342749532f; // 89 degrees

    const auto &look = gameplayInput.map().look;
    const float step = look.sensitivity * (fullTurn / 360.0f);
    const float dx = Core::Input::getMouseDeltaX();
    const float dy = Core::Input::getMouseDeltaY() * (look.invertY ? -1.0f : 1.0f);

    auto &bodyTransform = body->get_mut<Scene::TransformComponent>();
    auto &headTransform = head->get_mut<Scene::TransformComponent>();
    bodyTransform.rotation.y = std::remainder(bodyTransform.rotation.y - dx * step, fullTurn);
    headTransform.rotation.x = std::clamp(headTransform.rotation.x + dy * step, -maxPitch, maxPitch);
}

void Engine::applySimStateToSystems()
{
    if (!activeScene)
        return;
    const bool gameActive = isSimulating();
    auto &world = activeScene->getWorld();

    std::vector<flecs::entity> systems;
    world.query_builder()
        .with<Scene::GameplaySystem>()
        .with(flecs::Disabled)
        .optional()
        .build()
        .each([&](flecs::entity system) { systems.push_back(system); });

    for (flecs::entity system : systems)
    {
        if (gameActive)
        {
            system.enable();
        }
        else
        {
            system.disable();
        }
    }
}

void Engine::setSimulationState(SimulationState state)
{
    simState = state;
    applySimStateToSystems();
}

void Engine::stepSimulation()
{
    if (worldMode != WorldMode::Play || simState != SimulationState::Paused)
    {
        return;
    }

    simState = SimulationState::Stepping;
    applySimStateToSystems();
}

void Engine::setWorldMode(WorldMode mode)
{
    if (worldMode == mode)
    {
        return;
    }

    worldMode = mode;
    applySimStateToSystems();
}

void Engine::addSystemRegistration(SystemRegistration registration, void *context)
{
    if (!registration)
    {
        return;
    }

    if (transitionBlocked())
    {
        Log::Print("CANNOT REGISTER SYSTEMS DURING CALLBACK DISPATCH OR SIMULATION", "ENGINE", LogType::LOG_ERROR);
        return;
    }

    systemRegistrations.push_back({registration, context});
    if (activeScene)
    {
        const ScopedFlag dispatch(dispatchingRegistrations);
        registration(context, activeScene->getWorld(), *this);
        applySimStateToSystems();
    }
}

bool Engine::play()
{
    return startPlay(nullptr, std::nullopt);
}

bool Engine::playFromSnapshot(const Scene::SceneSnapshot &snapshot)
{
    return startPlay(&snapshot, std::nullopt);
}

bool Engine::playFromFile(std::string_view resourcePath)
{
    return startPlay(nullptr, resourcePath);
}

bool Engine::startPlay(const Scene::SceneSnapshot *target, std::optional<std::string_view> resourcePath)
{
    if (transitionBlocked())
    {
        Log::Print("LIFECYCLE TRANSITION REQUIRES A FRAME BOUNDARY", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (transformOwner)
    {
        Log::Print("CANNOT PLAY DURING TRANSFORM PREVIEW", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (!activeScene || isPlaying() || worldMode != WorldMode::Edit)
    {
        Log::Print("PLAY NEEDS AN ACTIVE SCENE IN EDIT MODE", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    auto snapshot = std::make_unique<Scene::SceneSnapshot>(activeScene->captureScene());
    auto playScene = resourcePath ? readScene(*resourcePath) : createSceneInstance();
    if (!playScene)
        return false;

    if (!resourcePath && !playScene->restoreScene(target ? *target : *snapshot))
    {
        Log::Print("FAILED TO BUILD THE PLAY SCENE", "ENGINE", LogType::LOG_ERROR);
        playScene.reset();
        assetManager.collectUnusedAssets();
        return false;
    }

    editGeneration = sceneGeneration;
    editSnapshot = std::move(snapshot);
    worldMode = WorldMode::Play;
    simState = SimulationState::Running;
    gameplayInput.setMap(project->getConfig().input);
    activateScene(std::move(playScene), target != nullptr || resourcePath.has_value());

    Log::Print("Play", "ENGINE", LogType::LOG_INFO);
    return true;
}

bool Engine::stop()
{
    if (transitionBlocked())
    {
        Log::Print("LIFECYCLE TRANSITION REQUIRES A FRAME BOUNDARY", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    if (!isPlaying())
    {
        Log::Print("STOP CALLED WHILE NOT PLAYING", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    auto editScene = createSceneInstance();
    if (!editScene->restoreScene(*editSnapshot))
    {
        Log::Print("FAILED TO RESTORE THE EDIT SCENE, STILL PLAYING", "ENGINE", LogType::LOG_ERROR);
        return false;
    }

    editSnapshot.reset();
    worldMode = WorldMode::Edit;
    activateScene(std::move(editScene), false);
    sceneGeneration = editGeneration;

    Log::Print("Stop", "ENGINE", LogType::LOG_INFO);
    return true;
}

void Engine::run()
{
    if (state != EngineState::Initialized)
    {
        Log::Print(" ENGINE MUST BE INITIALISED BEFORE RUNNING", "ENGINE", LogType::LOG_ERROR);
        return;
    }

    if (!glfwWindow || !activeScene)
    {
        Log::Print(" ENGINE RUNTIME STATE IS INVALID", "ENGINE", LogType::LOG_ERROR);
        return;
    }

    state = EngineState::Running;
    lastFrame = glfwGetTime();

    while (!shouldClose())
    {
        update();
        render();
        present();
    }

    if (state == EngineState::Running)
    {
        state = EngineState::Initialized;
    }
}

bool Engine::shouldClose() const
{
    return !glfwWindow || glfwWindowShouldClose(glfwWindow);
}

void Engine::update()
{
    if (!prepareFrame())
        return;

    const bool focused = glfwGetWindowAttrib(glfwWindow, GLFW_FOCUSED) == GLFW_TRUE;
    bool captured = glfwGetInputMode(glfwWindow, GLFW_CURSOR) == GLFW_CURSOR_DISABLED;

    if (captured && (!focused || Core::Input::isKeyPressed(GLFW_KEY_ESCAPE)))
    {
        glfwSetInputMode(glfwWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        captured = false;
    }
    else if (!captured && focused && Core::Input::isMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT))
    {
        glfwSetInputMode(glfwWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        Core::Input::suppressMouseButtonUntilRelease(GLFW_MOUSE_BUTTON_LEFT);
        Core::Input::resetMouseTracking();
        captured = true;
    }

    advanceSimulation(captured);
}

bool Engine::prepareFrame()
{
    if (state == EngineState::Uninitialized || !glfwWindow)
    {
        return false;
    }

    applyPendingTransition();
    if (state == EngineState::Uninitialized || !glfwWindow)
    {
        return false;
    }

    const double currentFrame = glfwGetTime();
    if (lastFrame <= 0.0)
    {
        lastFrame = currentFrame; // first frame
    }
    deltaTime = static_cast<float>(currentFrame - lastFrame);
    lastFrame = currentFrame;

    Core::Input::update();
    Core::Audio::update();

    return true;
}

void Engine::advanceSimulation(bool acceptInput, std::optional<float> deltaTimeOverride)
{
    if (state == EngineState::Uninitialized || !glfwWindow)
        return;

    struct RestoreInput
    {
        bool previous;

        ~RestoreInput()
        {
            (void)Core::Input::setEnabled(previous);
        }
    };

    const RestoreInput restoreInput{Core::Input::setEnabled(acceptInput)};

    const float frameDt = deltaTimeOverride.value_or(deltaTime);
    const float simulationDt = simState == SimulationState::Stepping ? physicsWorld.fixedDeltaTime() : frameDt;

    if (acceptInput && worldMode == WorldMode::Play && simState == SimulationState::Running)
    {
        gameplayInput.gather();
        applyMouseLook();
    }
    else
        gameplayInput.discard();

    {
        const ScopedFlag progress(progressingSimulation);

        if (isSimulating())
        {
            physicsWorld.step(simulationDt);
        }

        if (activeScene)
        {
            activeScene->getWorld().progress(simulationDt);
        }
    }

    if (simState == SimulationState::Stepping)
    {
        simState = SimulationState::Paused;
        applySimStateToSystems();
    }

    if (updateCallback)
    {
        updateCallback(updateContext, frameDt);
    }

    applyPendingTransition();
}

void Engine::resetFrameTiming() noexcept
{
    deltaTime = 0.0f;
    lastFrame = glfwInitialized ? glfwGetTime() : 0.0;
}

void Engine::refreshSceneTransforms()
{
    if (!activeScene || progressingSimulation)
        return;

    auto &world = activeScene->getWorld();
    const auto system = world.lookup("TransformSystem");

    if (system)
    {
        ecs_run(world.c_ptr(), system.id(), 0.0f, nullptr);
    }
}

void Engine::render(std::span<const Rendering::OverlayVertex> overlayVertices, const Rendering::ModelPreview &preview)
{
    if (state == EngineState::Uninitialized || !glfwWindow)
    {
        return;
    }

    int fbw = 0;
    int fbh = 0;
    glfwGetFramebufferSize(glfwWindow, &fbw, &fbh);

    frameRenderables.clear();
    if (fbw <= 0 || fbh <= 0)
    {
        return;
    }

    auto status = Scene::GameCameraStatus::Editor;
    if (worldMode == WorldMode::Play)
    {
        status = activeScene ? gameCamera.updateFromScene(*activeScene) : Scene::GameCameraStatus::Missing;
    }

    if (status != gameCameraStatus)
    {
        const auto message = Scene::gameCameraMessage(status);
        if (!message.empty())
            Log::Print(std::string{message}, "ENGINE", LogType::LOG_WARNING);
    }

    gameCameraStatus = status;

    if (status == Scene::GameCameraStatus::Ready)
        renderer.setCamera(gameCamera);
    else if (camera)
        renderer.setCamera(*camera);

    renderer.setViewmodelPassActive(status == Scene::GameCameraStatus::Ready);

    if (activeScene)
    {
        activeScene->getWorld().each([&](flecs::entity e,
                                         const Scene::TransformComponent &transform,
                                         const Scene::MeshComponent &,
                                         const Scene::MeshRuntimeComponent &meshRuntime) {
            if (!e.has<Scene::TagActive>())
            {
                return;
            }

            Rendering::Model *model = assetManager.getModel(meshRuntime.model);
            if (!model)
            {
                return;
            }

            bool isViewmodel = false;
            float viewmodelFov = 60.0f;
            float viewmodelNearPlane = 0.01f;
            for (flecs::entity cur = e; cur && cur.is_alive(); cur = cur.parent())
            {
                if (const auto *vm = cur.try_get<Scene::ViewmodelComponent>())
                {
                    isViewmodel = true;
                    viewmodelFov = vm->fov;
                    viewmodelNearPlane = vm->nearPlane;
                    break;
                }
            }

            const auto *identity = e.try_get<Scene::EntityIdentityComponent>();
            const Assets::MaterialAsset *materialOverride = assetManager.getMaterialAsset(meshRuntime.material);

            frameRenderables.push_back({model,
                                        materialOverride,
                                        transform.cachedModelMatrix,
                                        transform.cachedNormalMatrix,
                                        model->boundsMin,
                                        model->boundsMax,
                                        identity ? identity->id : Scene::EntityId{},
                                        isViewmodel,
                                        viewmodelFov,
                                        viewmodelNearPlane});
        });

        bool hasEntityDir = false;
        Rendering::DirectionalLight entitySun{};
        activeScene->getWorld().each([&](flecs::entity e,
                                         const Scene::TransformComponent &transform,
                                         const Scene::DirectionalLightComponent &light) {
            if (!e.has<Scene::TagActive>() || hasEntityDir)
                return;
            const glm::vec3 fwd = -glm::vec3(transform.cachedModelMatrix[2]);
            const float len = glm::length(fwd);
            entitySun.direction = len > 1e-4f ? (fwd / len) : glm::vec3(-0.2f, -1.0f, -0.3f);
            entitySun.color = light.color;
            entitySun.intensity = light.intensity;
            entitySun.castShadows = light.castShadows;
            hasEntityDir = true;
        });
        if (hasEntityDir)
        {
            renderer.setDirectionalLight(entitySun);
            syncedEntityDirLight = true;
        }
        else if (syncedEntityDirLight)
        {
            renderer.setDirectionalLight(activeScene->getDirectionalLight());
            syncedEntityDirLight = false;
        }
        framePointLights.clear();
        bool hasEntityPoint = false;
        activeScene->getWorld().each([&](flecs::entity e,
                                         const Scene::TransformComponent &transform,
                                         const Scene::PointLightComponent &light) {
            if (!e.has<Scene::TagActive>())
                return;
            if (!hasEntityPoint)
            {
                framePointLights = activeScene->getPointLights();
                hasEntityPoint = true;
            }
            Rendering::PointLight pl{};
            pl.position = glm::vec3(transform.cachedModelMatrix[3]);
            pl.color = light.color;
            pl.intensity = light.intensity;
            pl.radius = light.radius;
            pl.castShadows = light.castShadows;
            framePointLights.push_back(pl);
        });
        if (hasEntityPoint)
        {
            renderer.setPointLights(framePointLights);
            syncedEntityPointLights = true;
        }
        else if (syncedEntityPointLights)
        {
            renderer.setPointLights(activeScene->getPointLights());
            syncedEntityPointLights = false;
        }
        frameSpotLights.clear();
        activeScene->getWorld().each([&](flecs::entity e,
                                         const Scene::TransformComponent &transform,
                                         const Scene::SpotLightComponent &light) {
            if (!e.has<Scene::TagActive>())
                return;
            const glm::vec3 fwd = -glm::vec3(transform.cachedModelMatrix[2]);
            const float len = glm::length(fwd);
            Rendering::SpotLight sl{};
            sl.position = glm::vec3(transform.cachedModelMatrix[3]);
            sl.direction = len > 1e-4f ? (fwd / len) : glm::vec3(0.0f, -1.0f, 0.0f);
            sl.color = light.color;
            sl.intensity = light.intensity;
            sl.range = light.range;
            sl.innerConeDegrees = light.innerConeDegrees;
            sl.outerConeDegrees = light.outerConeDegrees;
            sl.castShadows = light.castShadows;
            frameSpotLights.push_back(sl);
        });
        if (!frameSpotLights.empty())
        {
            renderer.setSpotLights(frameSpotLights);
            syncedEntitySpotLights = true;
        }
        else if (syncedEntitySpotLights)
        {
            renderer.setSpotLights({});
            syncedEntitySpotLights = false;
        }
        frameAreaLights.clear();
        activeScene->getWorld().each([&](flecs::entity e,
                                         const Scene::TransformComponent &transform,
                                         const Scene::AreaLightComponent &light) {
            if (!e.has<Scene::TagActive>())
                return;
            const glm::mat4 &m = transform.cachedModelMatrix;
            const glm::vec3 rRaw = -glm::vec3(m[0]); // cross(-X, +Y) == -Z forward!
            const glm::vec3 uRaw = glm::vec3(m[1]);
            Rendering::AreaLight al{};
            al.position = glm::vec3(m[3]);
            al.right = glm::length(rRaw) > 1e-4f ? glm::normalize(rRaw) : glm::vec3(-1.0f, 0.0f, 0.0f);
            al.up = glm::length(uRaw) > 1e-4f ? glm::normalize(uRaw) : glm::vec3(0.0f, 1.0f, 0.0f);
            al.color = light.color;
            al.intensity = light.intensity;
            al.width = light.width;
            al.height = light.height;
            al.range = light.range;
            al.twoSided = light.twoSided;
            frameAreaLights.push_back(al);
        });
        if (!frameAreaLights.empty())
        {
            renderer.setAreaLights(frameAreaLights);
            syncedEntityAreaLights = true;
        }
        else if (syncedEntityAreaLights)
        {
            renderer.setAreaLights({});
            syncedEntityAreaLights = false;
        }

        bool hasEntityEnv = false;
        Rendering::SceneEnvironmentSettings entityEnv{};
        activeScene->getWorld().each([&](flecs::entity e, const Scene::SceneEnvironmentComponent &env) {
            if (!e.has<Scene::TagActive>() || hasEntityEnv)
                return;
            entityEnv = env;
            hasEntityEnv = true;
        });
        if (hasEntityEnv)
        {
            if (entityEnv.skyTexturePath != cachedEntitySkyPath)
            {
                cachedEntitySkyPath = entityEnv.skyTexturePath;
                cachedResolvedEntitySkyPath.clear();
                if (!cachedEntitySkyPath.empty() && project)
                {
                    if (const auto resolved = project->resolveResourcePath(cachedEntitySkyPath))
                    {
                        cachedResolvedEntitySkyPath = resolved->lexically_normal();
                    }
                }
            }
            renderer.setSceneEnvironment(entityEnv, cachedResolvedEntitySkyPath);
            syncedEntityEnvironment = true;
        }
        else if (syncedEntityEnvironment)
        {
            renderer.resetSceneEnvironmentToProjectDefaults();
            syncedEntityEnvironment = false;
            cachedEntitySkyPath.clear();
            cachedResolvedEntitySkyPath.clear();
        }
    }

    int x{};
    int y{};
    int w = fbw;
    int h = fbh;
    if (viewportWidth > 0 && viewportHeight > 0)
    {
        x = std::clamp(viewportX, 0, fbw - 1);
        y = std::clamp(viewportY, 0, fbh - 1);
        w = std::min(viewportWidth, fbw - x);
        h = std::min(viewportHeight, fbh - y);
    }

    renderer.render(static_cast<unsigned int>(w),
                    static_cast<unsigned int>(h),
                    deltaTime,
                    frameRenderables,
                    x,
                    fbh - (y + h),
                    overlayVertices,
                    preview);
}

void Engine::setViewportRect(int x, int y, int width, int height)
{
    viewportX = x;
    viewportY = y;
    viewportWidth = width;
    viewportHeight = height;
}

void Engine::present()
{
    if (!glfwWindow)
    {
        return;
    }

    glfwSwapBuffers(glfwWindow);
    glfwPollEvents();
}

void Engine::setUpdateCallback(UpdateCallback callback, void *context)
{
    updateCallback = callback;
    updateContext = context;
}

void Engine::setRaycastCallback(RaycastCallback callback, void *context)
{
    raycastCallback = callback;
    raycastContext = context;
}
} // namespace Cthulhu
