#include <algorithm>
#include <cmath>

#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include "pathEncoding.hpp"
#include "spotShadowMap.hpp"

namespace Cthulhu::Rendering
{
void SpotLightShadowMap::init(unsigned int resolution, const std::filesystem::path &engineResourceRoot)
{
    shadowResolution = std::clamp(resolution, 256u, 4096u);

    glGenFramebuffers(1, &depthMapFBO);
    allocateTextureArray(1);

    depthShader.load(Utils::pathToUtf8(engineResourceRoot / "shaders/depth.vertex"),
                     Utils::pathToUtf8(engineResourceRoot / "shaders/depth.fragment"));
    initialized = true;
}

void SpotLightShadowMap::allocateTextureArray(std::size_t layerCount)
{
    const std::size_t targetLayers = std::clamp<std::size_t>(layerCount, 1, KRAKEN_MAX_SPOT_SHADOWS);
    if (depthMapArray != 0)
    {
        glDeleteTextures(1, &depthMapArray);
        depthMapArray = 0;
    }

    glGenTextures(1, &depthMapArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depthMapArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,
                 0,
                 GL_DEPTH_COMPONENT32F,
                 static_cast<GLsizei>(shadowResolution),
                 static_cast<GLsizei>(shadowResolution),
                 static_cast<GLsizei>(targetLayers),
                 0,
                 GL_DEPTH_COMPONENT,
                 GL_FLOAT,
                 nullptr);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borderColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthMapArray, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    allocatedSpotCount = targetLayers;
}

void SpotLightShadowMap::configure(unsigned int resolution)
{
    const unsigned int clamped = std::clamp(resolution, 256u, 4096u);
    if (clamped == shadowResolution)
    {
        return;
    }

    shadowResolution = clamped;
    if (initialized)
    {
        allocateTextureArray(std::max<std::size_t>(allocatedSpotCount, 1));
    }
}

std::size_t SpotLightShadowMap::ensureCapacity(std::size_t requestedSpotCount)
{
    const std::size_t target = std::min<std::size_t>(requestedSpotCount, KRAKEN_MAX_SPOT_SHADOWS);
    if (!initialized || target == 0)
    {
        return target;
    }

    if (target > allocatedSpotCount)
    {
        allocateTextureArray(target);
    }
    return std::min(target, allocatedSpotCount);
}

void SpotLightShadowMap::updateLightMatrix(std::size_t slot, const SpotLight &light)
{
    if (slot >= KRAKEN_MAX_SPOT_SHADOWS)
    {
        return;
    }

    const float dirLen = glm::length(light.direction);
    const glm::vec3 dir = dirLen > 1e-4f ? (light.direction / dirLen) : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 up = std::abs(dir.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

    const float innerDeg = std::clamp(light.innerConeDegrees, 0.5f, 89.0f);
    const float outerDeg = std::clamp(std::max(light.outerConeDegrees, innerDeg + 0.5f), 1.0f, 85.0f);
    const float fovRad = glm::radians(std::clamp(outerDeg * 2.0f, 4.0f, 170.0f));
    const float farPlane = std::max(light.range, 0.5f);

    const glm::mat4 lightView = glm::lookAt(light.position, light.position + dir, up);
    const glm::mat4 lightProj = glm::perspective(fovRad, 1.0f, 0.1f, farPlane);
    lightMatrices[slot] = lightProj * lightView;
}

void SpotLightShadowMap::beginPass(std::size_t slot)
{
    if (!initialized || slot >= allocatedSpotCount)
    {
        return;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthMapArray, 0, static_cast<GLint>(slot));
    glViewport(0, 0, static_cast<GLsizei>(shadowResolution), static_cast<GLsizei>(shadowResolution));

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 3.0f);

    depthShader.use();
    depthShader.setMat4("lightSpaceMatrix", lightMatrices[slot]);
}

void SpotLightShadowMap::endPass()
{
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void SpotLightShadowMap::destroy()
{
    depthShader.destroy();
    if (depthMapFBO != 0)
    {
        glDeleteFramebuffers(1, &depthMapFBO);
        depthMapFBO = 0;
    }
    if (depthMapArray != 0)
    {
        glDeleteTextures(1, &depthMapArray);
        depthMapArray = 0;
    }
    allocatedSpotCount = 0;
    initialized = false;
}
} // namespace Cthulhu::Rendering