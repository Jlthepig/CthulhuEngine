#pragma once

#include <filesystem>
#include <string>

#include <GLFW/glfw3.h>
#include <glad.h>

#include "framebuffer.hpp"
#include "lightBuffers.hpp"
#include "materialBinder.hpp"
#include "renderTypes.hpp"
#include "shader.hpp"
#include "skybox.hpp"
#include "shadowSystem.hpp"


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

    void setRenderingSettings(const Project::ProjectRenderingSettings &settings);
    void uploadSceneUniforms(const RenderScene &scene, const RenderView &view, bool tileCullingCompleted = false);
    void overrideSceneProjection(const glm::mat4 &projection);
    void bindPbrGlobalTextures(GLuint aoTexture = 0, GLuint ssrTexture = 0);

    [[nodiscard]] MaterialBinder &getMaterials() noexcept
    {
        return materials;
    }

    [[nodiscard]] const MaterialBinder &getMaterials() const noexcept
    {
        return materials;
    }

    void bindPrepassFramebuffer();

    void bindSceneRenderTarget();
    void resolvePrepassIfMsaa();
    void resolveSceneColorIfMsaa();
    void drawFullscreenTriangle() const noexcept;

    [[nodiscard]] unsigned int getActiveMsaaSamples() const noexcept
    {
        return activeMsaaSamples;
    }

    [[nodiscard]] GLuint getPrepassFbo() const noexcept
    {
        return prepassFbo;
    }

    [[nodiscard]] GLuint getViewNormalTexture() const noexcept
    {
        return viewNormalTexture;
    }

    [[nodiscard]] Framebuffer &getSceneFramebuffer() noexcept
    {
        return sceneFramebuffer;
    }

    [[nodiscard]] const Framebuffer &getSceneFramebuffer() const noexcept
    {
        return sceneFramebuffer;
    }

    [[nodiscard]] Framebuffer &getOutputFramebuffer() noexcept
    {
        return outputFramebuffer;
    }

    [[nodiscard]] const Framebuffer &getOutputFramebuffer() const noexcept
    {
        return outputFramebuffer;
    }

    [[nodiscard]] Skybox &getSkybox() noexcept
    {
        return skybox;
    }

    [[nodiscard]] const Skybox &getSkybox() const noexcept
    {
        return skybox;
    }

    [[nodiscard]] ShadowSystem &getShadows() noexcept
    {
        return shadows;
    }

    [[nodiscard]] const ShadowSystem &getShadows() const noexcept
    {
        return shadows;
    }

    

    [[nodiscard]] const RenderConfig &getConfig() const noexcept
    {
        return config;
    }

    [[nodiscard]] LightBuffers &getLights() noexcept
    {
        return lights;
    }

    [[nodiscard]] const LightBuffers &getLights() const noexcept
    {
        return lights;
    }

    [[nodiscard]] bool isInitialized() const noexcept
    {
        return initialized;
    }

    [[nodiscard]] GLuint getDefaultWhiteTexture() const noexcept
    {
        return defaultDataTexture;
    }

    [[nodiscard]] GLuint getDefaultTransparentBlackTexture() const noexcept
    {
        return defaultTransparentBlackTexture;
    }

  private:
    RenderConfig config{};

    Framebuffer sceneFramebuffer{};
    Framebuffer outputFramebuffer{};

    ShadowSystem shadows{};

    Skybox skybox{};
    std::filesystem::path defaultSkyHdrPath{};
    std::string lastRequestedSkyKey{};
    void syncSkybox(const std::string &skyTexturePath, const std::filesystem::path &resolvedSkyPath);

    GLuint prepassFbo = 0;
    GLuint msaaSceneFbo = 0;
    GLuint msaaPrepassFbo = 0;
    GLuint msaaColorTex = 0;
    GLuint msaaNormalTex = 0;
    GLuint msaaDepthStencilTex = 0;
    Shader msaaResolveShader{};
    Shader msaaPrepassResolveShader{};
    GLuint fullscreenVAO = 0;
    unsigned int msaaWidth = 0;
    unsigned int msaaHeight = 0;
    unsigned int activeMsaaSamples = 1;
    bool sceneColorResolved = false;

    [[nodiscard]] unsigned int computeRequestedMsaaSamples() const noexcept;
    bool ensureMsaaResolveResources();
    bool ensureMsaaTargets(unsigned int width, unsigned int height, unsigned int samples);
    void destroyMsaaTargets();

    GLuint viewNormalTexture = 0;
    GLuint prepassDepthAttachment = 0;
    unsigned int prepassWidth = 0;
    unsigned int prepassHeight = 0;
    GLuint sceneUBO = 0;
    GLuint defaultDataTexture = 0;
    GLuint defaultNormalTexture = 0;
    GLuint brdfLUTTexture = 0;

    GLuint defaultTransparentBlackTexture = 0;
    bool initialized = false;
    bool sceneUniformsUploaded = false;
    bool uploadedTiledCullingState = false;

    LightBuffers lights{};
    MaterialBinder materials{};

    bool ensurePrepassTarget(unsigned int width, unsigned int height);
    void destroyPrepassTarget();
    void generateBrdfLUT();
};
} // namespace Cthulhu::Rendering