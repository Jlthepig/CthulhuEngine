#include "renderContext.hpp"

#include <algorithm>

#include "log_utils.hpp"
#include "pathEncoding.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
std::string RenderContext::engineResourcePath(const std::filesystem::path &relative) const
{
    return Utils::pathToUtf8((config.engineResourceRoot / relative).lexically_normal());
}

void RenderContext::syncSkybox(const std::string &skyTexturePath, const std::filesystem::path &resolvedSkyPath)
{
    const std::string requestedKey =
        skyTexturePath.empty() ? std::string{} : (skyTexturePath + "|" + Utils::pathToUtf8(resolvedSkyPath));
    if (requestedKey == lastRequestedSkyKey)
    {
        return;
    }
    lastRequestedSkyKey = requestedKey;
    if (skyTexturePath.empty())
    {
        if (skybox.getActiveHdrPath() != defaultSkyHdrPath)
        {
            (void)skybox.reloadHDR(defaultSkyHdrPath);
        }
        return;
    }
    if (!resolvedSkyPath.empty())
    {
        if (skybox.getActiveHdrPath() == resolvedSkyPath)
        {
            return;
        }
        if (skybox.reloadHDR(resolvedSkyPath))
        {
            return;
        }
    }
    else
    {
        Log::Print("COULD NOT RESOLVE SKY HDR PATH (USING DEFAULT): " + skyTexturePath,
                   "RenderContext",
                   LogType::LOG_WARNING);
    }
    if (skybox.getActiveHdrPath() != defaultSkyHdrPath)
    {
        (void)skybox.reloadHDR(defaultSkyHdrPath);
    }
}

bool RenderContext::init(GLFWwindow *window, const RenderConfig &config)
{
    if (window == nullptr)
    {
        return false;
    }

    this->config = config;

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    if (width <= 0 || height <= 0 ||
        !sceneFramebuffer.create(static_cast<unsigned int>(width), static_cast<unsigned int>(height)))
    {
        Log::Print("FAILED TO CREATE SCENE FRAMEBUFFER", "RenderContext", LogType::LOG_ERROR);
        return false;
    }

    if (!outputFramebuffer.create(static_cast<unsigned int>(width), static_cast<unsigned int>(height), 
        GL_RGBA8, true))
    {
        Log::Print("FAILED TO CREATE LDR OUTPUT FRAMEBUFFER", "RenderContext", LogType::LOG_ERROR);
        sceneFramebuffer.destroy();
        return false;
    }

    if (!ensurePrepassTarget(static_cast<unsigned int>(width), static_cast<unsigned int>(height)))
    {
        Log::Print("FAILED TO CREATE DEPTH PREPASS TARGET", "RenderContext", LogType::LOG_ERROR);
        outputFramebuffer.destroy();
        sceneFramebuffer.destroy();
        return false;
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    defaultSkyHdrPath = (config.engineResourceRoot / "images/Test2.hdr").lexically_normal();
    lastRequestedSkyKey.clear();
    skybox.load(config.engineResourceRoot, defaultSkyHdrPath);

    glGenTextures(1, &defaultDataTexture);
    glBindTexture(GL_TEXTURE_2D, defaultDataTexture);
    const unsigned char whitePixel[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenTextures(1, &defaultTransparentBlackTexture);
    glBindTexture(GL_TEXTURE_2D, defaultTransparentBlackTexture);
    const unsigned char clearBlackPixel[4] = {0, 0, 0, 0};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, clearBlackPixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenTextures(1, &defaultNormalTexture);
    glBindTexture(GL_TEXTURE_2D, defaultNormalTexture);
    const unsigned char flatNormalPixel[4] = {128, 128, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, flatNormalPixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    materials.init(defaultDataTexture, defaultNormalTexture);

    shadows.init(config.rendering,config.engineResourceRoot);

    generateBrdfLUT();

    glGenBuffers(1, &sceneUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(sizeof(SceneUniforms)), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, sceneUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    if (!lights.init(static_cast<unsigned int>(width), static_cast<unsigned int>(height), config.engineResourceRoot))
    {
        shutdown();
        return false;
    }

    glGenVertexArrays(1, &fullscreenVAO);
    if (fullscreenVAO == 0)
    {
        shutdown();
        return false;
    }

    initialized = true;
    return true;
}

void RenderContext::generateBrdfLUT()
{
    Shader brdfShader;
    brdfShader.load(engineResourcePath("shaders/environment/ibl.glsl"), "#define PASS_BRDF");

    glGenTextures(1, &brdfLUTTexture);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RG16F,
                 config.brdfLUTSize,
                 config.brdfLUTSize,
                 0,
                 GL_RG,
                 GL_FLOAT,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    unsigned int brdfFBO = 0;
    glGenFramebuffers(1, &brdfFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, brdfFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLUTTexture, 0);

    glViewport(0, 0, config.brdfLUTSize, config.brdfLUTSize);
    brdfShader.use();
    glClear(GL_COLOR_BUFFER_BIT);

    const float quadVertices[] = {
        -1.0f, 1.0f,  0.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
        1.0f,  1.0f,  1.0f, 1.0f,
        1.0f,  -1.0f, 1.0f, 0.0f,
    };

    unsigned int quadVAO = 0;
    unsigned int quadVBO = 0;
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(quadVertices)), quadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(4 * sizeof(float)), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,
                          2,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<GLsizei>(4 * sizeof(float)),
                          reinterpret_cast<const void *>(2 * sizeof(float)));

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &brdfFBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);
    brdfShader.destroy();
}

bool RenderContext::beginFrame(unsigned int width, unsigned int height, const RenderScene &scene)
{
    if (!initialized || width == 0 || height == 0)
    {
        return false;
    }

    if (!sceneFramebuffer.resize(width, height) || !outputFramebuffer.resize(width, height) ||
        !ensurePrepassTarget(width, height) || !lights.ensureTileBuffers(width, height))
    {
        Log::Print("FAILED TO RESIZE FRAMEBUFFERS", "RenderContext", LogType::LOG_ERROR);
        return false;
    }

    const unsigned int requestedSamples = computeRequestedMsaaSamples();
    if (!ensureMsaaTargets(width, height, requestedSamples))
    {
        Log::Print("FAILED TO CREATE MSAA TARGETS; FALLING BACK TO 1X", "RenderContext", LogType::LOG_WARNING);
        destroyMsaaTargets();
    }
    sceneColorResolved = false;

    materials.beginFrame();

    shadows.configure(config.rendering);
    syncSkybox(scene.environment.skyTexturePath, scene.resolvedSkyPath);

    sceneUniformsUploaded = false;
    uploadedTiledCullingState = false;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);

    lights.uploadSceneLights(scene, shadows);

    return true;
}

void RenderContext::setRenderingSettings(const Project::ProjectRenderingSettings &settings)
{
    config.rendering = settings;
    config.clearColor = glm::vec4(settings.clearColor[0], settings.clearColor[1], settings.clearColor[2], 1.0f);
}

void RenderContext::uploadSceneUniforms(const RenderScene &scene, const RenderView &view, bool tileCullingCompleted)
{
    if (sceneUniformsUploaded)
    {
        if (uploadedTiledCullingState != tileCullingCompleted)
        {
            const int32_t enabled = tileCullingCompleted ? 1 : 0;
            glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO);
            glBufferSubData(GL_UNIFORM_BUFFER,
                            static_cast<GLintptr>(offsetof(SceneUniforms, tiledCullingEnabled)),
                            static_cast<GLsizeiptr>(sizeof(int32_t)),
                            &enabled);
            glBindBuffer(GL_UNIFORM_BUFFER, 0);
            uploadedTiledCullingState = tileCullingCompleted;
        }
        return;
    }


    SceneUniforms uboData{};
    uboData.view = view.view;
    uboData.projection = view.projection;
    uboData.viewPos = view.cameraPosition;

    uboData.lightDir = scene.sunLight.direction;
    uboData.lightColor = scene.sunLight.color;
    uboData.lightIntensity = scene.sunLight.intensity;

    uboData.fogColor = view.fogColor;
    uboData.fogDensity = view.fogDensity;
    uboData.fogHeightFalloff = view.fogHeightFalloff;

    uboData.pointLightCount = static_cast<int32_t>(lights.activePointLightCount());
    uboData.pointShadowCount = static_cast<int32_t>(lights.activePointShadowCount());
    uboData.pointShadowfarPlane = view.farPlane;
    uboData.spotLightCount = static_cast<int32_t>(lights.activeSpotLightCount());
    uboData.tileCountX = static_cast<int32_t>(lights.tileCountX());
    uboData.tileCountY = static_cast<int32_t>(lights.tileCountY());
    uboData.tiledCullingEnabled = tileCullingCompleted ? 1 : 0;
    uboData.screenWidth = static_cast<int32_t>(view.width);
    uboData.screenHeight = static_cast<int32_t>(view.height);
    uboData.areaLightCount = static_cast<int32_t>(lights.activeAreaLightCount());
    uboData.ambientColorEnergy =
        glm::vec4(scene.environment.ambientColor, std::max(scene.environment.ambientEnergy, 0.0f));
    uboData.envSkyParams = glm::vec4(glm::radians(scene.environment.skyRotationDegrees),
                                     std::clamp(scene.environment.ambientSkyMix, 0.0f, 1.0f),
                                     static_cast<float>(scene.environment.ambientSource),
                                     std::max(scene.environment.backgroundEnergy, 0.0f));

    const bool dirShadowsOn = scene.sunLight.castShadows && scene.sunLight.intensity > 0.0f;
    shadows.fillUniforms(uboData, dirShadowsOn, lights.activeSpotShadowCount());
    
    uboData.fogParams = glm::vec4(std::max(view.fogStart, 0.0f),
                                  view.fogHeight,
                                  std::clamp(view.fogSunScatter, 0.0f, 1.0f),
                                  std::clamp(view.fogSkyAffect, 0.0f, 1.0f));

    glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(SceneUniforms)), &uboData);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    sceneUniformsUploaded = true;
    uploadedTiledCullingState = tileCullingCompleted;
}

void RenderContext::overrideSceneProjection(const glm::mat4 &projection)
{
    if (sceneUBO == 0)
    {
        return;
    }
    glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO);
    glBufferSubData(GL_UNIFORM_BUFFER,
                    static_cast<GLintptr>(offsetof(SceneUniforms, projection)),
                    static_cast<GLsizeiptr>(sizeof(glm::mat4)),
                    &projection);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void RenderContext::bindPbrGlobalTextures(GLuint aoTexture, GLuint ssrTexture)
{
    
    
    shadows.bindTextures();
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, aoTexture != 0 ? aoTexture : defaultDataTexture);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, ssrTexture != 0 ? ssrTexture : defaultTransparentBlackTexture);

    glActiveTexture(GL_TEXTURE8);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
    glActiveTexture(GL_TEXTURE9);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skybox.getIrradianceMap());
    glActiveTexture(GL_TEXTURE10);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skybox.getPrefilterMap());
    glActiveTexture(GL_TEXTURE11);
    glBindTexture(GL_TEXTURE_2D, lights.ltcMatTexture());
    glActiveTexture(GL_TEXTURE12);
    glBindTexture(GL_TEXTURE_2D, lights.ltcMagTexture());

    glActiveTexture(GL_TEXTURE0);
}

bool RenderContext::ensurePrepassTarget(unsigned int width, unsigned int height)
{
    const GLuint sharedDepth = sceneFramebuffer.getDepthTexture();
    if (sharedDepth == 0 || width == 0 || height == 0)
    {
        return false;
    }

    if (prepassFbo != 0 && viewNormalTexture != 0 && prepassWidth == width && prepassHeight == height &&
        prepassDepthAttachment == sharedDepth)
    {
        return true;
    }

    GLuint newFbo = 0;
    GLuint newNormalTex = 0;
    glGenFramebuffers(1, &newFbo);
    glGenTextures(1, &newNormalTex);
    if (newFbo == 0 || newNormalTex == 0)
    {
        glDeleteFramebuffers(1, &newFbo);
        glDeleteTextures(1, &newNormalTex);
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, newFbo);

    glBindTexture(GL_TEXTURE_2D, newNormalTex);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RGBA16F,
                 static_cast<GLsizei>(width),
                 static_cast<GLsizei>(height),
                 0,
                 GL_RGBA,
                 GL_FLOAT,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, newNormalTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, sharedDepth, 0);

    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (!complete)
    {
        glDeleteFramebuffers(1, &newFbo);
        glDeleteTextures(1, &newNormalTex);
        return false;
    }

    destroyPrepassTarget();
    prepassFbo = newFbo;
    viewNormalTexture = newNormalTex;
    prepassDepthAttachment = sharedDepth;
    prepassWidth = width;
    prepassHeight = height;
    return true;
}

void RenderContext::destroyPrepassTarget()
{
    if (prepassFbo != 0)
    {
        glDeleteFramebuffers(1, &prepassFbo);
        prepassFbo = 0;
    }
    if (viewNormalTexture != 0)
    {
        glDeleteTextures(1, &viewNormalTexture);
        viewNormalTexture = 0;
    }
    prepassDepthAttachment = 0;
    prepassWidth = 0;
    prepassHeight = 0;
}

void RenderContext::bindPrepassFramebuffer()
{
    if (activeMsaaSamples > 1 && msaaPrepassFbo != 0)
    {
        glEnable(GL_MULTISAMPLE);
        glBindFramebuffer(GL_FRAMEBUFFER, msaaPrepassFbo);
        glViewport(0, 0, static_cast<GLsizei>(msaaWidth), static_cast<GLsizei>(msaaHeight));
        return;
    }
    glDisable(GL_MULTISAMPLE);
    glBindFramebuffer(GL_FRAMEBUFFER, prepassFbo);
    glViewport(0, 0, static_cast<GLsizei>(prepassWidth), static_cast<GLsizei>(prepassHeight));
}

unsigned int RenderContext::computeRequestedMsaaSamples() const noexcept
{
    unsigned int requested = 1;
    switch (config.rendering.msaaMode)
    {
        case Project::MsaaMode::MSAA2x:  requested = 2;  break;
        case Project::MsaaMode::MSAA4x:  requested = 4;  break;
        case Project::MsaaMode::MSAA8x:  requested = 8;  break;
        case Project::MsaaMode::MSAA16x: requested = 16; break;
        case Project::MsaaMode::Off:
        default: return 1;
    }
    GLint maxSamples = 1;
    GLint maxColorSamples = 1;
    GLint maxDepthSamples = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &maxColorSamples);
    glGetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &maxDepthSamples);
    const unsigned int cap = static_cast<unsigned int>(std::max(1, std::min({maxSamples, maxColorSamples, maxDepthSamples})));
    return std::clamp(requested, 1u, cap);
}

bool RenderContext::ensureMsaaResolveResources()
{
    if (fullscreenVAO != 0 && msaaResolveShader.getId() != 0 && msaaPrepassResolveShader.getId() != 0)
    {
        return true;
    }

    if (msaaResolveShader.getId() == 0)
    {
        if (!msaaResolveShader.load(engineResourcePath("shaders/post/msaa_resolve.glsl"), "#define PASS_COLOR"))
        {
            return false;
        }
        msaaResolveShader.use();
        msaaResolveShader.setInt("uMsaaColor", 0);
    }

    if (msaaPrepassResolveShader.getId() == 0)
    {
        if (!msaaPrepassResolveShader.load(engineResourcePath("shaders/post/msaa_resolve.glsl"), "#define PASS_PREPASS"))
        {
            return false;
        }
        msaaPrepassResolveShader.use();
        msaaPrepassResolveShader.setInt("uMsaaNormal", 0);
        msaaPrepassResolveShader.setInt("uMsaaDepth", 1);
    }

    return fullscreenVAO != 0;
}

void RenderContext::drawFullscreenTriangle() const noexcept
{
    if (fullscreenVAO == 0)
    {
        return;
    }
    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

bool RenderContext::ensureMsaaTargets(unsigned int width, unsigned int height, unsigned int samples)
{
    if (samples <= 1)
    {
        destroyMsaaTargets();
        return true;
    }
    if (msaaSceneFbo != 0 && msaaPrepassFbo != 0 && msaaWidth == width && msaaHeight == height &&
        activeMsaaSamples == samples)
    {
        return true;
    }

    destroyMsaaTargets();

    glGenFramebuffers(1, &msaaSceneFbo);
    glGenFramebuffers(1, &msaaPrepassFbo);
    glGenTextures(1, &msaaColorTex);
    glGenTextures(1, &msaaNormalTex);
    glGenTextures(1, &msaaDepthStencilTex);

    const auto s = static_cast<GLsizei>(samples);
    const auto w = static_cast<GLsizei>(width);
    const auto h = static_cast<GLsizei>(height);

    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaColorTex);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s, GL_RGBA16F, w, h, GL_TRUE);

    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaNormalTex);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s, GL_RGBA16F, w, h, GL_TRUE);
    
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s, GL_DEPTH24_STENCIL8, w, h, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D_MULTISAMPLE, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, msaaSceneFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, msaaColorTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex, 0);
    const bool sceneOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    glBindFramebuffer(GL_FRAMEBUFFER, msaaPrepassFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, msaaNormalTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex, 0);
    const bool prepassOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!sceneOk || !prepassOk)
    {
        destroyMsaaTargets();
        return false;
    }

    msaaWidth = width;
    msaaHeight = height;
    activeMsaaSamples = samples;
    return true;
}

void RenderContext::destroyMsaaTargets()
{
    if (msaaSceneFbo != 0)       { glDeleteFramebuffers(1, &msaaSceneFbo); msaaSceneFbo = 0; }
    if (msaaPrepassFbo != 0)     { glDeleteFramebuffers(1, &msaaPrepassFbo); msaaPrepassFbo = 0; }
    if (msaaColorTex != 0)       { glDeleteTextures(1, &msaaColorTex); msaaColorTex = 0; }
    if (msaaNormalTex != 0)      { glDeleteTextures(1, &msaaNormalTex); msaaNormalTex = 0; }
    if (msaaDepthStencilTex != 0){ glDeleteTextures(1, &msaaDepthStencilTex); msaaDepthStencilTex = 0; }
    msaaWidth = 0;
    msaaHeight = 0;
    activeMsaaSamples = 1;
}

void RenderContext::bindSceneRenderTarget()
{
    if (activeMsaaSamples > 1 && msaaSceneFbo != 0)
    {
        glEnable(GL_MULTISAMPLE);
        glBindFramebuffer(GL_FRAMEBUFFER, msaaSceneFbo);
        glViewport(0, 0, static_cast<GLsizei>(msaaWidth), static_cast<GLsizei>(msaaHeight));
        return;
    }
    glDisable(GL_MULTISAMPLE);
    sceneFramebuffer.bind();
}

void RenderContext::resolvePrepassIfMsaa()
{
    if (activeMsaaSamples <= 1 || msaaPrepassFbo == 0 || prepassFbo == 0)
        return;

    if (!ensureMsaaResolveResources())
    {
        const auto w = static_cast<GLint>(msaaWidth);
        const auto h = static_cast<GLint>(msaaHeight);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaPrepassFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prepassFbo);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }

    glDisable(GL_MULTISAMPLE);
    glBindFramebuffer(GL_FRAMEBUFFER, prepassFbo);
    glViewport(0, 0, static_cast<GLsizei>(prepassWidth), static_cast<GLsizei>(prepassHeight));

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);

    msaaPrepassResolveShader.use();
    msaaPrepassResolveShader.setInt("uSampleCount", static_cast<int>(activeMsaaSamples));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaNormalTex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex);

    drawFullscreenTriangle();

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
}

void RenderContext::resolveSceneColorIfMsaa()
{
    if (sceneColorResolved || activeMsaaSamples <= 1 || msaaSceneFbo == 0)
        return;

    const auto w = static_cast<GLint>(msaaWidth);
    const auto h = static_cast<GLint>(msaaHeight);

    if (ensureMsaaResolveResources())
    {
        glDisable(GL_MULTISAMPLE);
        sceneFramebuffer.bind();

        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glDisable(GL_STENCIL_TEST);

        msaaResolveShader.use();
        msaaResolveShader.setInt("uSampleCount", static_cast<int>(activeMsaaSamples));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaColorTex);

        drawFullscreenTriangle();

        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);

        // Blit depth/stencil for EditorScenePass (grid, preview, outlines)
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaSceneFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sceneFramebuffer.getFbo());
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    else
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaSceneFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sceneFramebuffer.getFbo());
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_MULTISAMPLE);
    }

    sceneColorResolved = true;
}

void RenderContext::shutdown()
{
    materials.shutdown();
    skybox.destroy();
    lastRequestedSkyKey.clear();
    defaultSkyHdrPath.clear();
    msaaResolveShader.destroy();
    msaaPrepassResolveShader.destroy();
    if (fullscreenVAO != 0)
    {
        glDeleteVertexArrays(1, &fullscreenVAO);
        fullscreenVAO = 0;
    }
    destroyPrepassTarget();
    destroyMsaaTargets();
    sceneFramebuffer.destroy();
    outputFramebuffer.destroy();
    shadows.shutdown();

    if (sceneUBO != 0)
    {
        glDeleteBuffers(1, &sceneUBO);
        sceneUBO = 0;
    }
    if (defaultDataTexture != 0)
    {
        glDeleteTextures(1, &defaultDataTexture);
        defaultDataTexture = 0;
    }
    if (defaultNormalTexture != 0)
    {
        glDeleteTextures(1, &defaultNormalTexture);
        defaultNormalTexture = 0;
    }
    if (defaultTransparentBlackTexture != 0)
    {
        glDeleteTextures(1, &defaultTransparentBlackTexture);
        defaultTransparentBlackTexture = 0;
    }
    if (brdfLUTTexture != 0)
    {
        glDeleteTextures(1, &brdfLUTTexture);
        brdfLUTTexture = 0;
    }

    lights.shutdown();
    initialized = false;

    sceneUniformsUploaded = false;
    uploadedTiledCullingState = false;
}
} // namespace Cthulhu::Rendering