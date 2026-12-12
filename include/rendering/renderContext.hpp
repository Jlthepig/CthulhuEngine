#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <GLFW/glfw3.h>
#include <glad.h>

#include "framebuffer.hpp"
#include "material.hpp"
#include "pointShadowMap.hpp"
#include "renderTypes.hpp"
#include "sceneUniforms.hpp"
#include "shader.hpp"
#include "shadowMap.hpp"
#include "skybox.hpp"
#include "texture.hpp"

namespace Cthulhu::Rendering
{
class RenderContext
{
  public:
    RenderContext() = default;
    ~RenderContext() = default;

    RenderContext(const RenderContext &) = delete;
    RenderContext &operator=(const RenderContext &) = delete;
    RenderContext(RenderContext &&) = delete;
    RenderContext &operator=(RenderContext &&) = delete;

    bool init(GLFWwindow *window, const RenderConfig &config);
    bool beginFrame(unsigned int width, unsigned int height, const RenderScene &scene);
    void shutdown();

    [[nodiscard]] std::string engineResourcePath(const std::filesystem::path &relative) const;

    void setDirectionalLightDir(const glm::vec3 &direction);
    void setRenderingSettings(const Project::ProjectRenderingSettings &settings);
    void uploadSceneUniforms(const RenderScene &scene, const RenderView &view);
    void bindPbrGlobalTextures();
    void bindMaterial(Shader &shader, const Material &material, const std::vector<Texture> &modelTextures);
    void bindDefaultMaterial(Shader &shader);
    void bindPrepassMaterial(Shader &shader, const Material &material, const std::vector<Texture> &modelTextures);
    void bindDefaultPrepassMaterial(Shader &shader);

    void bindPrepassFramebuffer();

    [[nodiscard]] GLuint getPrepassFbo() const noexcept
    {
        return prepassFbo_;
    }

    [[nodiscard]] GLuint getViewNormalTexture() const noexcept
    {
        return viewNormalTexture_;
    }

    void setDepthPrepassCompleted(bool completed) noexcept
    {
        depthPrepassCompleted_ = completed;
    }

    [[nodiscard]] bool depthPrepassCompleted() const noexcept
    {
        return depthPrepassCompleted_;
    }

    [[nodiscard]] Framebuffer &sceneFramebuffer() noexcept
    {
        return sceneFramebuffer_;
    }

    [[nodiscard]] const Framebuffer &sceneFramebuffer() const noexcept
    {
        return sceneFramebuffer_;
    }

    [[nodiscard]] Framebuffer &outputFramebuffer() noexcept
    {
        return outputFramebuffer_;
    }

    [[nodiscard]] ShadowMap &shadowMap() noexcept
    {
        return shadowMap_;
    }

    [[nodiscard]] PointLightShadowMap &pointShadowMap() noexcept
    {
        return pointShadowMap_;
    }

    [[nodiscard]] Skybox &skybox() noexcept
    {
        return skybox_;
    }

    [[nodiscard]] const RenderConfig &getConfig() const noexcept
    {
        return config_;
    }

    [[nodiscard]] std::size_t activePointLightCount() const noexcept
    {
        return activePointLightCount_;
    }

    [[nodiscard]] std::size_t activePointShadowCount() const noexcept
    {
        return activePointShadowCount_;
    }

    [[nodiscard]] bool isInitialized() const noexcept
    {
        return initialized_;
    }

  private:
    RenderConfig config_{};

    Framebuffer sceneFramebuffer_{};
    Framebuffer outputFramebuffer_{};
    ShadowMap shadowMap_{};
    PointLightShadowMap pointShadowMap_{};
    Skybox skybox_{};

    GLuint prepassFbo_ = 0;
    GLuint viewNormalTexture_ = 0;
    GLuint prepassDepthAttachment_ = 0;
    unsigned int prepassWidth_ = 0;
    unsigned int prepassHeight_ = 0;
    bool depthPrepassCompleted_ = false;

    GLuint sceneUBO_ = 0;
    GLuint pointLightsSSBO_ = 0;
    GLuint defaultDataTexture_ = 0;
    GLuint defaultNormalTexture_ = 0;
    GLuint brdfLUTTexture_ = 0;

    std::vector<PointLightGPU> pointLightStorage_{};
    std::size_t pointLightBufferCapacity_ = 0;
    std::size_t maxPointLightCount_ = 0;
    std::size_t activePointLightCount_ = 0;
    std::size_t activePointShadowCount_ = 0;

    bool pointLightLimitWarningLogged_ = false;
    bool pointShadowLimitWarningLogged_ = false;
    bool initialized_ = false;

    bool ensurePrepassTarget(unsigned int width, unsigned int height);
    void destroyPrepassTarget();
    void generateBrdfLUT();
    std::size_t uploadPointLights(std::span<const PointLight> pointLights);
};
} // namespace Cthulhu::Rendering