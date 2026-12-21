#pragma once

#include <optional>
#include <string>

#include "materialAsset.hpp"
#include "model.hpp"

namespace Cthulhu::Rendering
{

struct ExtractedGltfImage
{
    std::string suffix{};
    std::string extension{};
    std::vector<std::byte> bytes{};
};

struct ExtractedGltfMaterial
{
    std::string name{};
    Assets::MaterialAsset material{};
    int albedoImage = -1;
    int normalImage = -1;
    int ormImage = -1;
    int aoImage = -1;
    int emissiveImage = -1;
};

struct ExtractedGltfMaterials
{
    std::vector<ExtractedGltfImage> images{};
    std::vector<ExtractedGltfMaterial> materials{};
};
class ModelLoader
{
  public:
    static std::optional<Model> loadGltf(const std::string &path);
    static std::optional<ExtractedGltfMaterials> extractGltfMaterials(const std::string &path);
};
} // namespace Cthulhu::Rendering
