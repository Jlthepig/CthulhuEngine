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
#include "spotShadowMap.hpp"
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
    void overrideSceneProjection(const glm::mat4 &projection);
    void bindPbrGlobalTextures();
    void bindMaterial(Shader &shader, const Material &material, const std::vector<Texture> &modelTextures);
    void bindDefaultMaterial(Shader &shader);
    void bindPrepassMaterial(Shader &shader, const Material &material, const std::vector<Texture> &modelTextures);
    void bindDefaultPrepassMaterial(Shader &shader);
    void bindMaterialAsset(Shader &shader, const Assets::MaterialAsset &asset, const Project::Project *project);
    void bindPrepassMaterialAsset(Shader &shader, const Assets::MaterialAsset &asset, const Project::Project *project);
    void invalidateMaterialTextureCache() noexcept
    {
        materialTextureCacheDirty_ = true;
    }
    void resetMaterialBindCache() noexcept;

    void bindPrepassFramebuffer();

    void bindSceneRenderTarget();
    void resolvePrepassIfMsaa();
    void resolveSceneColorIfMsaa();

    [[nodiscard]] unsigned int activeMsaaSamples() const noexcept
    {
        return activeMsaaSamples_;
    }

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

    [[nodiscard]] const Framebuffer &outputFramebuffer() const noexcept
    {
        return outputFramebuffer_;
    }

    [[nodiscard]] ShadowMap &shadowMap() noexcept
    {
        return shadowMap_;
    }

    [[nodiscard]] const ShadowMap &shadowMap() const noexcept
    {
        return shadowMap_;
    }

    [[nodiscard]] PointLightShadowMap &pointShadowMap() noexcept
    {
        return pointShadowMap_;
    }

    [[nodiscard]] const PointLightShadowMap &pointShadowMap() const noexcept
    {
        return pointShadowMap_;
    }

    [[nodiscard]] SpotLightShadowMap &spotShadowMap() noexcept
    {
        return spotShadowMap_;
    }

    [[nodiscard]] const SpotLightShadowMap &spotShadowMap() const noexcept
    {
        return spotShadowMap_;
    }

    [[nodiscard]] Skybox &skybox() noexcept
    {
        return skybox_;
    }

    [[nodiscard]] const Skybox &skybox() const noexcept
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

    [[nodiscard]] std::size_t activeSpotLightCount() const noexcept
    {
        return activeSpotLightCount_;
    }

    [[nodiscard]] std::size_t activeSpotShadowCount() const noexcept
    {
        return activeSpotShadowCount_;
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

    void setTileCullingCompleted(bool completed) noexcept
    {
        tileCullingCompleted_ = completed;
    }

    [[nodiscard]] bool tileCullingCompleted() const noexcept
    {
        return tileCullingCompleted_;
    }

    [[nodiscard]] GLuint getTilePointLightsSSBO() const noexcept
    {
        return tilePointLightsSSBO_;
    }

    [[nodiscard]] GLuint getTileSpotLightsSSBO() const noexcept
    {
        return tileSpotLightsSSBO_;
    }

    [[nodiscard]] std::size_t activeAreaLightCount() const noexcept
    {
        return activeAreaLightCount_;
    }

    [[nodiscard]] GLuint getTileAreaLightsSSBO() const noexcept
    {
        return tileAreaLightsSSBO_;
    }

    [[nodiscard]] GLuint getLtcMatTexture() const noexcept
    {
        return ltcMatTexture_;
    }

    [[nodiscard]] GLuint getLtcMagTexture() const noexcept
    {
        return ltcMagTexture_;
    }

    [[nodiscard]] bool isInitialized() const noexcept
    {
        return initialized_;
    }

    void setActiveAOTexture(GLuint texture) noexcept
    {
        activeAOTexture_ = (texture != 0) ? texture : defaultDataTexture_;
    }

    [[nodiscard]] GLuint getActiveAOTexture() const noexcept
    {
        return activeAOTexture_;
    }

    [[nodiscard]] GLuint getDefaultWhiteTexture() const noexcept
    {
        return defaultDataTexture_;
    }

    void setActiveBloomTexture(GLuint texture) noexcept
    {
        activeBloomTexture_ = texture;
    }

    [[nodiscard]] GLuint getActiveBloomTexture() const noexcept
    {
        return activeBloomTexture_;
    }

    void setActiveSsrTexture(GLuint texture) noexcept
    {
        activeSsrTexture_ = (texture != 0) ? texture : defaultTransparentBlackTexture_;
    }

    [[nodiscard]] GLuint getActiveSsrTexture() const noexcept
    {
        return activeSsrTexture_;
    }

    [[nodiscard]] GLuint getDefaultTransparentBlackTexture() const noexcept
    {
        return defaultTransparentBlackTexture_;
    }

    void captureSceneColorHistory(const RenderScene &scene, const RenderView &view);

    [[nodiscard]] GLuint getSceneColorHistoryTexture() const noexcept
    {
        return ssrHistoryColorTex_;
    }

    [[nodiscard]] unsigned int getSceneColorHistoryMipCount() const noexcept
    {
        return ssrHistoryMipCount_;
    }

    [[nodiscard]] bool isSceneColorHistoryValid() const noexcept
    {
        return ssrHistoryValid_ && ssrHistoryColorTex_ != 0;
    }

    [[nodiscard]] const glm::mat4 &getPrevViewProjection() const noexcept
    {
        return prevViewProjection_;
    }

  private:
    RenderConfig config_{};

    Framebuffer sceneFramebuffer_{};
    Framebuffer outputFramebuffer_{};
    ShadowMap shadowMap_{};
    PointLightShadowMap pointShadowMap_{};
    SpotLightShadowMap spotShadowMap_{};

    Skybox skybox_{};
    std::filesystem::path defaultSkyHdrPath_{};
    std::string lastRequestedSkyKey_{};
    void syncSkybox(const std::string &skyTexturePath, const std::filesystem::path &resolvedSkyPath);

    GLuint prepassFbo_ = 0;
    GLuint msaaSceneFbo_ = 0;
    GLuint msaaPrepassFbo_ = 0;
    GLuint msaaColorTex_ = 0;
    GLuint msaaNormalTex_ = 0;
    GLuint msaaDepthStencilTex_ = 0;
    Shader msaaResolveShader_{};
    Shader msaaPrepassResolveShader_{};
    GLuint msaaResolveVAO_ = 0;
    unsigned int msaaWidth_ = 0;
    unsigned int msaaHeight_ = 0;
    unsigned int activeMsaaSamples_ = 1;
    bool sceneColorResolved_ = false;

    [[nodiscard]] unsigned int computeRequestedMsaaSamples() const noexcept;
    bool ensureMsaaResolveResources();
    bool ensureMsaaTargets(unsigned int width, unsigned int height, unsigned int samples);
    void destroyMsaaTargets();

    GLuint viewNormalTexture_ = 0;
    GLuint prepassDepthAttachment_ = 0;
    unsigned int prepassWidth_ = 0;
    unsigned int prepassHeight_ = 0;
    bool depthPrepassCompleted_ = false;

    GLuint sceneUBO_ = 0;
    GLuint pointLightsSSBO_ = 0;
    GLuint spotLightsSSBO_ = 0;
    GLuint areaLightsSSBO_ = 0;
    GLuint tilePointLightsSSBO_ = 0;
    GLuint tileSpotLightsSSBO_ = 0;
    GLuint tileAreaLightsSSBO_ = 0;
    GLuint defaultDataTexture_ = 0;
    GLuint defaultNormalTexture_ = 0;
    GLuint brdfLUTTexture_ = 0;
    GLuint ltcMatTexture_ = 0;
    GLuint ltcMagTexture_ = 0;

    GLuint activeAOTexture_ = 0;
    GLuint activeBloomTexture_ = 0;
    GLuint defaultTransparentBlackTexture_ = 0;
    GLuint activeSsrTexture_ = 0;
    GLuint ssrHistoryColorTex_ = 0;
    unsigned int ssrHistoryWidth_ = 0;
    unsigned int ssrHistoryHeight_ = 0;
    unsigned int ssrHistoryMipCount_ = 0;
    glm::mat4 prevViewProjection_{1.0f};
    bool ssrHistoryValid_ = false;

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
    bool tileCullingCompleted_ = false;

    bool pointLightLimitWarningLogged_ = false;
    bool spotLightLimitWarningLogged_ = false;
    bool areaLightLimitWarningLogged_ = false;
    bool pointShadowLimitWarningLogged_ = false;
    bool spotShadowLimitWarningLogged_ = false;
    bool initialized_ = false;
    bool sceneUniformsUploaded_ = false;
    bool uploadedTiledCullingState_ = false;

    unsigned int cachedMaterialShader_ = 0;
    const Material *cachedMaterialPtr_ = nullptr;
    bool cachedDefaultMaterial_ = false;
    GLuint cachedBaseTex_ = 0;
    GLuint cachedMrTex_ = 0;
    GLuint cachedNormalTex_ = 0;

    const Assets::MaterialAsset *cachedMaterialAssetPtr_ = nullptr;
    GLuint cachedEmissiveTex_ = 0;

    struct CachedMaterialTexture
    {
        Texture texture{};
        bool loaded = false;
    };
    std::unordered_map<std::string, CachedMaterialTexture> materialTextureCache_{};
    bool materialTextureCacheDirty_ = false;

    GLuint resolveMaterialTexture(const std::string &resourcePath,
                                  bool isSRGB,
                                  const Project::Project *project,
                                  GLuint fallback);
    GLuint resolveMaterialOrmTexture(const Assets::MaterialAsset &asset, const Project::Project *project);
    void clearMaterialTextureCache();

    bool ensurePrepassTarget(unsigned int width, unsigned int height);
    void destroyPrepassTarget();
    bool ensureSceneColorHistory(unsigned int width, unsigned int height);
    void destroySceneColorHistory();
    bool ensureTileLightBuffers(unsigned int width, unsigned int height);
    void generateBrdfLUT();
    void loadLtcLuts();
    std::size_t uploadPointLights(std::span<const PointLight> pointLights);
    std::size_t uploadSpotLights(std::span<const SpotLight> spotLights);
    std::size_t uploadAreaLights(std::span<const AreaLight> areaLights);
};
} // namespace Cthulhu::Rendering