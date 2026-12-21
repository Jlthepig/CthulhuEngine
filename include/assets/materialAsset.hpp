#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include <glm.hpp>

#include "material.hpp"

namespace Cthulhu::Assets
{

inline constexpr uint32_t MATERIAL_ASSET_FORMAT_VERSION = 1;

struct MaterialAsset
{
    glm::vec4 baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    float metallicFactor{0.0f};
    float roughnessFactor{0.5f};
    float aoStrength{1.0f};
    glm::vec3 emissiveColor{0.0f, 0.0f, 0.0f};
    float emissiveIntensity{0.0f};
    glm::vec2 uvTiling{1.0f, 1.0f};

    Rendering::AlphaMode alphaMode{Rendering::AlphaMode::Opaque};
    float alphaCutoff{0.5f};
    bool doubleSided{false};

    std::string albedoTexture{};
    std::string normalTexture{};
    std::string ormTexture{};
    std::string aoTexture{};
    std::string roughnessTexture{};
    std::string metallicTexture{};
    std::string emissiveTexture{};

    friend bool operator==(const MaterialAsset &, const MaterialAsset &) = default;
};

[[nodiscard]] bool isValidMaterialAsset(const MaterialAsset &material) noexcept;
[[nodiscard]] std::optional<MaterialAsset> loadMaterialAssetFile(const std::filesystem::path &filePath);
[[nodiscard]] bool saveMaterialAssetFile(const std::filesystem::path &filePath, const MaterialAsset &material);

} // namespace Cthulhu::Assets