#pragma once

#include <filesystem>
#include <span>
#include <vector>

#include <glm.hpp>

#include "entityId.hpp"
#include "frustum.hpp"
#include "light.hpp"
#include "overlayVertex.hpp"
#include "projectRendering.hpp"
#include "sceneEnvironment.hpp"

namespace Cthulhu::Assets
{
struct MaterialAsset;
}

namespace Cthulhu::Project
{
class Project;
}

namespace Cthulhu::Rendering
{
struct Model;

struct PersistentLine
{
    glm::vec3 start;
    glm::vec3 end;
    glm::vec3 color;
    float lifetime;
};

struct Renderable
{
    Model *model = nullptr;
    const Assets::MaterialAsset *materialOverride = nullptr;
    glm::mat4 modelMatrix = glm::mat4(1.0f);
    glm::mat4 normalMatrix = glm::mat4(1.0f);
    glm::vec3 boundsMin = glm::vec3(-1.0f);
    glm::vec3 boundsMax = glm::vec3(1.0f);
    Scene::EntityId entityId{};
    bool isViewmodel = false;
    float viewmodelFov = 60.0f;
    float viewmodelNearPlane = 0.01f;
};

struct DebugVertex
{
    glm::vec3 pos{};
    glm::vec3 color{};
};

struct ModelPreview
{
    Model *model = nullptr;
    glm::vec3 position{0.0f};
};

struct BillboardIcon
{
    glm::vec3 position{0.0f};
    glm::vec4 color{1.0f};
    float size = 1.0f;
    int iconIndex = 0; // 0=Directional, 1=Point, 2=Spot, 3=Area
};

struct RenderConfig
{
    // Camera
    float nearPlane = 0.1f;
    float farPlane = 100.0f;

    // Shadows
    float dirLightOrthoSize = 20.0f; // The -20 to 20 range in shadow map

    // World
    float gridSpacing = 1.0f;
    glm::vec4 clearColor = glm::vec4(0.2f, 0.3f, 0.3f, 1.0f);

    // Engine resources root
    std::filesystem::path engineResourceRoot;

    // IBL
    int irradianceMapSize = 32;
    int brdfLUTSize = 512;

    glm::vec3 fogColor = glm::vec3(0.15f, 0.18f, 0.22f); // Moody blue/grey
    float fogDensity = 0.02f;
    float fogHeightFalloff = 0.1f;

    Project::ProjectRenderingSettings rendering{};
};

struct RenderView
{
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::mat4 viewProjection{1.0f};
    glm::mat4 inverseViewProjection{1.0f};
    glm::vec3 cameraPosition{0.0f};

    float fovDegrees = 60.0f;
    float nearPlane = 0.1f;
    float farPlane = 100.0f;

    Scene::Frustum frustum{};

    unsigned int width = 0;
    unsigned int height = 0;
    int destX = 0;
    int destY = 0;
    float deltaTime = 0.0f;

    glm::vec4 clearColor{0.2f, 0.3f, 0.3f, 1.0f};
    glm::vec4 screenClearColor{0.0f, 0.0f, 0.0f, 1.0f};

    bool gridVisible = false;
    float gridSpacing = 1.0f;
    bool viewmodelPassActive = false;

    glm::vec3 fogColor{0.15f, 0.18f, 0.22f};
    float fogDensity = 0.02f;
    float fogStart = 0.0f;
    float fogHeight = 0.0f;
    float fogHeightFalloff = 0.1f;
    float fogSunScatter = 0.25f;
    float fogSkyAffect = 0.5f;

    void updateDerived();
};
struct RenderDrawItem
{
    std::size_t renderableIndex = 0;
    std::size_t meshIndex = 0;
    float distanceSq = 0.0f;
    bool mirrored = false;
    bool alphaMasked = false;
    bool doubleSided = false;
};

struct RenderQueues
{
    std::vector<RenderDrawItem> opaque{};
    std::vector<RenderDrawItem> transparent{};
    std::vector<RenderDrawItem> viewmodelOpaque{};
    std::vector<RenderDrawItem> viewmodelTransparent{};

    void clear() noexcept
    {
        opaque.clear();
        transparent.clear();
        viewmodelOpaque.clear();
        viewmodelTransparent.clear();
    }
};
struct RenderScene
{
    std::span<const Renderable> renderables{};
    const RenderQueues *queues = nullptr;
    SceneEnvironmentSettings environment{};
    std::filesystem::path resolvedSkyPath{};
    DirectionalLight sunLight{};
    std::span<const PointLight> pointLights{};
    std::span<const SpotLight> spotLights{};
    std::span<const AreaLight> areaLights{};
    std::span<const Scene::EntityId> outlineTargets{};
    std::span<const OverlayVertex> overlayVertices{};
    std::span<const BillboardIcon> billboardIcons{};
    ModelPreview preview{};
    std::vector<DebugVertex> *debugLines = nullptr;
    std::vector<PersistentLine> *persistentLines = nullptr;
    const Project::Project *project = nullptr;
};

Scene::AABB transformAABB(const Scene::AABB &localBounds, const glm::mat4 &modelMatrix);
void buildRenderQueues(std::span<const Renderable> renderables, const RenderView &view, RenderQueues &queus);
} // namespace Cthulhu::Rendering