#include <algorithm>
#include <memory>

#include <ext/matrix_clip_space.hpp>

#include "krakenPasses.hpp"
#include "log_utils.hpp"
#include "renderer.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
void Renderer::setScene(Cthulhu::Scene::Scene *scene)
{
    this->scene = scene;
    outlineTargets.clear();
    billboardIcons.clear();
}

void Renderer::setOutlineTargets(std::span<const Scene::EntityId> entities)
{
    outlineTargets.assign(entities.begin(), entities.end());
}

void Renderer::setBillboardIcons(std::span<const BillboardIcon> icons)
{
    billboardIcons.assign(icons.begin(), icons.end());
}

bool Renderer::init(GLFWwindow *window, Scene::Camera *camera, const RenderConfig &config)
{
    this->window = window;
    this->camera = camera;

    if (!context.init(window, config))
    {
        return false;
    }

    sceneEnvironment = makeFallbackEnvironment(config.rendering);
    hasSceneEnvironmentOverride = false;
    context.setDirectionalLightDir(sunLight.direction);

    pipeline.shutdown();
    pipeline.addPass(std::make_unique<ShadowPass>());
    pipeline.addPass(std::make_unique<DepthPrepass>());
    pipeline.addPass(std::make_unique<TileLightCullPass>());
    pipeline.addPass(std::make_unique<AmbientOcclusionPass>());
    pipeline.addPass(std::make_unique<SsrPass>());
    pipeline.addPass(std::make_unique<ForwardGeometryPass>());
    pipeline.addPass(std::make_unique<SkyboxPass>());
    pipeline.addPass(std::make_unique<ForwardTransparentPass>());
    pipeline.addPass(std::make_unique<ViewmodelPass>());
    pipeline.addPass(std::make_unique<BloomPass>());
    pipeline.addPass(std::make_unique<PostProcessPass>());
    pipeline.addPass(std::make_unique<SmaaPass>());
    pipeline.addPass(std::make_unique<EditorScenePass>());
    pipeline.addPass(std::make_unique<DebugLinePass>());
    pipeline.addPass(std::make_unique<EditorOverlayPass>());
    pipeline.addPass(std::make_unique<PresentPass>());

    if (!pipeline.init(context))
    {
        pipeline.shutdown();
        context.shutdown();
        return false;
    }

    Log::Print("Renderer Initialized Successfully", "ENGINE", LogType::LOG_SUCCESS);
    return true;
}

void Renderer::addPointLight(const PointLight &light)
{
    pointLights.push_back(light);
}

void Renderer::render(unsigned int width,
                      unsigned int height,
                      float deltaTime,
                      const std::vector<Renderable> &renderables,
                      int destX,
                      int destY,
                      std::span<const OverlayVertex> overlayVertices,
                      const ModelPreview &preview)
{
    if (width == 0 || height == 0)
    {
        return;
    }

    const RenderConfig &config = context.getConfig();

    RenderView frameView{};
    frameView.width = width;
    frameView.height = height;
    frameView.destX = destX;
    frameView.destY = destY;
    frameView.deltaTime = deltaTime;
    frameView.nearPlane = config.nearPlane;
    frameView.farPlane = config.farPlane;
    frameView.clearColor = sceneEnvironment.backgroundMode == BackgroundMode::CustomColor
                               ? glm::vec4(sceneEnvironment.backgroundColor * std::max(sceneEnvironment.backgroundEnergy, 0.0f), 1.0f)
                               : config.clearColor;
    frameView.screenClearColor = screenClearColor;
    frameView.gridVisible = gridVisible;
    frameView.gridSpacing = config.gridSpacing;
    frameView.viewmodelPassActive = viewmodelPassActive;
    frameView.fogColor = sceneEnvironment.fogColor;
    frameView.fogDensity = sceneEnvironment.fogEnabled ? std::max(sceneEnvironment.fogDensity, 0.0f) : 0.0f;
    frameView.fogStart = std::max(sceneEnvironment.fogStart, 0.0f);
    frameView.fogHeight = sceneEnvironment.fogHeight;
    frameView.fogHeightFalloff = std::max(sceneEnvironment.fogHeightFalloff, 0.0f);
    frameView.fogSunScatter = std::clamp(sceneEnvironment.fogSunScatter, 0.0f, 1.0f);
    frameView.fogSkyAffect = std::clamp(sceneEnvironment.fogSkyAffect, 0.0f, 1.0f);

    if (camera != nullptr)
    {
        frameView.fovDegrees = camera->getFov();
        frameView.cameraPosition = camera->getPosition();
        projection = glm::perspective(glm::radians(frameView.fovDegrees),
                                      static_cast<float>(width) / static_cast<float>(height),
                                      config.nearPlane,
                                      config.farPlane);
        view = camera->getViewMatrix();
    }

    frameView.projection = projection;
    frameView.view = view;
    frameView.updateDerived();
    buildRenderQueues(renderables, frameView, frameQueues_);

    RenderScene frameScene{};
    frameScene.renderables = renderables;
    frameScene.queues = &frameQueues_;
    frameScene.environment = sceneEnvironment;
    frameScene.project = project;
    frameScene.resolvedSkyPath = resolvedSkyPath;
    frameScene.sunLight = sunLight;
    frameScene.pointLights = pointLights;
    frameScene.spotLights = spotLights;
    frameScene.areaLights = areaLights;
    frameScene.outlineTargets = outlineTargets;
    frameScene.overlayVertices = overlayVertices;
    frameScene.billboardIcons = billboardIcons;
    frameScene.preview = preview;
    frameScene.debugLines = &debugLines;
    frameScene.persistentLines = &persistentLines;

    if (!context.beginFrame(width, height, frameScene))
    {
        return;
    }

    pipeline.execute(context, frameScene, frameView);
}

void Renderer::shutdown()
{
    pipeline.shutdown();
    context.shutdown();
    outlineTargets.clear();
    billboardIcons.clear();
    debugLines.clear();
    persistentLines.clear();
    frameQueues_.clear();
    window = nullptr;
    camera = nullptr;
    scene = nullptr;
    project = nullptr;

    Log::Print("Renderer shutdown successfully", "ENGINE", LogType::LOG_SUCCESS);
}

void Renderer::addDebugLine(const glm::vec3 &start, const glm::vec3 &end, const glm::vec3 &color, float duration)
{
    if (duration <= 0.0f)
    {
        // (disappears next frame)
        debugLines.push_back({start, color});
        debugLines.push_back({end, color});
    }
    else
    {
        // (stays on screen)
        persistentLines.push_back({start, end, color, duration});
    }
}

void Renderer::setDirectionalLight(const DirectionalLight &light)
{
    sunLight = light;
    context.setDirectionalLightDir(light.direction);
}

void Renderer::setPointLights(const std::vector<PointLight> &lights)
{
    pointLights = lights;
}

void Renderer::addSpotLight(const SpotLight &light)
{
    spotLights.push_back(light);
}

void Renderer::setSpotLights(const std::vector<SpotLight> &lights)
{
    spotLights = lights;
}

void Renderer::addAreaLight(const AreaLight &light)
{
    areaLights.push_back(light);
}

void Renderer::setAreaLights(const std::vector<AreaLight> &lights)
{
    areaLights = lights;
}

} // namespace Cthulhu::Rendering
