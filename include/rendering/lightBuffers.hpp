#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

#include <glad.h>

#include "renderTypes.hpp"
#include "sceneUniforms.hpp"

namespace Cthulhu::Rendering
{
class ShadowSystem;

class LightBuffers
{
  public:
    LightBuffers() = default;
    ~LightBuffers() = default;

    LightBuffers(const LightBuffers &) = delete;
    LightBuffers &operator=(const LightBuffers &) = delete;
    LightBuffers(LightBuffers &&) = delete;
    LightBuffers &operator=(LightBuffers &&) = delete;

    [[nodiscard]] bool init(unsigned int width,
                            unsigned int height,
                            const std::filesystem::path &engineResourceRoot);
    [[nodiscard]] bool ensureTileBuffers(unsigned int width, unsigned int height);
    void uploadSceneLights(const RenderScene &scene,
                           ShadowSystem &shadowSystem);
    void shutdown();

    [[nodiscard]] std::size_t activePointLightCount() const noexcept
    {
        return activePointLightCount_;
    }

    [[nodiscard]] std::size_t activePointShadowCount() const noexcept
    {
        return activePointShadowCount_;
    }

    [[nodiscard]] std::size_t activeSpotLightCount() const noexcept
    {
        return activeSpotLightCount_;
    }

    [[nodiscard]] std::size_t activeSpotShadowCount() const noexcept
    {
        return activeSpotShadowCount_;
    }

    [[nodiscard]] std::size_t activeAreaLightCount() const noexcept
    {
        return activeAreaLightCount_;
    }

    [[nodiscard]] std::span<const std::size_t> pointShadowLightIndices() const noexcept
    {
        return pointShadowLightIndices_;
    }

    [[nodiscard]] std::span<const std::size_t> spotShadowLightIndices() const noexcept
    {
        return spotShadowLightIndices_;
    }

    [[nodiscard]] unsigned int tileCountX() const noexcept
    {
        return tileCountX_;
    }

    [[nodiscard]] unsigned int tileCountY() const noexcept
    {
        return tileCountY_;
    }

    [[nodiscard]] GLuint tilePointLightsSSBO() const noexcept
    {
        return tilePointLightsSSBO_;
    }

    [[nodiscard]] GLuint tileSpotLightsSSBO() const noexcept
    {
        return tileSpotLightsSSBO_;
    }

    [[nodiscard]] GLuint tileAreaLightsSSBO() const noexcept
    {
        return tileAreaLightsSSBO_;
    }

    [[nodiscard]] GLuint ltcMatTexture() const noexcept
    {
        return ltcMatTexture_;
    }

    [[nodiscard]] GLuint ltcMagTexture() const noexcept
    {
        return ltcMagTexture_;
    }

  private:
    void loadLtcLuts(const std::filesystem::path &engineResourceRoot);
    std::size_t uploadPointLights(std::span<const PointLight> pointLights, ShadowSystem &shadows);
    std::size_t uploadSpotLights(std::span<const SpotLight> spotLights, ShadowSystem &shadows);
    std::size_t uploadAreaLights(std::span<const AreaLight> areaLights);

    GLuint pointLightsSSBO_ = 0;
    GLuint spotLightsSSBO_ = 0;
    GLuint areaLightsSSBO_ = 0;
    GLuint tilePointLightsSSBO_ = 0;
    GLuint tileSpotLightsSSBO_ = 0;
    GLuint tileAreaLightsSSBO_ = 0;
    GLuint ltcMatTexture_ = 0;
    GLuint ltcMagTexture_ = 0;

    std::vector<PointLightGPU> pointLightStorage_{};
    std::size_t pointLightBufferCapacity_ = 0;
    std::size_t maxPointLightCount_ = 0;
    std::size_t activePointLightCount_ = 0;
    std::size_t activePointShadowCount_ = 0;
    std::vector<std::size_t> pointShadowLightIndices_{};

    std::vector<SpotLightGPU> spotLightStorage_{};
    std::size_t spotLightBufferCapacity_ = 0;
    std::size_t maxSpotLightCount_ = 0;
    std::size_t activeSpotLightCount_ = 0;
    std::size_t activeSpotShadowCount_ = 0;
    std::vector<std::size_t> spotShadowLightIndices_{};

    std::vector<AreaLightGPU> areaLightStorage_{};
    std::size_t areaLightBufferCapacity_ = 0;
    std::size_t maxAreaLightCount_ = 0;
    std::size_t activeAreaLightCount_ = 0;

    unsigned int tileCountX_ = 0;
    unsigned int tileCountY_ = 0;
    std::size_t tileBufferCapacity_ = 0;

    bool pointLightLimitWarningLogged_ = false;
    bool spotLightLimitWarningLogged_ = false;
    bool areaLightLimitWarningLogged_ = false;
    bool pointShadowLimitWarningLogged_ = false;
    bool spotShadowLimitWarningLogged_ = false;
};
} // namespace Cthulhu::Rendering
