#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>

#include "lightBuffers.hpp"
#include "shadowSystem.hpp"
#include "pathEncoding.hpp"
#include "log_utils.hpp"


using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
namespace
{
void uploadSsbo(GLuint ssbo,
                GLuint binding,
                std::size_t activeCount,
                std::size_t &capacity,
                std::size_t maxCount,
                std::size_t elemSize,
                const void *data)
{
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
    if (activeCount > capacity)
    {
        const std::size_t doubled = capacity == 0 ? 1 : capacity * 2;
        capacity = std::min(maxCount, std::max(activeCount, doubled));
        glBufferData(GL_SHADER_STORAGE_BUFFER,
                     static_cast<GLsizeiptr>(capacity * elemSize),
                     nullptr,
                     GL_DYNAMIC_DRAW);
    }
    if (activeCount > 0)
    {
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, static_cast<GLsizeiptr>(activeCount * elemSize), data);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, ssbo);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}
} // namespace

bool LightBuffers::init(unsigned int width,
                        unsigned int height,
                        const std::filesystem::path &engineResourceRoot)
{
    loadLtcLuts(engineResourceRoot);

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
        glBufferData(GL_SHADER_STORAGE_BUFFER,
                     static_cast<GLsizeiptr>(sizeof(PointLightGPU)),
                     nullptr,
                     GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, pointLightsSSBO_);

    glGenBuffers(1, &spotLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, spotLightsSSBO_);
    if (maxSpotLightCount_ > 0)
    {
        spotLightBufferCapacity_ = 1;
        glBufferData(GL_SHADER_STORAGE_BUFFER,
                     static_cast<GLsizeiptr>(sizeof(SpotLightGPU)),
                     nullptr,
                     GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, spotLightsSSBO_);

    glGenBuffers(1, &areaLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, areaLightsSSBO_);
    if (maxAreaLightCount_ > 0)
    {
        areaLightBufferCapacity_ = 1;
        glBufferData(GL_SHADER_STORAGE_BUFFER,
                     static_cast<GLsizeiptr>(sizeof(AreaLightGPU)),
                     nullptr,
                     GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, areaLightsSSBO_);

    glGenBuffers(1, &tilePointLightsSSBO_);
    glGenBuffers(1, &tileSpotLightsSSBO_);
    glGenBuffers(1, &tileAreaLightsSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    if (!ensureTileBuffers(width, height))
    {
        Log::Print("FAILED TO CREATE TILE LIGHT BUFFERS", "LightBuffers", LogType::LOG_ERROR);
        shutdown();
        return false;
    }

    return true;
}

void LightBuffers::loadLtcLuts(const std::filesystem::path &engineResourceRoot)
{
    constexpr int lutSize = 64;
    constexpr std::size_t floatCount = static_cast<std::size_t>(lutSize) * lutSize * 4;
    constexpr std::size_t expectedBytes = floatCount * sizeof(float);

    const auto createLutTexture = [&](const std::filesystem::path &relativePath, const glm::vec4 &fallbackValue) {
        std::vector<float> data(floatCount);
        const std::filesystem::path fullPath = (engineResourceRoot / relativePath).lexically_normal();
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
                       "LightBuffers",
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

bool LightBuffers::ensureTileBuffers(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0 || tilePointLightsSSBO_ == 0 || tileSpotLightsSSBO_ == 0 ||
        tileAreaLightsSSBO_ == 0)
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

void LightBuffers::uploadSceneLights(const RenderScene &scene,
                                     ShadowSystem &shadowSystem)
{
    activePointLightCount_ = uploadPointLights(scene.pointLights, shadowSystem);
    activeSpotLightCount_ = uploadSpotLights(scene.spotLights, shadowSystem);
    activeAreaLightCount_ = uploadAreaLights(scene.areaLights);
}

std::size_t LightBuffers::uploadPointLights(std::span<const PointLight> pointLights,
                                            ShadowSystem &shadows)
{
    const std::size_t activeCount =
        std::min(pointLights.size(),
                 std::min(maxPointLightCount_, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    if (pointLights.size() > activeCount && !pointLightLimitWarningLogged_)
    {
        Log::Print("POINT LIGHT COUNT EXCEEDED GPU STORAGE CAPACITY; EXTRA LIGHTS ARE IGNORED",
                   "LightBuffers",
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
    activePointShadowCount_ = shadows.ensurePointCapacity(cappedPointShadows);
    if (requestedPointShadows > activePointShadowCount_ && !pointShadowLimitWarningLogged_)
    {
        Log::Print("POINT SHADOW ARRAY CAPACITY EXCEEDED; REMAINING POINT LIGHTS WILL BE UNSHADOWED",
                   "LightBuffers",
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

    uploadSsbo(pointLightsSSBO_,
               1,
               activeCount,
               pointLightBufferCapacity_,
               maxPointLightCount_,
               sizeof(PointLightGPU),
               pointLightStorage_.data());
    return activeCount;
}

std::size_t LightBuffers::uploadSpotLights(std::span<const SpotLight> spotLights,
                                           ShadowSystem &shadows)
{
    const std::size_t activeCount =
        std::min(spotLights.size(),
                 std::min(maxSpotLightCount_, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    if (spotLights.size() > activeCount && !spotLightLimitWarningLogged_)
    {
        Log::Print("SPOT LIGHT COUNT EXCEEDED GPU STORAGE CAPACITY; EXTRA LIGHTS ARE IGNORED",
                   "LightBuffers",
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
    activeSpotShadowCount_ = shadows.ensureSpotCapacity(cappedSpotShadows);
    if (requestedSpotShadows > activeSpotShadowCount_ && !spotShadowLimitWarningLogged_)
    {
        Log::Print("SPOT SHADOW ARRAY CAPACITY EXCEEDED; REMAINING SPOT LIGHTS WILL BE UNSHADOWED",
                   "LightBuffers",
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

    uploadSsbo(spotLightsSSBO_,
               2,
               activeCount,
               spotLightBufferCapacity_,
               maxSpotLightCount_,
               sizeof(SpotLightGPU),
               spotLightStorage_.data());
    return activeCount;
}

std::size_t LightBuffers::uploadAreaLights(std::span<const AreaLight> areaLights)
{
    const std::size_t activeCount =
        std::min(areaLights.size(),
                 std::min(maxAreaLightCount_, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    if (areaLights.size() > activeCount && !areaLightLimitWarningLogged_)
    {
        Log::Print("AREA LIGHT COUNT EXCEEDED GPU STORAGE CAPACITY; EXTRA LIGHTS ARE IGNORED",
                   "LightBuffers",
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
            const glm::vec3 fallback =
                std::abs(rAxis.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
            uAxis = glm::normalize(glm::cross(fallback, rAxis));
        }

        areaLightStorage_[i].positionRange = glm::vec4(light.position, effectiveRange);
        areaLightStorage_[i].rightHalfWidth = glm::vec4(rAxis, halfW);
        areaLightStorage_[i].upHalfHeight = glm::vec4(uAxis, halfH);
        areaLightStorage_[i].colorIntensity = glm::vec4(light.color, std::max(light.intensity, 0.0f));
        areaLightStorage_[i].flags = glm::vec4(light.twoSided ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
    }

    uploadSsbo(areaLightsSSBO_,
               5,
               activeCount,
               areaLightBufferCapacity_,
               maxAreaLightCount_,
               sizeof(AreaLightGPU),
               areaLightStorage_.data());
    return activeCount;
}

void LightBuffers::shutdown()
{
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

    tileCountX_ = 0;
    tileCountY_ = 0;
    tileBufferCapacity_ = 0;

    pointLightLimitWarningLogged_ = false;
    spotLightLimitWarningLogged_ = false;
    areaLightLimitWarningLogged_ = false;
    pointShadowLimitWarningLogged_ = false;
    spotShadowLimitWarningLogged_ = false;
}
} // namespace Cthulhu::Rendering
