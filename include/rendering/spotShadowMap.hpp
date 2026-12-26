#pragma once

#include <array>
#include <cstddef>
#include <filesystem>

#include <glm.hpp>

#include "light.hpp"
#include "sceneUniforms.hpp"
#include "shader.hpp"

namespace Cthulhu::Rendering
{
class SpotLightShadowMap
{
  public:
    SpotLightShadowMap() = default;
    ~SpotLightShadowMap() { destroy(); }
    SpotLightShadowMap(const SpotLightShadowMap &) = delete;
    SpotLightShadowMap &operator=(const SpotLightShadowMap &) = delete;

    void init(unsigned int resolution, const std::filesystem::path &engineResourceRoot);
    void configure(unsigned int resolution);
    std::size_t ensureCapacity(std::size_t requestedSpotCount);
    void updateLightMatrix(std::size_t slot, const SpotLight &light);
    void beginPass(std::size_t slot);
    void endPass();
    void destroy();

    [[nodiscard]] unsigned int getDepthMap() const noexcept
    {
        return depthMapArray;
    }

    [[nodiscard]] unsigned int getResolution() const noexcept
    {
        return shadowResolution;
    }

    [[nodiscard]] std::size_t getAllocatedCount() const noexcept
    {
        return allocatedSpotCount;
    }

    [[nodiscard]] const std::array<glm::mat4, KRAKEN_MAX_SPOT_SHADOWS> &getLightMatrices() const noexcept
    {
        return lightMatrices;
    }

    [[nodiscard]] Shader &getDepthShader() noexcept
    {
        return depthShader;
    }

  private:
    void allocateTextureArray(std::size_t layerCount);

    unsigned int depthMapFBO = 0;
    unsigned int depthMapArray = 0;
    unsigned int shadowResolution = 1024;
    std::size_t allocatedSpotCount = 0;
    std::array<glm::mat4, KRAKEN_MAX_SPOT_SHADOWS> lightMatrices{
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f),
        glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f), glm::mat4(1.0f)};
    Shader depthShader;
    bool initialized = false;
};
} // namespace Cthulhu::Rendering