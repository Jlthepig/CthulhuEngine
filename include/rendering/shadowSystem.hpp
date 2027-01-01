#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

#include <glad.h>
#include <glm.hpp>

#include "renderTypes.hpp"
#include "sceneUniforms.hpp"
#include "shader.hpp"

namespace Cthulhu::Rendering
{
inline constexpr unsigned int MAX_SHADOW_CASCADES = 4;

class ShadowSystem
{
  public:
    ShadowSystem() = default;
    ~ShadowSystem()
    {
        shutdown();
    }

    ShadowSystem(const ShadowSystem &) = delete;
    ShadowSystem &operator=(const ShadowSystem &) = delete;
    ShadowSystem(ShadowSystem &&) = delete;
    ShadowSystem &operator=(ShadowSystem &&) = delete;

    void init(const Project::ProjectRenderingSettings &settings, const std::filesystem::path &engineResourceRoot);
    void configure(const Project::ProjectRenderingSettings &settings);
    void shutdown();

    std::size_t ensurePointCapacity(std::size_t requestedCubeCount);
    std::size_t ensureSpotCapacity(std::size_t requestedSpotCount);

    void render(const RenderScene &scene,
                const RenderView &view,
                std::span<const std::size_t> pointShadowIndices,
                std::span<const std::size_t> spotShadowIndices);

    void fillUniforms(SceneUniforms &ubo, bool dirShadowsOn, std::size_t activeSpotShadowCount) const noexcept;
    void bindTextures() const noexcept;

    [[nodiscard]] GLuint getDirectionalDepthMap() const noexcept { return dirDepthArray; }
    [[nodiscard]] unsigned int getDirectionalResolution() const noexcept { return dirResolution; }
    [[nodiscard]] unsigned int getCascadeCount() const noexcept { return activeCascadeCount; }
    [[nodiscard]] glm::vec4 getCascadeSplits() const noexcept { return cascadeSplits; }
    [[nodiscard]] glm::vec4 getCascadeTexelSizes() const noexcept { return cascadeTexelSizes; }

    [[nodiscard]] GLuint getSpotDepthMap() const noexcept { return spotDepthArray; }
    [[nodiscard]] unsigned int getSpotResolution() const noexcept { return localResolution; }

    [[nodiscard]] GLuint getPointDepthCubeMapArray() const noexcept { return pointCubeArray; }
    [[nodiscard]] unsigned int getPointResolution() const noexcept { return localResolution; }

  private:
    struct CachedShadowCaster
    {
        const Renderable *renderable = nullptr;
        Scene::AABB worldBounds{};
        bool mirrored = false;
        std::uint64_t geometryHash = 0;
    };

    void updateCascades(const RenderView &view, const glm::vec3 &lightDirection);
    void updateSpotMatrix(std::size_t slot, const SpotLight &light);
    void beginDepthArrayLayer(GLuint fbo, GLuint texArray, unsigned int resolution, std::size_t layer,
                              const glm::mat4 &lightSpaceMatrix);

    Shader standardShader{};
    Shader pointShader{};
    bool initialized = false;

    // Directional CSM
    GLuint dirFBO = 0;
    GLuint dirDepthArray = 0;
    unsigned int dirResolution = 2048;
    unsigned int activeCascadeCount = MAX_SHADOW_CASCADES;
    std::array<glm::mat4, MAX_SHADOW_CASCADES> cascadeMatrices{
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)};
    glm::vec4 cascadeSplits{10.0f, 25.0f, 55.0f, 100.0f};
    glm::vec4 cascadeTexelSizes{0.01f, 0.02f, 0.04f, 0.08f};
    float shadowFarDistance = 100.0f;

    // Spot shadow array
    GLuint spotFBO = 0;
    GLuint spotDepthArray = 0;
    std::size_t spotAllocatedCount = 0;
    std::array<glm::mat4, KRAKEN_MAX_SPOT_SHADOWS> spotMatrices{
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f),
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)};

    // Point cubemap array
    GLuint pointFBO = 0;
    GLuint pointCubeArray = 0;
    GLuint pointRBO = 0;
    unsigned int localResolution = 1024;
    std::size_t pointAllocatedCubes = 0;
    std::size_t pointFailedCubes = 0;
    std::size_t pointMaxCubes = 0;

    // Per-frame caster cache & static local slot hashes
    std::vector<CachedShadowCaster> cachedCasters{};
    std::vector<std::size_t> intersectingIndices{};
    std::array<std::uint64_t, KRAKEN_MAX_POINT_SHADOWS> cachedPointHashes{};
    std::array<std::uint64_t, KRAKEN_MAX_SPOT_SHADOWS> cachedSpotHashes{};
};
} // namespace Cthulhu::Rendering