#include <cctype>
#include <fstream>
#include <optional>
#include <vector>

#include "assetManager.hpp"
#include "modelLoader.hpp"
#include "modelMaterials.hpp"
#include "pathEncoding.hpp"
#include "project.hpp"

namespace Cthulhu::Assets
{
namespace
{

std::string sanitizeName(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (char c : raw)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
            c == '>' || c == '|')
        {
            out.push_back('_');
        }
        else
        {
            out.push_back(c);
        }
    }
    while (!out.empty() && (std::isspace(static_cast<unsigned char>(out.front())) || out.front() == '.'))
        out.erase(out.begin());
    while (!out.empty() && (std::isspace(static_cast<unsigned char>(out.back())) || out.back() == '.'))
        out.pop_back();
    return out;
}

std::string resourceFolder(std::string_view resourcePath)
{
    const std::size_t slash = resourcePath.find_last_of('/');
    return (slash == std::string_view::npos) ? "res://" : std::string(resourcePath.substr(0, slash + 1));
}

std::string materialStem(std::string_view modelStem, std::string_view materialName, std::size_t index,
                         std::size_t count)
{
    const std::string cleanName = sanitizeName(materialName);
    if (!cleanName.empty())
    {
        return (cleanName == modelStem) ? std::string(modelStem) : (std::string(modelStem) + "_" + cleanName);
    }
    return count == 1 ? (std::string(modelStem) + "_Material")
                      : (std::string(modelStem) + "_Material_" + std::to_string(index + 1));
}

} // namespace

std::string modelMaterialSidecarPath(std::string_view modelResourcePath, std::string_view modelStem,
                                     std::string_view materialName)
{
    return resourceFolder(modelResourcePath) + materialStem(modelStem, materialName, 0, 1) + ".material";
}

std::size_t extractGltfMaterials(AssetManager &assets, const Project::Project &project,
                                 const std::filesystem::path &modelFile, std::string_view modelResourcePath)
{
    auto &registry = assets.getRegistry();
    if (!registry.isUsable())
        return 0;

    auto extracted = Rendering::ModelLoader::extractGltfMaterials(Utils::pathToUtf8(modelFile));
    if (!extracted || extracted->materials.empty())
        return 0;

    const std::string folder = resourceFolder(modelResourcePath);
    const std::string modelStem = Utils::pathToUtf8(modelFile.stem());

    const auto uniqueResourcePath = [&](const std::string &baseStem, std::string_view ext) -> std::optional<std::string> {
        constexpr std::size_t maxAttempts = 10000;
        for (std::size_t suffix = 1; suffix <= maxAttempts; ++suffix)
        {
            const std::string stem = suffix == 1 ? baseStem : (baseStem + "_" + std::to_string(suffix));
            const std::string candidate = folder + stem + std::string(ext);
            const auto resolved = project.resolveResourcePath(candidate);
            std::error_code ec;
            if (resolved && !registry.findByPath(candidate) && !std::filesystem::exists(*resolved, ec))
                return candidate;
        }
        return std::nullopt;
    };

    // 1. Write & register any embedded PNG/JPG textures referenced by the GLB materials.
    std::vector<std::string> imageResourcePaths(extracted->images.size());
    for (std::size_t i = 0; i < extracted->images.size(); ++i)
    {
        const auto &img = extracted->images[i];
        const std::string cleanSuffix = sanitizeName(img.suffix);
        const std::string baseStem =
            modelStem + "_" + (cleanSuffix.empty() ? ("tex" + std::to_string(i + 1)) : cleanSuffix);
        const auto texResource = uniqueResourcePath(baseStem, img.extension);
        if (!texResource)
            continue;
        const auto texFile = project.resolveResourcePath(*texResource);
        if (!texFile)
            continue;

        std::error_code ec;
        std::filesystem::create_directories(texFile->parent_path(), ec);
        std::ofstream out(*texFile, std::ios::binary | std::ios::trunc);
        if (!out.is_open())
            continue;

        out.write(reinterpret_cast<const char *>(img.bytes.data()), static_cast<std::streamsize>(img.bytes.size()));
        out.flush();
        if (!out.good())
        {
            out.close();
            std::filesystem::remove(*texFile, ec);
            continue;
        }
        out.close();

        if (registry.registerFile(*texResource))
        {
            imageResourcePaths[i] = *texResource;
        }
        else
        {
            std::filesystem::remove(*texFile, ec);
        }
    }

    // 2. Write & register each extracted .material asset in the same folder.
    std::size_t createdCount = 0;
    for (std::size_t i = 0; i < extracted->materials.size(); ++i)
    {
        auto &item = extracted->materials[i];
        auto &mat = item.material;

        const auto imagePath = [&](int idx) -> std::string {
            return (idx >= 0 && static_cast<std::size_t>(idx) < imageResourcePaths.size())
                       ? imageResourcePaths[static_cast<std::size_t>(idx)]
                       : std::string{};
        };

        mat.albedoTexture = imagePath(item.albedoImage);
        mat.normalTexture = imagePath(item.normalImage);
        mat.ormTexture = imagePath(item.ormImage);
        mat.aoTexture = imagePath(item.aoImage);
        mat.emissiveTexture = imagePath(item.emissiveImage);

        const std::string baseStem = materialStem(modelStem, item.name, i, extracted->materials.size());
        const auto matResource = uniqueResourcePath(baseStem, ".material");
        if (matResource && assets.createMaterialAsset(*matResource, mat))
            ++createdCount;
    }

    return createdCount;
}

} // namespace Cthulhu::Assets
