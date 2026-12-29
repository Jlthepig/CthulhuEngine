#include "renderContext.hpp"

#include <algorithm>
#include <fstream>
#include <cmath>
#include <limits>

#include "log_utils.hpp"
#include "materialAsset.hpp"
#include "pathEncoding.hpp"
#include "project.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
std::string RenderContext::engineResourcePath(const std::filesystem::path &relative) const
{
    return Utils::pathToUtf8((config_.engineResourceRoot / relative).lexically_normal());
}

void RenderContext::syncSkybox(const std::string &skyTexturePath, const std::filesystem::path &resolvedSkyPath)
{
    const std::string requestedKey =
        skyTexturePath.empty() ? std::string{} : (skyTexturePath + "|" + Utils::pathToUtf8(resolvedSkyPath));
    if (requestedKey == lastRequestedSkyKey_)
    {
        return;
    }
    lastRequestedSkyKey_ = requestedKey;
    if (skyTexturePath.empty())
    {
        if (skybox_.getActiveHdrPath() != defaultSkyHdrPath_)
        {
            (void)skybox_.reloadHDR(defaultSkyHdrPath_);
        }
        return;
    }
    if (!resolvedSkyPath.empty())
    {
        if (skybox_.getActiveHdrPath() == resolvedSkyPath)
        {
            return;
        }
        if (skybox_.reloadHDR(resolvedSkyPath))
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
    if (skybox_.getActiveHdrPath() != defaultSkyHdrPath_)
    {
        (void)skybox_.reloadHDR(defaultSkyHdrPath_);
    }
}

bool RenderContext::init(GLFWwindow *window, const RenderConfig &config)
{
    if (window == nullptr)
    {
        return false;
    }

    config_ = config;

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    if (width <= 0 || height <= 0 ||
        !sceneFramebuffer_.create(static_cast<unsigned int>(width), static_cast<unsigned int>(height)))
    {
        Log::Print("FAILED TO CREATE SCENE FRAMEBUFFER", "RenderContext", LogType::LOG_ERROR);
        return false;
    }

    if (!outputFramebuffer_.create(static_cast<unsigned int>(width), static_cast<unsigned int>(height), 
        GL_RGBA8, true))
    {
        Log::Print("FAILED TO CREATE LDR OUTPUT FRAMEBUFFER", "RenderContext", LogType::LOG_ERROR);
        sceneFramebuffer_.destroy();
        return false;
    }

    if (!ensurePrepassTarget(static_cast<unsigned int>(width), static_cast<unsigned int>(height)))
    {
        Log::Print("FAILED TO CREATE DEPTH PREPASS TARGET", "RenderContext", LogType::LOG_ERROR);
        outputFramebuffer_.destroy();
        sceneFramebuffer_.destroy();
        return false;
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    defaultSkyHdrPath_ = (config_.engineResourceRoot / "images/Test2.hdr").lexically_normal();
    lastRequestedSkyKey_.clear();
    skybox_.load(config_.engineResourceRoot, defaultSkyHdrPath_);

    glGenTextures(1, &defaultDataTexture_);
    glBindTexture(GL_TEXTURE_2D, defaultDataTexture_);
    const unsigned char whitePixel[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    activeAOTexture_ = defaultDataTexture_;

    glGenTextures(1, &defaultTransparentBlackTexture_);
    glBindTexture(GL_TEXTURE_2D, defaultTransparentBlackTexture_);
    const unsigned char clearBlackPixel[4] = {0, 0, 0, 0};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, clearBlackPixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    activeSsrTexture_ = defaultTransparentBlackTexture_;

    glGenTextures(1, &defaultNormalTexture_);
    glBindTexture(GL_TEXTURE_2D, defaultNormalTexture_);
    const unsigned char flatNormalPixel[4] = {128, 128, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, flatNormalPixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    shadowMap_.init(config_.rendering.directionalShadowResolution,
                    config_.rendering.directionalShadowCascades,
                    config_.engineResourceRoot);
    pointShadowMap_.init(config_.rendering.localShadowResolution,
                         config_.rendering.localShadowResolution,
                         config_.engineResourceRoot);
    spotShadowMap_.init(config_.rendering.localShadowResolution, config_.engineResourceRoot);

    generateBrdfLUT();
    loadLtcLuts();

    glGenBuffers(1, &sceneUBO_);
    glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO_);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(sizeof(SceneUniforms)), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, sceneUBO_);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    GLint64 maxStorageBlockSize = 0;
    glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxStorageBlockSize);
    if (maxStorageBlockSize > 0)
    {
        maxPointLightCount_ = static_cast<std::size_t>(maxStorageBlockSize) / sizeof(PointLightGPU);
        maxSpotLightCount_ = static_cast<std::size_t>(maxStorageBlockSize) / sizeof(SpotLightGPU);
        maxAreaLightCount_ = static_cast<std::size_t>(maxStorageBlockSize) / sizeof(AreaLightGPU);
    }

    glGenBuffers(1, &pointLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, pointLightsSSBO_);
    if (maxPointLightCount_ > 0)
    {
        pointLightBufferCapacity_ = 1;
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(sizeof(PointLightGPU)), nullptr, GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, pointLightsSSBO_);

    glGenBuffers(1, &spotLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, spotLightsSSBO_);
    if (maxSpotLightCount_ > 0)
    {
        spotLightBufferCapacity_ = 1;
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(sizeof(SpotLightGPU)), nullptr, GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, spotLightsSSBO_);

    glGenBuffers(1, &areaLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, areaLightsSSBO_);
    if (maxAreaLightCount_ > 0)
    {
        areaLightBufferCapacity_ = 1;
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(sizeof(AreaLightGPU)), nullptr, GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, areaLightsSSBO_);

    glGenBuffers(1, &tilePointLightsSSBO_);
    glGenBuffers(1, &tileSpotLightsSSBO_);
    glGenBuffers(1, &tileAreaLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    if (!ensureTileLightBuffers(static_cast<unsigned int>(width), static_cast<unsigned int>(height)))
    {
        Log::Print("FAILED TO CREATE TILE LIGHT BUFFERS", "RenderContext", LogType::LOG_ERROR);
        shutdown();
        return false;
    }

    initialized_ = true;
    return true;
}

void RenderContext::generateBrdfLUT()
{
    Shader brdfShader;
    brdfShader.load(engineResourcePath("shaders/environment/ibl.glsl"), "#define PASS_BRDF");

    glGenTextures(1, &brdfLUTTexture_);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture_);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RG16F,
                 config_.brdfLUTSize,
                 config_.brdfLUTSize,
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
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLUTTexture_, 0);

    glViewport(0, 0, config_.brdfLUTSize, config_.brdfLUTSize);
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

void RenderContext::loadLtcLuts()
{
    constexpr int lutSize = 64;
    constexpr std::size_t floatCount = static_cast<std::size_t>(lutSize) * lutSize * 4;
    constexpr std::size_t expectedBytes = floatCount * sizeof(float);

    const auto createLutTexture = [&](const std::filesystem::path &relativePath, const glm::vec4 &fallbackValue) {
        std::vector<float> data(floatCount);
        const std::filesystem::path fullPath = (config_.engineResourceRoot / relativePath).lexically_normal();
        std::ifstream file(fullPath, std::ios::binary);
        bool loaded = false;
        if (file.is_open())
        {
            file.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(expectedBytes));
            loaded = static_cast<std::size_t>(file.gcount()) == expectedBytes;
        }

        if (!loaded)
        {
            Log::Print("LTC LUT MISSING OR INVALID (USING FALLBACK): " + Utils::pathToUtf8(fullPath),
                       "RenderContext",
                       LogType::LOG_WARNING);
            for (std::size_t i = 0; i < floatCount; i += 4)
            {
                data[i + 0] = fallbackValue.x;
                data[i + 1] = fallbackValue.y;
                data[i + 2] = fallbackValue.z;
                data[i + 3] = fallbackValue.w;
            }
        }

        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, lutSize, lutSize, 0, GL_RGBA, GL_FLOAT, data.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);
        return tex;
    };

    ltcMatTexture_ = createLutTexture("luts/ltc_mat.bin", glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    ltcMagTexture_ = createLutTexture("luts/ltc_mag.bin", glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
}

bool RenderContext::beginFrame(unsigned int width, unsigned int height, const RenderScene &scene)
{
    if (!initialized_ || width == 0 || height == 0)
    {
        return false;
    }

    if (!sceneFramebuffer_.resize(width, height) || !outputFramebuffer_.resize(width, height) ||
        !ensurePrepassTarget(width, height) || !ensureTileLightBuffers(width, height))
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
    sceneColorResolved_ = false;

    if (materialTextureCacheDirty_)
    {
        clearMaterialTextureCache();
        materialTextureCacheDirty_ = false;
    }

    shadowMap_.configure(config_.rendering.directionalShadowResolution, config_.rendering.directionalShadowCascades);
    pointShadowMap_.configure(config_.rendering.localShadowResolution);
    spotShadowMap_.configure(config_.rendering.localShadowResolution);
    syncSkybox(scene.environment.skyTexturePath, scene.resolvedSkyPath);

    depthPrepassCompleted_ = false;
    tileCullingCompleted_ = false;
    sceneUniformsUploaded_ = false;
    uploadedTiledCullingState_ = false;
    resetMaterialBindCache();
    activeAOTexture_ = defaultDataTexture_;
    activeBloomTexture_ = 0;
    activeSsrTexture_ = defaultTransparentBlackTexture_;
    if (ssrHistoryWidth_ != width || ssrHistoryHeight_ != height)
    {
        ssrHistoryValid_ = false;
    }


    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);

    activePointLightCount_ = uploadPointLights(scene.pointLights);
    activeSpotLightCount_ = uploadSpotLights(scene.spotLights);
    activeAreaLightCount_ = uploadAreaLights(scene.areaLights);

    return true;
}

std::size_t RenderContext::uploadPointLights(std::span<const PointLight> pointLights)
{
    const std::size_t activeCount =
        std::min(pointLights.size(),
                 std::min(maxPointLightCount_, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    if (pointLights.size() > activeCount && !pointLightLimitWarningLogged_)
    {
        Log::Print("POINT LIGHT COUNT EXCEEDED GPU STORAGE CAPACITY; EXTRA LIGHTS ARE IGNORED",
                   "RenderContext",
                   LogType::LOG_WARNING);
        pointLightLimitWarningLogged_ = true;
    }

    pointShadowLightIndices_.clear();
    std::size_t requestedPointShadows = 0;
    for (std::size_t i = 0; i < activeCount; ++i)
    {
        if (pointLights[i].castShadows && pointLights[i].intensity > 0.0f)
        {
            ++requestedPointShadows;
        }
    }

    const std::size_t cappedPointShadows = std::min(requestedPointShadows, KRAKEN_MAX_POINT_SHADOWS);
    activePointShadowCount_ = pointShadowMap_.ensureCapacity(cappedPointShadows);
    if (requestedPointShadows > activePointShadowCount_ && !pointShadowLimitWarningLogged_)
    {
        Log::Print("POINT SHADOW ARRAY CAPACITY EXCEEDED; REMAINING POINT LIGHTS WILL BE UNSHADOWED",
                   "RenderContext",
                   LogType::LOG_WARNING);
        pointShadowLimitWarningLogged_ = true;
    }

    pointLightStorage_.resize(activeCount);
    for (std::size_t i = 0; i < activeCount; ++i)
    {
        const PointLight &light = pointLights[i];
        const float effectiveRadius = light.radius > 0.01f ? light.radius : 10.0f;
        float shadowSlot = -1.0f;
        if (light.castShadows && light.intensity > 0.0f && pointShadowLightIndices_.size() < activePointShadowCount_)
        {
            shadowSlot = static_cast<float>(pointShadowLightIndices_.size());
            pointShadowLightIndices_.push_back(i);
        }
        pointLightStorage_[i].position = glm::vec4(light.position, effectiveRadius);
        pointLightStorage_[i].colorIntensity = glm::vec4(light.color, light.intensity);
        pointLightStorage_[i].attenuation = glm::vec4(light.constant, light.linear, light.quadratic, shadowSlot);
    }

    const auto uploadSsbo = [](GLuint ssbo, GLuint binding, std::size_t activeCount, std::size_t &capacity,
                               std::size_t maxCount, std::size_t elemSize, const void *data) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
        if (activeCount > capacity)
        {
            const std::size_t doubled = capacity == 0 ? 1 : capacity * 2;
            capacity = std::min(maxCount, std::max(activeCount, doubled));
            glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(capacity * elemSize), nullptr,
                         GL_DYNAMIC_DRAW);
        }
        if (activeCount > 0)
        {
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, static_cast<GLsizeiptr>(activeCount * elemSize), data);
        }
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, ssbo);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    };

    uploadSsbo(pointLightsSSBO_, 1, activeCount, pointLightBufferCapacity_, maxPointLightCount_, sizeof(PointLightGPU),
               pointLightStorage_.data());

    return activeCount;
}

std::size_t RenderContext::uploadSpotLights(std::span<const SpotLight> spotLights)
{
    const std::size_t activeCount =
        std::min(spotLights.size(),
                 std::min(maxSpotLightCount_, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    if (spotLights.size() > activeCount && !spotLightLimitWarningLogged_)
    {
        Log::Print("SPOT LIGHT COUNT EXCEEDED GPU STORAGE CAPACITY; EXTRA LIGHTS ARE IGNORED",
                   "RenderContext",
                   LogType::LOG_WARNING);
        spotLightLimitWarningLogged_ = true;
    }

    spotShadowLightIndices_.clear();
    std::size_t requestedSpotShadows = 0;
    for (std::size_t i = 0; i < activeCount; ++i)
    {
        if (spotLights[i].castShadows && spotLights[i].intensity > 0.0f)
        {
            ++requestedSpotShadows;
        }
    }

    const std::size_t cappedSpotShadows = std::min(requestedSpotShadows, KRAKEN_MAX_SPOT_SHADOWS);
    activeSpotShadowCount_ = spotShadowMap_.ensureCapacity(cappedSpotShadows);
    if (requestedSpotShadows > activeSpotShadowCount_ && !spotShadowLimitWarningLogged_)
    {
        Log::Print("SPOT SHADOW ARRAY CAPACITY EXCEEDED; REMAINING SPOT LIGHTS WILL BE UNSHADOWED",
                   "RenderContext",
                   LogType::LOG_WARNING);
        spotShadowLimitWarningLogged_ = true;
    }

    spotLightStorage_.resize(activeCount);
    for (std::size_t i = 0; i < activeCount; ++i)
    {
        const SpotLight &light = spotLights[i];
        const float range = light.range > 0.01f ? light.range : 12.0f;
        const float dirLen = glm::length(light.direction);
        const glm::vec3 dir = dirLen > 1e-4f ? (light.direction / dirLen) : glm::vec3(0.0f, -1.0f, 0.0f);
        const float innerDeg = std::clamp(light.innerConeDegrees, 0.5f, 84.5f);
        const float outerDeg = std::clamp(std::max(light.outerConeDegrees, innerDeg + 0.5f), 1.0f, 85.0f);
        const float innerCos = std::cos(glm::radians(innerDeg));
        const float outerCos = std::cos(glm::radians(outerDeg));

        float shadowSlot = -1.0f;
        if (light.castShadows && light.intensity > 0.0f && spotShadowLightIndices_.size() < activeSpotShadowCount_)
        {
            shadowSlot = static_cast<float>(spotShadowLightIndices_.size());
            spotShadowLightIndices_.push_back(i);
        }

        spotLightStorage_[i].positionRange = glm::vec4(light.position, range);
        spotLightStorage_[i].directionInnerCos = glm::vec4(dir, innerCos);
        spotLightStorage_[i].colorIntensity = glm::vec4(light.color, light.intensity);
        spotLightStorage_[i].outerCosShadowPad = glm::vec4(outerCos, shadowSlot, 0.0f, 0.0f);
    }

    const auto uploadSsbo = [](GLuint ssbo, GLuint binding, std::size_t activeCount, std::size_t &capacity,
                               std::size_t maxCount, std::size_t elemSize, const void *data) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
        if (activeCount > capacity)
        {
            const std::size_t doubled = capacity == 0 ? 1 : capacity * 2;
            capacity = std::min(maxCount, std::max(activeCount, doubled));
            glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(capacity * elemSize), nullptr,
                         GL_DYNAMIC_DRAW);
        }
        if (activeCount > 0)
        {
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, static_cast<GLsizeiptr>(activeCount * elemSize), data);
        }
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, ssbo);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    };
    uploadSsbo(spotLightsSSBO_, 2, activeCount, spotLightBufferCapacity_, maxSpotLightCount_, sizeof(SpotLightGPU),
               spotLightStorage_.data());

    return activeCount;
}

std::size_t RenderContext::uploadAreaLights(std::span<const AreaLight> areaLights)
{
    const std::size_t activeCount =
        std::min(areaLights.size(),
                 std::min(maxAreaLightCount_, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    if (areaLights.size() > activeCount && !areaLightLimitWarningLogged_)
    {
        Log::Print("AREA LIGHT COUNT EXCEEDED GPU STORAGE CAPACITY; EXTRA LIGHTS ARE IGNORED",
                   "RenderContext",
                   LogType::LOG_WARNING);
        areaLightLimitWarningLogged_ = true;
    }

    areaLightStorage_.resize(activeCount);
    for (std::size_t i = 0; i < activeCount; ++i)
    {
        const AreaLight &light = areaLights[i];
        const float halfW = std::max(light.width * 0.5f, 0.01f);
        const float halfH = std::max(light.height * 0.5f, 0.01f);
        const float cornerDist = std::sqrt(halfW * halfW + halfH * halfH);
        const float effectiveRange = std::max(light.range, cornerDist + 0.5f);

        const float rightLen = glm::length(light.right);
        const glm::vec3 rAxis = rightLen > 1e-4f ? (light.right / rightLen) : glm::vec3(1.0f, 0.0f, 0.0f);
        glm::vec3 uAxis = light.up - rAxis * glm::dot(light.up, rAxis);
        const float upLen = glm::length(uAxis);
        if (upLen > 1e-4f)
        {
            uAxis /= upLen;
        }
        else
        {
            const glm::vec3 fallback = std::abs(rAxis.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
            uAxis = glm::normalize(glm::cross(fallback, rAxis));
        }

        areaLightStorage_[i].positionRange = glm::vec4(light.position, effectiveRange);
        areaLightStorage_[i].rightHalfWidth = glm::vec4(rAxis, halfW);
        areaLightStorage_[i].upHalfHeight = glm::vec4(uAxis, halfH);
        areaLightStorage_[i].colorIntensity = glm::vec4(light.color, std::max(light.intensity, 0.0f));
        areaLightStorage_[i].flags = glm::vec4(light.twoSided ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, areaLightsSSBO_);
    if (activeCount > areaLightBufferCapacity_)
    {
        const std::size_t doubled = areaLightBufferCapacity_ == 0 ? 1 : areaLightBufferCapacity_ * 2;
        areaLightBufferCapacity_ = std::min(maxAreaLightCount_, std::max(activeCount, doubled));
        glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(areaLightBufferCapacity_ * sizeof(AreaLightGPU)),
                     nullptr, GL_DYNAMIC_DRAW);
    }
    if (activeCount > 0)
    {
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, static_cast<GLsizeiptr>(activeCount * sizeof(AreaLightGPU)),
                        areaLightStorage_.data());
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, areaLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    return activeCount;
}

bool RenderContext::ensureTileLightBuffers(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0 || tilePointLightsSSBO_ == 0 || tileSpotLightsSSBO_ == 0 || tileAreaLightsSSBO_ == 0)
    {
        return false;
    }

    tileCountX_ = (width + KRAKEN_TILE_SIZE - 1u) / KRAKEN_TILE_SIZE;
    tileCountY_ = (height + KRAKEN_TILE_SIZE - 1u) / KRAKEN_TILE_SIZE;
    const std::size_t requiredTiles = static_cast<std::size_t>(tileCountX_) * static_cast<std::size_t>(tileCountY_);

    if (requiredTiles > tileBufferCapacity_)
    {
        const GLsizeiptr bytes = static_cast<GLsizeiptr>(requiredTiles * sizeof(TileLightListGPU));

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, tilePointLightsSSBO_);
        glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, nullptr, GL_DYNAMIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, tileSpotLightsSSBO_);
        glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, nullptr, GL_DYNAMIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, tileAreaLightsSSBO_);
        glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, nullptr, GL_DYNAMIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        tileBufferCapacity_ = requiredTiles;
    }

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, tilePointLightsSSBO_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, tileSpotLightsSSBO_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, tileAreaLightsSSBO_);
    return true;
}

void RenderContext::setDirectionalLightDir(const glm::vec3 &direction)
{
    shadowMap_.setLightDir(direction);
}

void RenderContext::setRenderingSettings(const Project::ProjectRenderingSettings &settings)
{
    config_.rendering = settings;
    config_.clearColor = glm::vec4(settings.clearColor[0], settings.clearColor[1], settings.clearColor[2], 1.0f);
}

void RenderContext::uploadSceneUniforms(const RenderScene &scene, const RenderView &view)
{
    if (sceneUniformsUploaded_)
    {
        if (uploadedTiledCullingState_ != tileCullingCompleted_)
        {
            const int32_t enabled = tileCullingCompleted_ ? 1 : 0;
            glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO_);
            glBufferSubData(GL_UNIFORM_BUFFER,
                            static_cast<GLintptr>(offsetof(SceneUniforms, tiledCullingEnabled)),
                            static_cast<GLsizeiptr>(sizeof(int32_t)),
                            &enabled);
            glBindBuffer(GL_UNIFORM_BUFFER, 0);
            uploadedTiledCullingState_ = tileCullingCompleted_;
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

    uboData.pointLightCount = static_cast<int32_t>(activePointLightCount_);
    uboData.pointShadowCount = static_cast<int32_t>(activePointShadowCount_);
    uboData.pointShadowfarPlane = view.farPlane;
    uboData.spotLightCount = static_cast<int32_t>(activeSpotLightCount_);
    uboData.tileCountX = static_cast<int32_t>(tileCountX_);
    uboData.tileCountY = static_cast<int32_t>(tileCountY_);
    uboData.tiledCullingEnabled = tileCullingCompleted_ ? 1 : 0;
    uboData.screenWidth = static_cast<int32_t>(view.width);
    uboData.screenHeight = static_cast<int32_t>(view.height);
    uboData.areaLightCount = static_cast<int32_t>(activeAreaLightCount_);
    uboData.ambientColorEnergy =
        glm::vec4(scene.environment.ambientColor, std::max(scene.environment.ambientEnergy, 0.0f));
    uboData.envSkyParams = glm::vec4(glm::radians(scene.environment.skyRotationDegrees),
                                     std::clamp(scene.environment.ambientSkyMix, 0.0f, 1.0f),
                                     static_cast<float>(scene.environment.ambientSource),
                                     std::max(scene.environment.backgroundEnergy, 0.0f));

    const auto &csmMatrices = shadowMap_.getCascadeMatrices();
    for (unsigned int i = 0; i < MAX_SHADOW_CASCADES; ++i)
    {
        uboData.cascadeMatrices[i] = csmMatrices[i];
    }
    uboData.cascadeSplits = shadowMap_.getCascadeSplits();
    uboData.cascadeTexelSizes = shadowMap_.getCascadeTexelSizes();
    const bool dirShadowsOn = scene.sunLight.castShadows && scene.sunLight.intensity > 0.0f;
    uboData.shadowParams = glm::vec4(static_cast<float>(shadowMap_.getCascadeCount()),
                                     dirShadowsOn ? 1.0f : 0.0f,
                                     shadowMap_.getShadowFarDistance(),
                                     static_cast<float>(activeSpotShadowCount_));

    const auto &spotMatrices = spotShadowMap_.getLightMatrices();
    for (std::size_t i = 0; i < KRAKEN_MAX_SPOT_SHADOWS; ++i)
    {
        uboData.spotShadowMatrices[i] = spotMatrices[i];
    }
    uboData.fogParams = glm::vec4(std::max(view.fogStart, 0.0f),
                                  view.fogHeight,
                                  std::clamp(view.fogSunScatter, 0.0f, 1.0f),
                                  std::clamp(view.fogSkyAffect, 0.0f, 1.0f));

    glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO_);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(SceneUniforms)), &uboData);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    sceneUniformsUploaded_ = true;
    uploadedTiledCullingState_ = tileCullingCompleted_;
}

void RenderContext::overrideSceneProjection(const glm::mat4 &projection)
{
    if (sceneUBO_ == 0)
    {
        return;
    }
    glBindBuffer(GL_UNIFORM_BUFFER, sceneUBO_);
    glBufferSubData(GL_UNIFORM_BUFFER,
                    static_cast<GLintptr>(offsetof(SceneUniforms, projection)),
                    static_cast<GLsizeiptr>(sizeof(glm::mat4)),
                    &projection);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void RenderContext::bindPbrGlobalTextures()
{
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, shadowMap_.getDepthMap());
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, pointShadowMap_.getDepthCubeMapArray());
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotShadowMap_.getDepthMap());
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, activeAOTexture_ != 0 ? activeAOTexture_ : defaultDataTexture_);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, activeSsrTexture_ != 0 ? activeSsrTexture_ : defaultTransparentBlackTexture_);

    glActiveTexture(GL_TEXTURE8);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture_);
    glActiveTexture(GL_TEXTURE9);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skybox_.getIrradianceMap());
    glActiveTexture(GL_TEXTURE10);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skybox_.getPrefilterMap());
    glActiveTexture(GL_TEXTURE11);
    glBindTexture(GL_TEXTURE_2D, ltcMatTexture_);
    glActiveTexture(GL_TEXTURE12);
    glBindTexture(GL_TEXTURE_2D, ltcMagTexture_);

    glActiveTexture(GL_TEXTURE0);
}

void RenderContext::resetMaterialBindCache() noexcept
{
    cachedMaterialShader_ = 0;
    cachedMaterialPtr_ = nullptr;
    cachedMaterialAssetPtr_ = nullptr;
    cachedDefaultMaterial_ = false;
    cachedBaseTex_ = 0;
    cachedMrTex_ = 0;
    cachedNormalTex_ = 0;
    cachedEmissiveTex_ = 0;
}

void RenderContext::bindDefaultMaterial(Shader &shader)
{
    const unsigned int sid = shader.getId();
    if (cachedMaterialShader_ == sid && cachedDefaultMaterial_)
    {
        return;
    }
    cachedMaterialShader_ = sid;
    cachedMaterialPtr_ = nullptr;
    cachedMaterialAssetPtr_ = nullptr;
    cachedDefaultMaterial_ = true;

    shader.setVec4("uBaseColorFactor", glm::vec4(1.0f));
    shader.setFloat("uMetallicFactor", 0.0f);
    shader.setFloat("uRoughnessFactor", 1.0f);
    shader.setInt("uAlphaMode", static_cast<int>(AlphaMode::Opaque));
    shader.setFloat("uAlphaCutoff", 0.5f);
    shader.setVec2("uUvTiling", glm::vec2(1.0f));
    shader.setFloat("uAoStrength", 0.0f);
    shader.setFloat("uNormalStrength", 1.0f);
    shader.setVec3("uEmissiveFactor", glm::vec3(0.0f));

    if (cachedBaseTex_ != defaultDataTexture_)
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, defaultDataTexture_);
        cachedBaseTex_ = defaultDataTexture_;
    }
    if (cachedMrTex_ != defaultDataTexture_)
    {
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, defaultDataTexture_);
        cachedMrTex_ = defaultDataTexture_;
    }
    if (cachedNormalTex_ != defaultNormalTexture_)
    {
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, defaultNormalTexture_);
        cachedNormalTex_ = defaultNormalTexture_;
    }
    if (cachedEmissiveTex_ != defaultDataTexture_)
    {
        glActiveTexture(GL_TEXTURE13);
        glBindTexture(GL_TEXTURE_2D, defaultDataTexture_);
        cachedEmissiveTex_ = defaultDataTexture_;
    }
}

void RenderContext::bindMaterial(Shader &shader, const Material &material, const std::vector<Texture> &modelTextures)
{
    const unsigned int sid = shader.getId();
    if (cachedMaterialShader_ == sid && cachedMaterialPtr_ == &material && !cachedDefaultMaterial_)
    {
        return;
    }
    cachedMaterialShader_ = sid;
    cachedMaterialPtr_ = &material;
    cachedMaterialAssetPtr_ = nullptr;
    cachedDefaultMaterial_ = false;

    shader.setVec4("uBaseColorFactor", material.baseColorFactor);
    shader.setFloat("uMetallicFactor", material.metallicFactor);
    shader.setFloat("uRoughnessFactor", material.roughnessFactor);
    shader.setInt("uAlphaMode", static_cast<int>(material.alphaMode));
    shader.setFloat("uAlphaCutoff", material.alphaCutoff);
    shader.setVec2("uUvTiling", glm::vec2(1.0f));
    shader.setFloat("uAoStrength", 0.0f);
    shader.setFloat("uNormalStrength", 1.0f);
    shader.setVec3("uEmissiveFactor", glm::vec3(0.0f));

    const GLuint baseTex =
        (material.baseColorTextureIndex >= 0 && material.baseColorTextureIndex < static_cast<int>(modelTextures.size()))
            ? modelTextures[static_cast<std::size_t>(material.baseColorTextureIndex)].getID()
            : defaultDataTexture_;
    if (cachedBaseTex_ != baseTex)
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, baseTex);
        cachedBaseTex_ = baseTex;
    }

    const GLuint mrTex = (material.metallicRoughnessTextureIndex >= 0 &&
                          material.metallicRoughnessTextureIndex < static_cast<int>(modelTextures.size()))
                             ? modelTextures[static_cast<std::size_t>(material.metallicRoughnessTextureIndex)].getID()
                             : defaultDataTexture_;
    if (cachedMrTex_ != mrTex)
    {
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, mrTex);
        cachedMrTex_ = mrTex;
    }

    const GLuint normalTex =
        (material.normalTextureIndex >= 0 && material.normalTextureIndex < static_cast<int>(modelTextures.size()))
            ? modelTextures[static_cast<std::size_t>(material.normalTextureIndex)].getID()
            : defaultNormalTexture_;
    if (cachedNormalTex_ != normalTex)
    {
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, normalTex);
        cachedNormalTex_ = normalTex;
    }
    if (cachedEmissiveTex_ != defaultDataTexture_)
    {
        glActiveTexture(GL_TEXTURE13);
        glBindTexture(GL_TEXTURE_2D, defaultDataTexture_);
        cachedEmissiveTex_ = defaultDataTexture_;
    }
}

bool RenderContext::ensurePrepassTarget(unsigned int width, unsigned int height)
{
    const GLuint sharedDepth = sceneFramebuffer_.getDepthTexture();
    if (sharedDepth == 0 || width == 0 || height == 0)
    {
        return false;
    }

    if (prepassFbo_ != 0 && viewNormalTexture_ != 0 && prepassWidth_ == width && prepassHeight_ == height &&
        prepassDepthAttachment_ == sharedDepth)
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
    prepassFbo_ = newFbo;
    viewNormalTexture_ = newNormalTex;
    prepassDepthAttachment_ = sharedDepth;
    prepassWidth_ = width;
    prepassHeight_ = height;
    return true;
}

void RenderContext::destroyPrepassTarget()
{
    if (prepassFbo_ != 0)
    {
        glDeleteFramebuffers(1, &prepassFbo_);
        prepassFbo_ = 0;
    }
    if (viewNormalTexture_ != 0)
    {
        glDeleteTextures(1, &viewNormalTexture_);
        viewNormalTexture_ = 0;
    }
    prepassDepthAttachment_ = 0;
    prepassWidth_ = 0;
    prepassHeight_ = 0;
    depthPrepassCompleted_ = false;
}

void RenderContext::bindPrepassFramebuffer()
{
    if (activeMsaaSamples_ > 1 && msaaPrepassFbo_ != 0)
    {
        glEnable(GL_MULTISAMPLE);
        glBindFramebuffer(GL_FRAMEBUFFER, msaaPrepassFbo_);
        glViewport(0, 0, static_cast<GLsizei>(msaaWidth_), static_cast<GLsizei>(msaaHeight_));
        return;
    }
    glDisable(GL_MULTISAMPLE);
    glBindFramebuffer(GL_FRAMEBUFFER, prepassFbo_);
    glViewport(0, 0, static_cast<GLsizei>(prepassWidth_), static_cast<GLsizei>(prepassHeight_));
}

void RenderContext::bindDefaultPrepassMaterial(Shader &shader)
{
    const unsigned int sid = shader.getId();
    if (cachedMaterialShader_ == sid && cachedDefaultMaterial_)
    {
        return;
    }
    cachedMaterialShader_ = sid;
    cachedMaterialPtr_ = nullptr;
    cachedMaterialAssetPtr_ = nullptr;
    cachedDefaultMaterial_ = true;

    shader.setVec4("uBaseColorFactor", glm::vec4(1.0f));
    shader.setFloat("uRoughnessFactor", 1.0f);
    shader.setInt("uAlphaMode", static_cast<int>(AlphaMode::Opaque));
    shader.setFloat("uAlphaCutoff", 0.5f);
    shader.setVec2("uUvTiling", glm::vec2(1.0f));
    shader.setFloat("uNormalStrength", 1.0f);

    if (cachedMrTex_ != defaultDataTexture_)
    {
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, defaultDataTexture_);
        cachedMrTex_ = defaultDataTexture_;
    }
    if (cachedNormalTex_ != defaultNormalTexture_)
    {
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, defaultNormalTexture_);
        cachedNormalTex_ = defaultNormalTexture_;
    }
}

void RenderContext::bindPrepassMaterial(Shader &shader,
                                        const Material &material,
                                        const std::vector<Texture> &modelTextures)
{
    const unsigned int sid = shader.getId();
    if (cachedMaterialShader_ == sid && cachedMaterialPtr_ == &material && !cachedDefaultMaterial_)
    {
        return;
    }
    cachedMaterialShader_ = sid;
    cachedMaterialPtr_ = &material;
    cachedMaterialAssetPtr_ = nullptr;
    cachedDefaultMaterial_ = false;

    shader.setVec4("uBaseColorFactor", material.baseColorFactor);
    shader.setFloat("uRoughnessFactor", material.roughnessFactor);
    shader.setInt("uAlphaMode", static_cast<int>(material.alphaMode));
    shader.setFloat("uAlphaCutoff", material.alphaCutoff);
    shader.setVec2("uUvTiling", glm::vec2(1.0f));
    shader.setFloat("uNormalStrength", 1.0f);

    if (material.alphaMode == AlphaMode::Mask)
    {
        const GLuint baseTex =
            (material.baseColorTextureIndex >= 0 &&
             material.baseColorTextureIndex < static_cast<int>(modelTextures.size()))
                ? modelTextures[static_cast<std::size_t>(material.baseColorTextureIndex)].getID()
                : defaultDataTexture_;
        if (cachedBaseTex_ != baseTex)
        {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, baseTex);
            cachedBaseTex_ = baseTex;
        }
    }

    const GLuint mrTex = (material.metallicRoughnessTextureIndex >= 0 &&
                          material.metallicRoughnessTextureIndex < static_cast<int>(modelTextures.size()))
                             ? modelTextures[static_cast<std::size_t>(material.metallicRoughnessTextureIndex)].getID()
                             : defaultDataTexture_;
    if (cachedMrTex_ != mrTex)
    {
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, mrTex);
        cachedMrTex_ = mrTex;
    }

    const GLuint normalTex =
        (material.normalTextureIndex >= 0 && material.normalTextureIndex < static_cast<int>(modelTextures.size()))
            ? modelTextures[static_cast<std::size_t>(material.normalTextureIndex)].getID()
            : defaultNormalTexture_;
    if (cachedNormalTex_ != normalTex)
    {
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, normalTex);
        cachedNormalTex_ = normalTex;
    }
}

void RenderContext::clearMaterialTextureCache()
{
    materialTextureCache_.clear();
}

GLuint RenderContext::resolveMaterialTexture(const std::string &resourcePath,
                                             bool isSRGB,
                                             const Project::Project *project,
                                             GLuint fallback)
{
    if (resourcePath.empty() || !project)
        return fallback;

    const std::string cacheKey = (isSRGB ? "srgb|" : "lin|") + resourcePath;
    if (const auto it = materialTextureCache_.find(cacheKey); it != materialTextureCache_.end())
        return it->second.loaded ? it->second.texture.getID() : fallback;

    CachedMaterialTexture entry{};
    if (const auto file = project->resolveResourcePath(resourcePath))
    {
        entry.loaded = entry.texture.loadFromFile(*file, isSRGB);
    }

    const GLuint id = entry.loaded ? entry.texture.getID() : fallback;
    materialTextureCache_.emplace(cacheKey, std::move(entry));
    return id;
}

GLuint RenderContext::resolveMaterialOrmTexture(const Assets::MaterialAsset &asset, const Project::Project *project)
{
    const bool hasSeparate =
        !asset.aoTexture.empty() || !asset.roughnessTexture.empty() || !asset.metallicTexture.empty();
    if (!hasSeparate)
    {
        return resolveMaterialTexture(asset.ormTexture, false, project, defaultDataTexture_);
    }

    if (!project)
        return defaultDataTexture_;

    const std::string cacheKey =
        "pack|" + asset.ormTexture + "|" + asset.aoTexture + "|" + asset.roughnessTexture + "|" + asset.metallicTexture;
    if (const auto it = materialTextureCache_.find(cacheKey); it != materialTextureCache_.end())
        return it->second.loaded ? it->second.texture.getID() : defaultDataTexture_;

    const auto resolveOrEmpty = [project](const std::string &res) -> std::filesystem::path {
        if (res.empty())
            return {};
        const auto resolved = project->resolveResourcePath(res);
        return resolved ? *resolved : std::filesystem::path{};
    };

    CachedMaterialTexture entry{};
    entry.loaded = entry.texture.loadPackedORM(resolveOrEmpty(asset.ormTexture),
                                               resolveOrEmpty(asset.aoTexture),
                                               resolveOrEmpty(asset.roughnessTexture),
                                               resolveOrEmpty(asset.metallicTexture));

    const GLuint id = entry.loaded ? entry.texture.getID() : defaultDataTexture_;
    materialTextureCache_.emplace(cacheKey, std::move(entry));
    return id;
}

void RenderContext::bindMaterialAsset(Shader &shader,
                                      const Assets::MaterialAsset &asset,
                                      const Project::Project *project)
{
    const unsigned int sid = shader.getId();
    if (cachedMaterialShader_ == sid && cachedMaterialAssetPtr_ == &asset && !cachedDefaultMaterial_)
        return;

    cachedMaterialShader_ = sid;
    cachedMaterialPtr_ = nullptr;
    cachedMaterialAssetPtr_ = &asset;
    cachedDefaultMaterial_ = false;

    shader.setVec4("uBaseColorFactor", asset.baseColorFactor);
    shader.setFloat("uMetallicFactor", asset.metallicFactor);
    shader.setFloat("uRoughnessFactor", asset.roughnessFactor);
    shader.setInt("uAlphaMode", static_cast<int>(asset.alphaMode));
    shader.setFloat("uAlphaCutoff", asset.alphaCutoff);
    shader.setVec2("uUvTiling", asset.uvTiling);
    shader.setFloat("uAoStrength", asset.aoStrength);
    shader.setFloat("uNormalStrength", asset.normalStrength);
    shader.setVec3("uEmissiveFactor", asset.emissiveColor * asset.emissiveIntensity);

    // Resolve all textures before binding units (cache-miss loads touch the active GL_TEXTURE_2D unit).
    const GLuint baseTex = resolveMaterialTexture(asset.albedoTexture, true, project, defaultDataTexture_);
    const GLuint mrTex = resolveMaterialOrmTexture(asset, project);
    const GLuint normalTex = resolveMaterialTexture(asset.normalTexture, false, project, defaultNormalTexture_);
    const GLuint emissiveTex = resolveMaterialTexture(asset.emissiveTexture, true, project, defaultDataTexture_);

    if (cachedBaseTex_ != baseTex)
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, baseTex);
        cachedBaseTex_ = baseTex;
    }
    if (cachedMrTex_ != mrTex)
    {
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, mrTex);
        cachedMrTex_ = mrTex;
    }
    if (cachedNormalTex_ != normalTex)
    {
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, normalTex);
        cachedNormalTex_ = normalTex;
    }
    if (cachedEmissiveTex_ != emissiveTex)
    {
        glActiveTexture(GL_TEXTURE13);
        glBindTexture(GL_TEXTURE_2D, emissiveTex);
        cachedEmissiveTex_ = emissiveTex;
    }
}

void RenderContext::bindPrepassMaterialAsset(Shader &shader,
                                             const Assets::MaterialAsset &asset,
                                             const Project::Project *project)
{
    const unsigned int sid = shader.getId();
    if (cachedMaterialShader_ == sid && cachedMaterialAssetPtr_ == &asset && !cachedDefaultMaterial_)
        return;

    cachedMaterialShader_ = sid;
    cachedMaterialPtr_ = nullptr;
    cachedMaterialAssetPtr_ = &asset;
    cachedDefaultMaterial_ = false;

    shader.setFloat("uRoughnessFactor", asset.roughnessFactor);
    shader.setInt("uAlphaMode", static_cast<int>(asset.alphaMode));
    shader.setFloat("uAlphaCutoff", asset.alphaCutoff);
    shader.setVec4("uBaseColorFactor", asset.baseColorFactor);
    shader.setVec2("uUvTiling", asset.uvTiling);
    shader.setFloat("uNormalStrength", asset.normalStrength);

    // Resolve all textures before binding units (cache-miss loads touch the active GL_TEXTURE_2D unit).
    const GLuint baseTex = asset.alphaMode == AlphaMode::Mask
                               ? resolveMaterialTexture(asset.albedoTexture, true, project, defaultDataTexture_)
                               : 0;
    const GLuint mrTex = resolveMaterialOrmTexture(asset, project);
    const GLuint normalTex = resolveMaterialTexture(asset.normalTexture, false, project, defaultNormalTexture_);

    if (asset.alphaMode == AlphaMode::Mask && cachedBaseTex_ != baseTex)
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, baseTex);
        cachedBaseTex_ = baseTex;
    }
    if (cachedMrTex_ != mrTex)
    {
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, mrTex);
        cachedMrTex_ = mrTex;
    }
    if (cachedNormalTex_ != normalTex)
    {
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, normalTex);
        cachedNormalTex_ = normalTex;
    }
}

unsigned int RenderContext::computeRequestedMsaaSamples() const noexcept
{
    unsigned int requested = 1;
    switch (config_.rendering.msaaMode)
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
    if (msaaResolveVAO_ != 0 && msaaResolveShader_.getId() != 0 && msaaPrepassResolveShader_.getId() != 0)
    {
        return true;
    }

    if (msaaResolveShader_.getId() == 0)
    {
        if (!msaaResolveShader_.load(engineResourcePath("shaders/post/msaa_resolve.glsl"), "#define PASS_COLOR"))
        {
            return false;
        }
        msaaResolveShader_.use();
        msaaResolveShader_.setInt("uMsaaColor", 0);
    }

    if (msaaPrepassResolveShader_.getId() == 0)
    {
        if (!msaaPrepassResolveShader_.load(engineResourcePath("shaders/post/msaa_resolve.glsl"), "#define PASS_PREPASS"))
        {
            return false;
        }
        msaaPrepassResolveShader_.use();
        msaaPrepassResolveShader_.setInt("uMsaaNormal", 0);
        msaaPrepassResolveShader_.setInt("uMsaaDepth", 1);
    }

    if (msaaResolveVAO_ == 0)
    {
        glGenVertexArrays(1, &msaaResolveVAO_);
    }

    return msaaResolveVAO_ != 0;
}

bool RenderContext::ensureMsaaTargets(unsigned int width, unsigned int height, unsigned int samples)
{
    if (samples <= 1)
    {
        destroyMsaaTargets();
        return true;
    }
    if (msaaSceneFbo_ != 0 && msaaPrepassFbo_ != 0 && msaaWidth_ == width && msaaHeight_ == height &&
        activeMsaaSamples_ == samples)
    {
        return true;
    }

    destroyMsaaTargets();

    glGenFramebuffers(1, &msaaSceneFbo_);
    glGenFramebuffers(1, &msaaPrepassFbo_);
    glGenTextures(1, &msaaColorTex_);
    glGenTextures(1, &msaaNormalTex_);
    glGenTextures(1, &msaaDepthStencilTex_);

    const auto s = static_cast<GLsizei>(samples);
    const auto w = static_cast<GLsizei>(width);
    const auto h = static_cast<GLsizei>(height);

    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaColorTex_);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s, GL_RGBA16F, w, h, GL_TRUE);

    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaNormalTex_);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s, GL_RGBA16F, w, h, GL_TRUE);

    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex_);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, s, GL_DEPTH24_STENCIL8, w, h, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D_MULTISAMPLE, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, msaaSceneFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, msaaColorTex_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex_, 0);
    const bool sceneOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    glBindFramebuffer(GL_FRAMEBUFFER, msaaPrepassFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, msaaNormalTex_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex_, 0);
    const bool prepassOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!sceneOk || !prepassOk)
    {
        destroyMsaaTargets();
        return false;
    }

    msaaWidth_ = width;
    msaaHeight_ = height;
    activeMsaaSamples_ = samples;
    return true;
}

void RenderContext::destroyMsaaTargets()
{
    if (msaaSceneFbo_ != 0)       { glDeleteFramebuffers(1, &msaaSceneFbo_); msaaSceneFbo_ = 0; }
    if (msaaPrepassFbo_ != 0)     { glDeleteFramebuffers(1, &msaaPrepassFbo_); msaaPrepassFbo_ = 0; }
    if (msaaColorTex_ != 0)       { glDeleteTextures(1, &msaaColorTex_); msaaColorTex_ = 0; }
    if (msaaNormalTex_ != 0)      { glDeleteTextures(1, &msaaNormalTex_); msaaNormalTex_ = 0; }
    if (msaaDepthStencilTex_ != 0){ glDeleteTextures(1, &msaaDepthStencilTex_); msaaDepthStencilTex_ = 0; }
    msaaWidth_ = 0;
    msaaHeight_ = 0;
    activeMsaaSamples_ = 1;
}

void RenderContext::bindSceneRenderTarget()
{
    if (activeMsaaSamples_ > 1 && msaaSceneFbo_ != 0)
    {
        glEnable(GL_MULTISAMPLE);
        glBindFramebuffer(GL_FRAMEBUFFER, msaaSceneFbo_);
        glViewport(0, 0, static_cast<GLsizei>(msaaWidth_), static_cast<GLsizei>(msaaHeight_));
        return;
    }
    glDisable(GL_MULTISAMPLE);
    sceneFramebuffer_.bind();
}

void RenderContext::resolvePrepassIfMsaa()
{
    if (activeMsaaSamples_ <= 1 || msaaPrepassFbo_ == 0 || prepassFbo_ == 0)
        return;

    if (!ensureMsaaResolveResources())
    {
        const auto w = static_cast<GLint>(msaaWidth_);
        const auto h = static_cast<GLint>(msaaHeight_);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaPrepassFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prepassFbo_);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }

    glDisable(GL_MULTISAMPLE);
    glBindFramebuffer(GL_FRAMEBUFFER, prepassFbo_);
    glViewport(0, 0, static_cast<GLsizei>(prepassWidth_), static_cast<GLsizei>(prepassHeight_));

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);

    msaaPrepassResolveShader_.use();
    msaaPrepassResolveShader_.setInt("uSampleCount", static_cast<int>(activeMsaaSamples_));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaNormalTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaDepthStencilTex_);

    glBindVertexArray(msaaResolveVAO_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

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
    if (sceneColorResolved_ || activeMsaaSamples_ <= 1 || msaaSceneFbo_ == 0)
        return;

    const auto w = static_cast<GLint>(msaaWidth_);
    const auto h = static_cast<GLint>(msaaHeight_);

    if (ensureMsaaResolveResources())
    {
        glDisable(GL_MULTISAMPLE);
        sceneFramebuffer_.bind();

        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glDisable(GL_STENCIL_TEST);

        msaaResolveShader_.use();
        msaaResolveShader_.setInt("uSampleCount", static_cast<int>(activeMsaaSamples_));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, msaaColorTex_);

        glBindVertexArray(msaaResolveVAO_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);

        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);

        // Blit depth/stencil for EditorScenePass (grid, preview, outlines)
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaSceneFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sceneFramebuffer_.getFbo());
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    else
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaSceneFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sceneFramebuffer_.getFbo());
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_MULTISAMPLE);
    }

    sceneColorResolved_ = true;
}

bool RenderContext::ensureSceneColorHistory(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }
    if (ssrHistoryColorTex_ != 0 && ssrHistoryWidth_ == width && ssrHistoryHeight_ == height)
    {
        return true;
    }

    destroySceneColorHistory();

    unsigned int mipCount = 1;
    unsigned int maxDim = std::max(width, height);
    while (maxDim > 1u && mipCount < 6u)
    {
        maxDim >>= 1u;
        ++mipCount;
    }

    glGenTextures(1, &ssrHistoryColorTex_);
    if (ssrHistoryColorTex_ == 0)
    {
        return false;
    }
    glBindTexture(GL_TEXTURE_2D, ssrHistoryColorTex_);
    glTexStorage2D(GL_TEXTURE_2D,
                   static_cast<GLsizei>(mipCount),
                   GL_RGBA16F,
                   static_cast<GLsizei>(width),
                   static_cast<GLsizei>(height));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    ssrHistoryWidth_ = width;
    ssrHistoryHeight_ = height;
    ssrHistoryMipCount_ = mipCount;
    ssrHistoryValid_ = false;
    return true;
}

void RenderContext::destroySceneColorHistory()
{
    if (ssrHistoryColorTex_ != 0)
    {
        glDeleteTextures(1, &ssrHistoryColorTex_);
        ssrHistoryColorTex_ = 0;
    }
    ssrHistoryWidth_ = 0;
    ssrHistoryHeight_ = 0;
    ssrHistoryMipCount_ = 0;
    ssrHistoryValid_ = false;
}

void RenderContext::captureSceneColorHistory(const RenderScene &scene, const RenderView &view)
{
    const bool ssrActive = (config_.rendering.ssrQuality != Project::EffectQuality::Off) &&
                           scene.environment.ssrEnabled;
    if (!ssrActive || view.width < 2 || view.height < 2)
    {
        ssrHistoryValid_ = false;
        return;
    }

    const GLuint srcTex = sceneFramebuffer_.getColorTexture();
    if (srcTex == 0 || !ensureSceneColorHistory(view.width, view.height))
    {
        ssrHistoryValid_ = false;
        return;
    }

    glCopyImageSubData(srcTex,
                       GL_TEXTURE_2D,
                       0,
                       0,
                       0,
                       0,
                       ssrHistoryColorTex_,
                       GL_TEXTURE_2D,
                       0,
                       0,
                       0,
                       0,
                       static_cast<GLsizei>(view.width),
                       static_cast<GLsizei>(view.height),
                       1);
    glBindTexture(GL_TEXTURE_2D, ssrHistoryColorTex_);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);

    prevViewProjection_ = view.viewProjection;
    ssrHistoryValid_ = true;
}

void RenderContext::shutdown()
{
    clearMaterialTextureCache();
    materialTextureCacheDirty_ = false;
    skybox_.destroy();
    lastRequestedSkyKey_.clear();
    defaultSkyHdrPath_.clear();
    msaaResolveShader_.destroy();
    msaaPrepassResolveShader_.destroy();
    if (msaaResolveVAO_ != 0)
    {
        glDeleteVertexArrays(1, &msaaResolveVAO_);
        msaaResolveVAO_ = 0;
    }
    destroyPrepassTarget();
    destroyMsaaTargets();
    sceneFramebuffer_.destroy();
    outputFramebuffer_.destroy();
    shadowMap_.destroy();
    pointShadowMap_.destroy();
    spotShadowMap_.destroy();

    if (sceneUBO_ != 0)
    {
        glDeleteBuffers(1, &sceneUBO_);
        sceneUBO_ = 0;
    }
    if (defaultDataTexture_ != 0)
    {
        glDeleteTextures(1, &defaultDataTexture_);
        defaultDataTexture_ = 0;
    }
    activeAOTexture_ = 0;
    activeBloomTexture_ = 0;
    if (defaultNormalTexture_ != 0)
    {
        glDeleteTextures(1, &defaultNormalTexture_);
        defaultNormalTexture_ = 0;
    }
    destroySceneColorHistory();
    if (defaultTransparentBlackTexture_ != 0)
    {
        glDeleteTextures(1, &defaultTransparentBlackTexture_);
        defaultTransparentBlackTexture_ = 0;
    }
    activeSsrTexture_ = 0;
    if (brdfLUTTexture_ != 0)
    {
        glDeleteTextures(1, &brdfLUTTexture_);
        brdfLUTTexture_ = 0;
    }
    if (ltcMatTexture_ != 0)
    {
        glDeleteTextures(1, &ltcMatTexture_);
        ltcMatTexture_ = 0;
    }
    if (ltcMagTexture_ != 0)
    {
        glDeleteTextures(1, &ltcMagTexture_);
        ltcMagTexture_ = 0;
    }
    if (pointLightsSSBO_ != 0)
    {
        glDeleteBuffers(1, &pointLightsSSBO_);
        pointLightsSSBO_ = 0;
    }
    if (spotLightsSSBO_ != 0)
    {
        glDeleteBuffers(1, &spotLightsSSBO_);
        spotLightsSSBO_ = 0;
    }
    if (tilePointLightsSSBO_ != 0)
    {
        glDeleteBuffers(1, &tilePointLightsSSBO_);
        tilePointLightsSSBO_ = 0;
    }
    if (tileSpotLightsSSBO_ != 0)
    {
        glDeleteBuffers(1, &tileSpotLightsSSBO_);
        tileSpotLightsSSBO_ = 0;
    }
    if (areaLightsSSBO_ != 0)
    {
        glDeleteBuffers(1, &areaLightsSSBO_);
        areaLightsSSBO_ = 0;
    }
    if (tileAreaLightsSSBO_ != 0)
    {
        glDeleteBuffers(1, &tileAreaLightsSSBO_);
        tileAreaLightsSSBO_ = 0;
    }

    pointLightStorage_.clear();
    pointLightBufferCapacity_ = 0;
    maxPointLightCount_ = 0;
    activePointLightCount_ = 0;
    activePointShadowCount_ = 0;
    pointShadowLightIndices_.clear();

    spotLightStorage_.clear();
    spotLightBufferCapacity_ = 0;
    maxSpotLightCount_ = 0;
    activeSpotLightCount_ = 0;
    activeSpotShadowCount_ = 0;
    spotShadowLightIndices_.clear();

    areaLightStorage_.clear();
    areaLightBufferCapacity_ = 0;
    maxAreaLightCount_ = 0;
    activeAreaLightCount_ = 0;
    areaLightLimitWarningLogged_ = false;

    tileCountX_ = 0;
    tileCountY_ = 0;
    tileBufferCapacity_ = 0;
    tileCullingCompleted_ = false;

    pointLightLimitWarningLogged_ = false;
    spotLightLimitWarningLogged_ = false;
    pointShadowLimitWarningLogged_ = false;
    spotShadowLimitWarningLogged_ = false;
    initialized_ = false;

    sceneUniformsUploaded_ = false;
    uploadedTiledCullingState_ = false;
    resetMaterialBindCache();
}
} // namespace Cthulhu::Rendering