#pragma once

#include <cstdint>

#include <glm.hpp>
#include <string>

namespace Cthulhu::Rendering
{
enum class AlphaMode : uint8_t
{
    Opaque = 0,
    Mask = 1,
    Blend = 2
};
struct Material
{
    std::string name{};

    int baseColorTextureIndex = -1;
    glm::vec4 baseColorFactor = glm::vec4(1.0f);

    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;
    float emissiveFactor = 1.0f;
    float aoStrength = 1.0f;
    int metallicRoughnessTextureIndex = -1;
    int normalTextureIndex = -1;

    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
};
} // namespace Cthulhu::Rendering
