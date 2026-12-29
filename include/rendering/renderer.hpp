#pragma once

#include <span>
#include <vector>

#include "camera.hpp"
#include "krakenPipeline.hpp"
#include "renderContext.hpp"
#include "renderTypes.hpp"

namespace Cthulhu::Scene
{
class Scene;
}

namespace Cthulhu::Project
{
    class Project;
}

namespace Cthulhu::Rendering
{
class Renderer
{
  public:
    void setScene(Cthulhu::Scene::Scene *scene);
    bool init(GLFWwindow *window, Scene::Camera *camera, const RenderConfig &config);
    void addPointLight(const PointLight &light);
    void setDirectionalLight(const DirectionalLight &light);
    void setPointLights(const std::vector<PointLight> &lights);
    void addSpotLight(const SpotLight &light);
    void setSpotLights(const std::vector<SpotLight> &lights);
    void addAreaLight(const AreaLight &light);
    void setAreaLights(const std::vector<AreaLight> &lights);
    void setOutlineTargets(std::span<const Scene::EntityId> entities);
    void setBillboardIcons(std::span<const BillboardIcon> icons);
    void render(unsigned int width,
                unsigned int height,
                float deltaTime,
                const std::vector<Renderable> &renderables,
                int destX = 0,
                int destY = 0,
                std::span<const OverlayVertex> overlayVertices = {},
                const ModelPreview &preview = {});
    void addDebugLine(const glm::vec3 &start, const glm::vec3 &end, const glm::vec3 &color, float duration = 0.0f);
    void shutdown();

    void setCamera(Scene::Camera &value) noexcept
    {
        camera = &value;
    }

    void setGridVisible(bool visible) noexcept
    {
        gridVisible = visible;
    }

    void setViewmodelPassActive(bool active) noexcept
    {
        viewmodelPassActive = active;
    }

    void setScreenClearColor(const glm::vec4 &color) noexcept
    {
        screenClearColor = color;
    }

    void setRenderingSettings(const Project::ProjectRenderingSettings &settings)
    {
        context.setRenderingSettings(settings);
        if (!hasSceneEnvironmentOverride)
        {
            sceneEnvironment = makeFallbackEnvironment(settings);
        }
    }

    void setSceneEnvironment(const SceneEnvironmentSettings &environment,
                             std::filesystem::path resolvedSkyTexturePath = {})
    {
        sceneEnvironment = environment;
        resolvedSkyPath = std::move(resolvedSkyTexturePath);
        hasSceneEnvironmentOverride = true;
    }

    void resetSceneEnvironmentToProjectDefaults()
    {
        sceneEnvironment = makeFallbackEnvironment(context.getConfig().rendering);
        resolvedSkyPath.clear();
        hasSceneEnvironmentOverride = false;
    }

    [[nodiscard]] const SceneEnvironmentSettings &getSceneEnvironment() const noexcept
    {
        return sceneEnvironment;
    }

    [[nodiscard]] bool hasSceneEnvironment() const noexcept
    {
        return hasSceneEnvironmentOverride;
    }

    [[nodiscard]] const RenderConfig &getConfig() const noexcept
    {
        return context.getConfig();
    }

    [[nodiscard]] KrakenPipeline &getPipeline() noexcept
    {
        return pipeline;
    }

    [[nodiscard]] const KrakenPipeline &getPipeline() const noexcept
    {
        return pipeline;
    }

    [[nodiscard]] const RenderContext &getContext() const noexcept
    {
        return context;
    }

    void setProject(const Project::Project *activeProject) noexcept
    {
        if (project != activeProject)
        {
            project = activeProject;
            context.invalidateMaterialTextureCache();
        }
    }

    void invalidateMaterialTextureCache() noexcept
    {
        context.invalidateMaterialTextureCache();
    }

  private:
    GLFWwindow *window = nullptr;
    const Project::Project *project = nullptr;
    Cthulhu::Scene::Scene *scene = nullptr;
    Scene::Camera *camera = nullptr;

    glm::mat4 projection{1.0f};
    glm::mat4 view{1.0f};

    RenderContext context{};
    KrakenPipeline pipeline{};
    RenderQueues frameQueues_{};

    std::vector<Scene::EntityId> outlineTargets;
    std::vector<BillboardIcon> billboardIcons;
    SceneEnvironmentSettings sceneEnvironment{};
    std::filesystem::path resolvedSkyPath{};
    bool hasSceneEnvironmentOverride = false;
    DirectionalLight sunLight;
    std::vector<PointLight> pointLights;
    std::vector<SpotLight> spotLights;
    std::vector<AreaLight> areaLights;

    bool gridVisible = false;
    bool viewmodelPassActive = false;
    glm::vec4 screenClearColor{0.0f, 0.0f, 0.0f, 1.0f};

    std::vector<DebugVertex> debugLines;
    std::vector<PersistentLine> persistentLines;
};
} // namespace Cthulhu::Rendering
