#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "assetHandle.hpp"
#include "assetRegistry.hpp"
#include "assetSlotTable.hpp"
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

    [[nodiscard]] ModelHandle loadModel(std::string_view resourcePath);

    [[nodiscard]] Rendering::Model *getModel(ModelHandle handle);
    [[nodiscard]] const Rendering::Model *getModel(ModelHandle handle) const;

    [[nodiscard]] ModelHandle acquireModel(std::string_view resourcePath);

    [[nodiscard]] AudioClipHandle loadAudioClip(std::string_view resourcePath);
    [[nodiscard]] AudioClipHandle acquireAudioClip(std::string_view resourcePath);
    void releaseAudioClip(AudioClipHandle handle);

    [[nodiscard]] const Core::AudioClipData *getAudioClip(AudioClipHandle handle) const;
    [[nodiscard]] uint32_t getAudioClipRefCount(AudioClipHandle handle) const;
    [[nodiscard]] uint32_t getTotalAudioClipRefCount() const noexcept;
    [[nodiscard]] std::size_t getLoadedAudioClipCount() const noexcept;

    std::size_t collectUnusedAudioClips();

    [[nodiscard]] WeaponDefinitionHandle loadWeaponDefinition(std::string_view resourcePath);
    [[nodiscard]] WeaponDefinitionHandle acquireWeaponDefinition(std::string_view resourcePath);
    void releaseWeaponDefinition(WeaponDefinitionHandle handle);

    [[nodiscard]] const WeaponDefinition *getWeaponDefinition(WeaponDefinitionHandle handle) const;
    [[nodiscard]] uint32_t getWeaponDefinitionRefCount(WeaponDefinitionHandle handle) const;
    [[nodiscard]] uint32_t getTotalWeaponDefinitionRefCount() const noexcept;
    [[nodiscard]] std::size_t getLoadedWeaponDefinitionCount() const noexcept;
    std::size_t collectUnusedWeaponDefinitions();

    [[nodiscard]] MaterialAssetHandle loadMaterialAsset(std::string_view resourcePath);
    [[nodiscard]] MaterialAssetHandle acquireMaterialAsset(std::string_view resourcePath);
    void releaseMaterialAsset(MaterialAssetHandle handle);

    [[nodiscard]] const MaterialAsset *getMaterialAsset(MaterialAssetHandle handle) const;
    [[nodiscard]] uint32_t getMaterialAssetRefCount(MaterialAssetHandle handle) const;
    [[nodiscard]] uint32_t getTotalMaterialAssetRefCount() const noexcept;
    [[nodiscard]] std::size_t getLoadedMaterialAssetCount() const noexcept;
    std::size_t collectUnusedMaterialAssets();

    std::size_t collectUnusedAssets();

    void releaseModel(ModelHandle handle);

    [[nodiscard]] uint32_t getModelRefCount(ModelHandle handle) const;
    [[nodiscard]] uint32_t getTotalModelRefCount() const noexcept;

    [[nodiscard]] std::size_t getLoadedModelCount() const noexcept;

    std::size_t collectUnusedModels();

    void shutdown();

  private:
    const Project::Project *project = nullptr;

    AssetRegistry registry;
    bool registryLoaded = false;

    AssetSlotTable modelTable;
    std::vector<std::unique_ptr<Rendering::Model>> models;

    AssetSlotTable audioClipTable;
    std::vector<Core::AudioClipData *> audioClips;
    AssetSlotTable weaponTable;
    std::vector<std::unique_ptr<WeaponDefinition>> weaponDefinitions;
    AssetSlotTable materialTable;
    std::vector<std::unique_ptr<MaterialAsset>> materials;

    std::size_t extractImportedModelMaterials(const std::filesystem::path &modelFile, std::string_view modelResourcePath);

    [[nodiscard]] std::optional<std::string> makeAssetKey(std::string_view resourcePath, AssetType expected) const;
};
} // namespace Cthulhu::Assets
