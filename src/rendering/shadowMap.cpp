#include <algorithm>
#include <array>
#include <cmath>

#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include "pathEncoding.hpp"
#include "renderTypes.hpp"
#include "shadowMap.hpp"

namespace Cthulhu::Rendering
{
void ShadowMap::init(unsigned int resolution, unsigned int cascadeCount, const std::filesystem::path &engineResourceRoot)
{
    shadowResolution = std::clamp(resolution, 256u, 4096u);
    activeCascadeCount = std::clamp(cascadeCount, 1u, MAX_SHADOW_CASCADES);

    glGenFramebuffers(1, &depthMapFBO);
    allocateTextureArray();

    depthShader.load(Utils::pathToUtf8(engineResourceRoot / "shaders/depth.vertex"),
                     Utils::pathToUtf8(engineResourceRoot / "shaders/depth.fragment"));
    initialized = true;
}

void ShadowMap::allocateTextureArray()
{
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
                 static_cast<GLsizei>(activeCascadeCount),
                 0,
                 GL_DEPTH_COMPONENT,
                 GL_FLOAT,
                 nullptr);

    // Hardware PCF comparison for sampler2DArrayShadow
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
}

void ShadowMap::configure(unsigned int resolution, unsigned int cascadeCount)
{
    const unsigned int clampedRes = std::clamp(resolution, 256u, 4096u);
    const unsigned int clampedCascades = std::clamp(cascadeCount, 1u, MAX_SHADOW_CASCADES);
    if (clampedRes == shadowResolution && clampedCascades == activeCascadeCount)
    {
        return;
    }

    shadowResolution = clampedRes;
    activeCascadeCount = clampedCascades;
    if (initialized)
    {
        allocateTextureArray();
    }
}

void ShadowMap::setLightDir(const glm::vec3 &direction)
{
    const float len = glm::length(direction);
    lightDir = len > 1e-4f ? (direction / len) : glm::vec3(-0.2f, -1.0f, -0.3f);
}

void ShadowMap::updateCascades(const RenderView &view, const glm::vec3 &lightDirection)
{
    setLightDir(lightDirection);

    const float nearPlane = std::max(view.nearPlane, 0.05f);
    const float farPlane = std::max(std::min(view.farPlane, 120.0f), nearPlane + 1.0f);
    shadowFarDistance = farPlane;

    const float aspect =
        (view.width > 0 && view.height > 0) ? (static_cast<float>(view.width) / static_cast<float>(view.height)) : 1.0f;
    const float fovRad = glm::radians(std::clamp(view.fovDegrees, 10.0f, 160.0f));

    // Practical Split Scheme (PSSM): 75% logarithmic, 25% uniform
    constexpr float lambda = 0.75f;
    std::array<float, MAX_SHADOW_CASCADES + 1> splitBounds{};
    splitBounds[0] = nearPlane;
    for (unsigned int i = 0; i < activeCascadeCount; ++i)
    {
        const float p = static_cast<float>(i + 1) / static_cast<float>(activeCascadeCount);
        const float logSplit = nearPlane * std::pow(farPlane / nearPlane, p);
        const float uniSplit = nearPlane + (farPlane - nearPlane) * p;
        splitBounds[i + 1] = uniSplit + lambda * (logSplit - uniSplit);
    }

    const glm::vec3 dir = lightDir;
    const glm::vec3 up = std::abs(dir.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat4 lightRot = glm::lookAt(glm::vec3(0.0f), dir, up);
    const glm::mat4 invLightRot = glm::inverse(lightRot);

    cascadeSplits = glm::vec4(farPlane);
    cascadeTexelSizes = glm::vec4(0.01f);

    for (unsigned int i = 0; i < MAX_SHADOW_CASCADES; ++i)
    {
        if (i >= activeCascadeCount)
        {
            cascadeMatrices[i] = cascadeMatrices[activeCascadeCount - 1];
            cascadeSplits[static_cast<glm::length_t>(i)] = farPlane;
            cascadeTexelSizes[static_cast<glm::length_t>(i)] =
                cascadeTexelSizes[static_cast<glm::length_t>(activeCascadeCount - 1)];
            continue;
        }

        const float sliceNear = splitBounds[i];
        const float sliceFar = splitBounds[i + 1];
        cascadeSplits[static_cast<glm::length_t>(i)] = sliceFar;

        const glm::mat4 sliceProj = glm::perspective(fovRad, aspect, sliceNear, sliceFar);
        const glm::mat4 invSliceVP = glm::inverse(sliceProj * view.view);

        std::array<glm::vec3, 8> corners{};
        glm::vec3 center(0.0f);
        std::size_t idx = 0;
        for (int x = 0; x < 2; ++x)
        {
            for (int y = 0; y < 2; ++y)
            {
                for (int z = 0; z < 2; ++z)
                {
                    const glm::vec4 ndc(x ? 1.0f : -1.0f, y ? 1.0f : -1.0f, z ? 1.0f : -1.0f, 1.0f);
                    glm::vec4 world = invSliceVP * ndc;
                    world /= world.w;
                    corners[idx++] = glm::vec3(world);
                    center += glm::vec3(world);
                }
            }
        }
        center /= 8.0f;

        // Rotation-invariant bounding sphere radius prevents texel-size shimmering on camera rotation
        float radius = 0.0f;
        for (const glm::vec3 &c : corners)
        {
            radius = std::max(radius, glm::length(c - center));
        }
        radius = std::max(std::ceil(radius * 16.0f) / 16.0f, 0.5f);

        const float worldUnitsPerTexel = (2.0f * radius) / static_cast<float>(shadowResolution);
        cascadeTexelSizes[static_cast<glm::length_t>(i)] = worldUnitsPerTexel;

        // Snap cascade center to the shadow map texel grid in light space
        glm::vec3 centerLS = glm::vec3(lightRot * glm::vec4(center, 1.0f));
        centerLS.x = std::floor(centerLS.x / worldUnitsPerTexel) * worldUnitsPerTexel;
        centerLS.y = std::floor(centerLS.y / worldUnitsPerTexel) * worldUnitsPerTexel;
        const glm::vec3 snappedCenter = glm::vec3(invLightRot * glm::vec4(centerLS, 1.0f));

        // Pull light origin back so tall casters outside the camera frustum still cast shadows into it
        const float zPullBack = std::max(radius * 4.0f, 50.0f);
        const glm::vec3 eye = snappedCenter - dir * zPullBack;
        const glm::mat4 lightView = glm::lookAt(eye, snappedCenter, up);
        const glm::mat4 lightProj = glm::ortho(-radius, radius, -radius, radius, 0.1f, zPullBack + radius * 2.0f);

        cascadeMatrices[i] = lightProj * lightView;
    }
}

void ShadowMap::beginCascade(unsigned int cascadeIndex)
{
    const unsigned int clampedIndex = std::min(cascadeIndex, activeCascadeCount - 1);

    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glFramebufferTextureLayer(
        GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthMapArray, 0, static_cast<GLint>(clampedIndex));
    glViewport(0, 0, static_cast<GLsizei>(shadowResolution), static_cast<GLsizei>(shadowResolution));

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 3.0f);

    depthShader.use();
    depthShader.setMat4("lightSpaceMatrix", cascadeMatrices[clampedIndex]);
}

void ShadowMap::endPass()
{
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowMap::destroy()
{
    glDeleteFramebuffers(1, &depthMapFBO);
    glDeleteTextures(1, &depthMapArray);
    depthShader.destroy();
    depthMapFBO = 0;
    depthMapArray = 0;
    initialized = false;
}
} // namespace Cthulhu::Rendering