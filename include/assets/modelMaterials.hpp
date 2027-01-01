#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace Cthulhu::Project
{
class Project;
}

namespace Cthulhu::Assets
{
class AssetManager;

[[nodiscard]] std::string modelMaterialSidecarPath(std::string_view modelResourcePath, std::string_view modelStem,
                                                   std::string_view materialName);

[[nodiscard]] std::size_t extractGltfMaterials(AssetManager &assets, const Project::Project &project,
                                               const std::filesystem::path &modelFile,
                                               std::string_view modelResourcePath);
} // namespace Cthulhu::Assets
