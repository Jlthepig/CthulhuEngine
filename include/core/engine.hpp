#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "assetManager.hpp"
#include "componentRegistry.hpp"
#include "gameplayInput.hpp"
#include "physics.hpp"
#include "project.hpp"
#include "renderer.hpp"

struct GLFWwindow;

namespace Cthulhu::Scene
{
class Scene;
class Camera;
struct SceneSnapshot;
} // namespace Cthulhu::Scene

namespace Cthulhu::Core
{
class Window;
}

namespace Cthulhu::Scribe
{
class Session;
}

namespace Cthulhu
{
enum class EngineState
{
    Uninitialized,
    Initialized,
    Running,
    ShuttingDown
};

enum SimulationState
{
    Running,
    Paused,
    Stepping,
};

enum class WorldMode : uint8_t
{
    Edit,
    Play
};

enum class EngineTransition
{
    LoadScene,
    CreateEmptyScene,
    UnloadScene,
    Play,
    Stop,
    Shutdown
};

class Engine
{
  public:
    using UpdateCallback = void (*)(void *context, float deltaTime);
    using RaycastCallback = void (*)(void *context, const Physics::RaycastHitInfo &hit);

    Engine();
    ~Engine();

    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    bool init(const std::filesystem::path &projectFilePath, bool maximised = false);
    void run();
    void shutdown();
    [[nodiscard]] bool requestTransition(EngineTransition transition, std::string argument = {});

    // we split one frame to allow OctoGui to draw the ui between render() and run()
    bool shouldClose() const;
    void update();
    [[nodiscard]] bool prepareFrame();
    void advanceSimulation(bool acceptInput = true, std::optional<float> deltaTimeOverride = std::nullopt);
    void refreshSceneTransforms();
    void render(std::span<const Rendering::OverlayVertex> overlayVertices = {},
                const Rendering::ModelPreview &preview = {}); // 3d
    void present(); // swap bufferes and poll window events
    void setViewportRect(int x, int y, int width, int height);

    bool loadScene(std::string_view resourcePath);
    bool createEmptyScene(const std::string &name = "Untitled");
    void unloadScene();

    [[nodiscard]] std::optional<std::string_view> unsavedEditSceneName() const noexcept;

    bool saveActiveScene();
    bool saveActiveSceneAs(std::string_view resourcePath);

    void setUpdateCallback(UpdateCallback callback, void *context = nullptr);
    void setRaycastCallback(RaycastCallback callback, void *context = nullptr);

    void triggerRaycastCallback(const Physics::RaycastHitInfo &hit)
    {
        if (raycastCallback)
        {
            raycastCallback(raycastContext, hit);
        }
    }

    using SystemRegistration = void (*)(void *context, flecs::world &world, Engine &engine);
    void addSystemRegistration(SystemRegistration registration, void *context = nullptr);

    void processFixedUpdate(float fixedDt);

    EngineState getState() const
    {
        return state;
    }

    bool isInitialized() const
    {
        return state != EngineState::Uninitialized;
    }

    void setSimulationState(SimulationState state);

    SimulationState getSimulationState() const
    {
        return simState;
    }

    void stepSimulation();

    void setWorldMode(WorldMode mode);

    WorldMode getWorldMode() const
    {
        return worldMode;
    }

    bool isSimulating() const
    {
        return worldMode == WorldMode::Play &&
               (simState == SimulationState::Running || simState == SimulationState::Stepping);
    }

    bool play();
    bool playFromSnapshot(const Scene::SceneSnapshot &snapshot);
    bool playFromFile(std::string_view resourcePath);
    bool stop();

    bool isPlaying() const
    {
        return editSnapshot != nullptr;
    }

    bool hasTransformOwner() const
    {
        return transformOwner != nullptr;
    }

    void setTransformOwner(Scribe::Session *owner)
    {
        transformOwner = owner;
    }

    Scribe::Session *getTransformOwner() const
    {
        return transformOwner;
    }

    Scene::Camera *getCamera()
    {
        return camera;
    }

    Scene::GameCameraStatus getGameCameraStatus() const noexcept
    {
        return gameCameraStatus;
    }

    Core::Window *getWindow()
    {
        return window;
    }

    Rendering::Renderer &getRenderer()
    {
        return renderer;
    }

    Physics::PhysicsWorld &getPhysicsWorld()
    {
        return physicsWorld;
    }

    const Core::GameplayInput &getGameplayInput() const
    {
        return gameplayInput;
    }

    Assets::AssetManager &getAssetManager()
    {
        return assetManager;
    }

    Scene::ComponentRegistry &getComponentRegistry()
    {
        return componentRegistry;
    }

    const Scene::ComponentRegistry &getComponentRegistry() const
    {
        return componentRegistry;
    }

    Scene::Scene *getActiveScene()
    {
        return activeScene.get();
    }

    const Scene::Scene *getActiveScene() const
    {
        return activeScene.get();
    }

    bool hasActiveScene() const
    {
        return activeScene != nullptr;
    }

    uint64_t getSceneGeneration() const
    {
        return sceneGeneration;
    }

    const Project::Project *getProject() const
    {
        return project ? &*project : nullptr;
    }

    const std::filesystem::path &getEngineResourceRoot() const
    {
        return engineResourceRoot;
    }

    void resetFrameTiming() noexcept;

    float getDeltaTime() const
    {
        return deltaTime;
    }

  private:
    friend class Scribe::Session;

    std::optional<Cthulhu::Project::Project> project;
    std::filesystem::path engineResourceRoot;

    Rendering::Renderer renderer;
    Physics::PhysicsWorld physicsWorld;
    Core::GameplayInput gameplayInput;
    Assets::AssetManager assetManager;
    Scene::ComponentRegistry componentRegistry;

    Scene::Camera *camera = nullptr;
    Scene::Camera gameCamera{};
    Scene::GameCameraStatus gameCameraStatus = Scene::GameCameraStatus::Editor;

    Core::Window *window = nullptr;
    GLFWwindow *glfwWindow = nullptr;

    Scribe::Session *transformOwner = nullptr;

    std::unique_ptr<Scene::Scene> createSceneInstance();
    std::unique_ptr<Scene::Scene> readScene(std::string_view resourcePath);
    bool startPlay(const Scene::SceneSnapshot *target, std::optional<std::string_view> resourcePath);

    bool restoreEditScene(const Scene::SceneSnapshot &snapshot);
    void activateScene(std::unique_ptr<Scene::Scene> newScene, bool newDocument = true);
    void releaseActiveScene();

    std::unique_ptr<Cthulhu::Scene::Scene> activeScene;
    uint64_t sceneGeneration{};
    std::unique_ptr<Scene::SceneSnapshot> editSnapshot;
    uint64_t editGeneration{};

    std::vector<Rendering::Renderable> frameRenderables;
    std::vector<Rendering::PointLight> framePointLights;
    std::vector<Rendering::SpotLight> frameSpotLights;
    std::vector<Rendering::AreaLight> frameAreaLights;
    bool syncedEntityDirLight = false;
    bool syncedEntityPointLights = false;
    bool syncedEntitySpotLights = false;
    bool syncedEntityAreaLights = false;
    bool syncedEntityEnvironment = false;
    std::string cachedEntitySkyPath;
    std::filesystem::path cachedResolvedEntitySkyPath;
    int viewportX{};
    int viewportY{};
    int viewportWidth{};
    int viewportHeight{};

    UpdateCallback updateCallback = nullptr;
    void *updateContext = nullptr;

    RaycastCallback raycastCallback = nullptr;
    void *raycastContext = nullptr;

    struct SystemRegistrationEntry
    {
        SystemRegistration registration = nullptr;
        void *contex = nullptr;
    };

    std::vector<SystemRegistrationEntry> systemRegistrations;

    struct TransitionRequest
    {
        EngineTransition transition;
        std::string argument;
    };

    std::optional<TransitionRequest> pendingTransition;
    bool progressingSimulation = false;
    bool dispatchingRegistrations = false;
    bool dispatchingEdits = false;

    [[nodiscard]] bool transitionBlocked() const;
    void applyPendingTransition();

    EngineState state = EngineState::Uninitialized;
    bool glfwInitialized = false;
    bool physicsInitialized = false;
    bool audioInitialized = false;
    bool rendererInitialized = false;

    SimulationState simState = SimulationState::Running;
    WorldMode worldMode = WorldMode::Play;
    void applySimStateToSystems();

    void applyMouseLook();

    float deltaTime{};
    double lastFrame{};
};
} // namespace Cthulhu
