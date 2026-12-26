#pragma once

#include <cstdint>

#include <glm.hpp>

#define a4 alignas(4)
#define a16 alignas(16)

namespace Cthulhu::Rendering
{
inline constexpr uint32_t KRAKEN_TILE_SIZE = 16;
inline constexpr uint32_t KRAKEN_MAX_LIGHTS_PER_TILE = 128;
inline constexpr std::size_t KRAKEN_MAX_POINT_SHADOWS = 8;
inline constexpr std::size_t KRAKEN_MAX_SPOT_SHADOWS = 8;

struct alignas(16) PointLightGPU
{
    glm::vec4 position;       // xyz = world pos, w = bounding radius
    glm::vec4 colorIntensity; // rgb = color, w = intensity
    glm::vec4 attenuation;    // constant, linear, quadratic, unused
};

static_assert(sizeof(PointLightGPU) == 48, "PointLightGPU must match the std430 shader layout");

struct alignas(16) SpotLightGPU
{
    glm::vec4 positionRange;     // xyz = world pos, w = range
    glm::vec4 directionInnerCos; // xyz = normalized direction, w = cos(innerCone)
    glm::vec4 colorIntensity;    // rgb = color, w = intensity
    glm::vec4 outerCosShadowPad; // x = cos(outerCone), y = shadowIndex, z = unused, w = unused
};

static_assert(sizeof(SpotLightGPU) == 64, "SpotLightGPU must match the std430 shader layout");

struct alignas(16) AreaLightGPU
{
    glm::vec4 positionRange;  // xyz = world center, w = bounding sphere radius
    glm::vec4 rightHalfWidth; // xyz = normalized right axis, w = halfWidth
    glm::vec4 upHalfHeight;   // xyz = normalized up axis, w = halfHeight
    glm::vec4 colorIntensity; // rgb = color, w = intensity
    glm::vec4 flags;          // x = twoSided (0.0 or 1.0), yzw = reserved
};

static_assert(sizeof(AreaLightGPU) == 80, "AreaLightGPU must match the std430 shader layout");

struct TileLightListGPU
{
    uint32_t count;
    uint32_t indices[KRAKEN_MAX_LIGHTS_PER_TILE];
};

static_assert(sizeof(TileLightListGPU) == (1 + KRAKEN_MAX_LIGHTS_PER_TILE) * sizeof(uint32_t),
              "TileLightListGPU must match the std430 shader layout");

struct SceneUniforms
{
    // camera
    a16 glm::mat4 view;
    a16 glm::mat4 projection;
    a16 glm::vec3 viewPos;

    // Sun and Fog
    a16 glm::vec3 lightDir;
    a4 float lightIntensity;
    a4 float fogDensity;
    a4 float fogHeightFalloff;
    a4 int32_t pointLightCount;

    a16 glm::vec3 lightColor;
    a16 glm::vec3 fogColor;
    a4 int32_t pointShadowCount;
    a4 float pointShadowfarPlane;
    a4 int32_t spotLightCount;
    a4 int32_t tileCountX;
    a4 int32_t tileCountY;
    a4 int32_t tiledCullingEnabled;
    a4 int32_t screenWidth;
    a4 int32_t screenHeight;
    a4 int32_t areaLightCount;

    // SceneEnvironment Ambient & Sky
    a16 glm::vec4 ambientColorEnergy; // rgb = ambientColor, w = ambientEnergy
    a16 glm::vec4 envSkyParams;       // x = skyRotationRad, y = ambientSkyMix, z = ambientSource, w = backgroundEnergy

    // Cascaded Shadow Maps
    a16 glm::mat4 cascadeMatrices[4];
    a16 glm::vec4 cascadeSplits;     // view-space far distance of cascades 0..3
    a16 glm::vec4 cascadeTexelSizes; // world-space texel size of cascades 0..3
    a16 glm::vec4 shadowParams;      // x = cascadeCount, y = dirCastShadows (0/1), z = shadowFar, w = spotShadowCount
    a16 glm::mat4 spotShadowMatrices[KRAKEN_MAX_SPOT_SHADOWS];

    // Extended Scene Fog
    a16 glm::vec4 fogParams; // x = fogStart, y = fogHeight, z = fogSunScatter, w = fogSkyAffect
};

static_assert(sizeof(SceneUniforms) == 1104, "SceneUniforms must match the std140 shader layout");

#undef a4
#undef a16
} // namespace Cthulhu::Rendering