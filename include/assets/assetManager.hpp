#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "assetHandle.hpp"
#include "assetPool.hpp"
#include "assetRegistry.hpp"
#include "assetType.hpp"
#include "materialAsset.hpp"
#include "model.hpp"
#include "weaponDefinition.hpp"

namespace Cthulhu::Project
{
class Project;
}

namespace Cthulhu::Assets
{
[[nodiscard]] std::optional<std::string> normaliseResourcePath(std::string_view resourcePath);

struct AudioClipDeleter
{
    void operator()(Core::AudioClipData *clip) const noexcept;
};

class AssetManager
{
  public:
    AssetManager() = default;
    ~AssetManager();

    AssetManager(const AssetManager &) = delete;
    AssetManager &operator=(const AssetManager &) = delete;

    [[nodiscard]] bool setProject(const Project::Project *activeProject);

    AssetRegistry::ScanResult refreshRegistry();

    [[nodiscard]] std::optional<AssetId> importFile(const std::filesystem::path &sourceFile,
                                                    std::string_view destination);

    [[nodiscard]] bool moveFile(AssetId id, std::string_view destination);

    [[nodiscard]] bool deleteFile(AssetId id);

    [[nodiscard]] bool setAudioImportSettings(AssetId id, const AudioImportSettings &settings);

    [[nodiscard]] std::optional<AssetId> createWeaponDefinition(std::string_view resourcePath, const WeaponDefinition &definition = {});
    [[nodiscard]] bool saveWeaponDefinition(AssetId id, const WeaponDefinition &definition);
    void previewMaterialAsset(AssetId id, const MaterialAsset &material);

    [[nodiscard]] std::optional<AssetId> createMaterialAsset(std::string_view resourcePath, const MaterialAsset &material = {});
    [[nodiscard]] bool saveMaterialAsset(AssetId id, const MaterialAsset &material);
    [[nodiscard]] std::size_t extractModelMaterials(AssetId id);

    [[nodiscard]] AssetRegistry &getRegistry() noexcept
    {
        return registry;
    }

    [[nodiscard]] const AssetRegistry &getRegistry() const noexcept
    {
        return registry;
    }

    [[nodiscard]] const AssetPool<Rendering::Model> &models() const noexcept { return modelPool; }
    [[nodiscard]] const AssetPool<Core::AudioClipData, AudioClipDeleter> &audioClips() const noexcept { return audioClipPool; }
    [[nodiscard]] const AssetPool<WeaponDefinition> &weapons() const noexcept { return weaponPool; }
    [[nodiscard]] const AssetPool<MaterialAsset> &materials() const noexcept { return materialPool; }

    [[nodiscard]] ModelHandle loadModel(std::string_view resourcePath);
    [[nodiscard]] ModelHandle acquireModel(std::string_view resourcePath);
    void releaseModel(ModelHandle handle);
    [[nodiscard]] Rendering::Model *getModel(ModelHandle handle);
    [[nodiscard]] const Rendering::Model *getModel(ModelHandle handle) const;

    [[nodiscard]] AudioClipHandle loadAudioClip(std::string_view resourcePath);
    [[nodiscard]] AudioClipHandle acquireAudioClip(std::string_view resourcePath);
    void releaseAudioClip(AudioClipHandle handle);
    [[nodiscard]] const Core::AudioClipData *getAudioClip(AudioClipHandle handle) const;

    [[nodiscard]] WeaponDefinitionHandle loadWeaponDefinition(std::string_view resourcePath);
    [[nodiscard]] WeaponDefinitionHandle acquireWeaponDefinition(std::string_view resourcePath);
    void releaseWeaponDefinition(WeaponDefinitionHandle handle);
    [[nodiscard]] const WeaponDefinition *getWeaponDefinition(WeaponDefinitionHandle handle) const;

    [[nodiscard]] MaterialAssetHandle loadMaterialAsset(std::string_view resourcePath);
    [[nodiscard]] MaterialAssetHandle acquireMaterialAsset(std::string_view resourcePath);
    void releaseMaterialAsset(MaterialAssetHandle handle);
    [[nodiscard]] const MaterialAsset *getMaterialAsset(MaterialAssetHandle handle) const;

    std::size_t collectUnusedAssets();

    void shutdown();

  private:
    const Project::Project *project = nullptr;

    AssetRegistry registry;
    bool registryLoaded = false;

    AssetPool<Rendering::Model> modelPool;
    AssetPool<Core::AudioClipData, AudioClipDeleter> audioClipPool;
    AssetPool<WeaponDefinition> weaponPool;
    AssetPool<MaterialAsset> materialPool;

    [[nodiscard]] std::optional<std::string> makeAssetKey(std::string_view resourcePath, AssetType expected) const;
};
} // namespace Cthulhu::Assets
