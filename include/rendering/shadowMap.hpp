#pragma once

#include <array>
#include <filesystem>

#include <mat4x4.hpp>
#include <vec3.hpp>
#include <vec4.hpp>

#include "shader.hpp"

namespace Cthulhu::Rendering
{
struct RenderView;

inline constexpr unsigned int MAX_SHADOW_CASCADES = 4;

class ShadowMap
{
  public:
    ShadowMap() = default;
    ~ShadowMap() { destroy(); }
    ShadowMap(const ShadowMap &) = delete;
    ShadowMap &operator=(const ShadowMap &) = delete;

    void init(unsigned int resolution, unsigned int cascadeCount, const std::filesystem::path &engineResourceRoot);
    void configure(unsigned int resolution, unsigned int cascadeCount);
    void updateCascades(const RenderView &view, const glm::vec3 &lightDirection);
    void beginCascade(unsigned int cascadeIndex);
    void endPass();
    void destroy();

    [[nodiscard]] unsigned int getDepthMap() const noexcept
    {
        return depthMapArray;
    }

    [[nodiscard]] Shader &getDepthShader() noexcept
    {
        return depthShader;
    }

    [[nodiscard]] unsigned int getResolution() const noexcept
    {
        return shadowResolution;
    }

    [[nodiscard]] unsigned int getCascadeCount() const noexcept
    {
        return activeCascadeCount;
    }

    [[nodiscard]] const std::array<glm::mat4, MAX_SHADOW_CASCADES> &getCascadeMatrices() const noexcept
    {
        return cascadeMatrices;
    }

    [[nodiscard]] glm::vec4 getCascadeSplits() const noexcept
    {
        return cascadeSplits;
    }

    [[nodiscard]] glm::vec4 getCascadeTexelSizes() const noexcept
    {
        return cascadeTexelSizes;
    }

    [[nodiscard]] float getShadowFarDistance() const noexcept
    {
        return shadowFarDistance;
    }

    [[nodiscard]] glm::mat4 getLightSpaceMatrix() const noexcept
    {
        return cascadeMatrices[0];
    }

    void setLightDir(const glm::vec3 &direction);

  private:
    void allocateTextureArray();

    unsigned int depthMapFBO = 0;
    unsigned int depthMapArray = 0;
    unsigned int shadowResolution = 2048;
    unsigned int activeCascadeCount = MAX_SHADOW_CASCADES;

    std::array<glm::mat4, MAX_SHADOW_CASCADES> cascadeMatrices{
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)};
    glm::vec4 cascadeSplits{10.0f, 25.0f, 55.0f, 100.0f};
    glm::vec4 cascadeTexelSizes{0.01f, 0.02f, 0.04f, 0.08f};
    float shadowFarDistance = 100.0f;

    glm::vec3 lightDir = glm::vec3(-0.2f, -1.0f, -0.3f);
    Shader depthShader;
    bool initialized = false;
};
} // namespace Cthulhu::Rendering