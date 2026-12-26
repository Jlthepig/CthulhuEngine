#pragma once

#include <cstddef>
#include <filesystem>

#include "shader.hpp"

namespace Cthulhu::Rendering
{
class PointLightShadowMap
{
  public:
    PointLightShadowMap() = default;
    ~PointLightShadowMap() { destroy(); }
    PointLightShadowMap(const PointLightShadowMap &) = delete;
    PointLightShadowMap &operator=(const PointLightShadowMap &) = delete;

    void init(unsigned int width, unsigned int height, const std::filesystem::path &engineResourceRoot);
    void configure(unsigned int resolution);
    std::size_t ensureCapacity(std::size_t requestedCubeCount);
    void beginPass(std::size_t cubeIndex, glm::vec3 lightPos, float nearPlane, float farPlane);
    void bindFace(int face, const glm::mat4 &viewMatrix);
    void endPass();
    void destroy();

    [[nodiscard]] unsigned int getDepthCubeMapArray() const noexcept
    {
        return depthCubeMapArray;
    }

    [[nodiscard]] unsigned int getResolution() const noexcept
    {
        return shadowWidth;
    }

    [[nodiscard]] std::size_t getAllocatedCubeCount() const noexcept
    {
        return allocatedCubeCount;
    }

    Shader &getDepthShader()
    {
        return depthShader;
    }

  private:
    unsigned int depthMapFBO = 0;
    unsigned int depthCubeMapArray = 0;
    unsigned int rbo = 0;
    unsigned int shadowWidth = 1024, shadowHeight = 1024;
    std::size_t allocatedCubeCount = 0;
    std::size_t failedCubeCount = 0;
    std::size_t maxCubeCount = 0;
    std::size_t currentCubeIndex = 0;
    Shader depthShader;
};
} // namespace Cthulhu::Rendering
