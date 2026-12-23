#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <glm.hpp>

#include "material.hpp"

namespace Cthulhu::Assets
{

inline constexpr uint32_t MATERIAL_ASSET_FORMAT_VERSION = 1;

enum class MaterialNodeKind : uint8_t
{
    Output = 0,
    TextureSample = 1,
    Scalar = 2,
    Color = 3,
    Vec2 = 4,
    NormalStrength = 5,
    Multiply = 6,
    Reroute = 7
};

struct MaterialGraphNode
{
    uint32_t id = 0;
    MaterialNodeKind kind = MaterialNodeKind::Scalar;
    std::string name{};
    glm::vec2 position{0.0f, 0.0f};
    float scalarValue = 0.5f;
    glm::vec4 colorValue{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec2 vec2Value{1.0f, 1.0f};
    std::string texturePath{};

    friend bool operator==(const MaterialGraphNode &, const MaterialGraphNode &) = default;
};

struct MaterialGraphLink
{
    uint32_t fromNode = 0;
    uint32_t fromPin = 0;
    uint32_t toNode = 0;
    uint32_t toPin = 0;

    friend bool operator==(const MaterialGraphLink &, const MaterialGraphLink &) = default;
};

struct MaterialGraphData
{
    std::vector<MaterialGraphNode> nodes{};
    std::vector<MaterialGraphLink> links{};

    [[nodiscard]] bool empty() const noexcept
    {
        return nodes.empty();
    }

    friend bool operator==(const MaterialGraphData &, const MaterialGraphData &) = default;
};

struct MaterialAsset
{
    glm::vec4 baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    float metallicFactor{0.0f};
    float roughnessFactor{0.5f};
    float aoStrength{1.0f};
    float normalStrength{1.0f};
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

    MaterialGraphData graph{};

    friend bool operator==(const MaterialAsset &, const MaterialAsset &) = default;
};

[[nodiscard]] bool isValidMaterialAsset(const MaterialAsset &material) noexcept;
[[nodiscard]] std::optional<MaterialAsset> loadMaterialAssetFile(const std::filesystem::path &filePath);
[[nodiscard]] bool saveMaterialAssetFile(const std::filesystem::path &filePath, const MaterialAsset &material);

[[nodiscard]] MaterialGraphData buildDefaultMaterialGraph(const MaterialAsset &material);
void compileMaterialGraph(MaterialAsset &material);

} // namespace Cthulhu::Assets