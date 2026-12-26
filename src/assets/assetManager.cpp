#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>

#include "assetManager.hpp"
#include "audio.hpp"
#include "log_utils.hpp"
#include "modelLoader.hpp"
#include "pathEncoding.hpp"
#include "platform.hpp"
#include "project.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace
{

bool isInHiddenFolder(std::string_view key)
{
    const auto relative = Cthulhu::Utils::pathFromUtf8(key.substr(std::string_view("res://").size()));
    if (!relative)
        return true;

    for (const auto &part : relative->parent_path())
    {
        const std::string name = Cthulhu::Utils::pathToUtf8(part);
        if (!name.empty() && name.front() == '.')
        {
            return true;
        }
    }
    return false;
}

std::optional<Cthulhu::Assets::AssetId> importFailed(const std::string &why)
{
    Log::Print("IMPORT FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
    return std::nullopt;
}

bool moveFailed(const std::string &why)
{
    Log::Print("MOVE FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
    return false;
}

bool deleteFailed(const std::string &why)
{
    Log::Print("DELETE FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
    return false;
}

bool settingsFailed(const std::string &why)
{
    Log::Print("IMPORT SETTINGS FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
    return false;
}

} // namespace

namespace Cthulhu::Assets
{
std::optional<std::string> normaliseResourcePath(std::string_view resourcePath)
{
    constexpr std::string_view prefix = "res://";

    if (!resourcePath.starts_with(prefix))
    {
        return std::nullopt;
    }

    std::string relative(resourcePath.substr(prefix.size()));
    std::replace(relative.begin(), relative.end(), '\\', '/');

    const auto decoded = Utils::pathFromUtf8(relative);
    if (!decoded)
        return std::nullopt;

    const std::filesystem::path path = decoded->lexically_normal();

    if (path.is_absolute() || path.has_root_name() || path.has_root_directory())
    {
        return std::nullopt;
    }

    std::string normalized = Utils::pathToUtf8(path);

    if (normalized == ".")
    {
        normalized.clear();
    }

    while (!normalized.empty() && normalized.back() == '/')
    {
        normalized.pop_back();
    }

    if (normalized == ".." || normalized.starts_with("../"))
    {
        return std::nullopt;
    }

    return std::string(prefix) + normalized;
}

AssetManager::~AssetManager()
{
    if (modelTable.liveCount() != 0 || audioClipTable.liveCount() != 0 || weaponTable.liveCount() != 0 || materialTable.liveCount() != 0)
    {
        Log::Print("ASSET MANAGER DESTROYED WITHOUT SHUTDOWN", "AssetManager", LogType::LOG_WARNING);
        shutdown();
    }
}

bool AssetManager::setProject(const Project::Project *activeProject)
{
    if (modelTable.liveCount() != 0 || audioClipTable.liveCount() != 0 || weaponTable.liveCount() != 0 || materialTable.liveCount() != 0)
    {
        Log::Print("CANNOT CHANGE PROJECT WHILE ASSETS ARE LOADED", "AssetManager", LogType::LOG_ERROR);
        return false;
    }

    modelTable.clear();
    audioClipTable.clear();
    materialTable.clear();
    materials.clear();
    weaponTable.clear();
    weaponDefinitions.clear();
    registry.clear();
    registryLoaded = false;
    project = activeProject;
    return true;
}

AssetRegistry::ScanResult AssetManager::refreshRegistry()
{
    if (!project)
    {
        return {};
    }

    if (!registryLoaded)
    {
        const auto registryFile = project->resolveResourcePath("res://.cthulhu/assets.json");
        if (!registryFile || !registry.load(*registryFile))
        {
            return {};
        }
        registryLoaded = true;
    }

    return registry.scan(*project);
}

ModelHandle AssetManager::loadModel(std::string_view resourcePath)
{
    auto key = makeAssetKey(resourcePath, AssetType::Model);
    if (!key)
    {
        return {};
    }

    if (auto existing = modelTable.find(*key))
    {
        return ModelHandle{existing->index, existing->generation};
    }

    if (!project)
    {
        Log::Print("CANNOT LOAD MODEL WITHOUT A PROJECT: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    auto filePath = project->resolveResourcePath(*key);
    if (!filePath)
    {
        return {};
    }

    auto loaded = Rendering::ModelLoader::loadGltf(Utils::pathToUtf8(*filePath));
    if (!loaded)
    {
        Log::Print("FAILED TO LOAD MODEL: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    const auto slot = modelTable.allocate(*key);
    if (slot.index >= models.size())
    {
        models.resize(slot.index + 1);
    }
    models[slot.index] = std::make_unique<Rendering::Model>(std::move(*loaded));

    Log::Print("Loaded model: " + *key, "AssetManager", LogType::LOG_INFO);
    return ModelHandle{slot.index, slot.generation};
}

ModelHandle AssetManager::acquireModel(std::string_view resourcePath)
{
    const ModelHandle handle = loadModel(resourcePath);
    if (handle.isValid())
    {
        modelTable.addRef(handle.index, handle.generation);
    }
    return handle;
}

void AssetManager::releaseModel(ModelHandle handle)
{
    modelTable.release(handle.index, handle.generation);
}

Rendering::Model *AssetManager::getModel(ModelHandle handle)
{
    return modelTable.isAlive(handle.index, handle.generation) ? models[handle.index].get() : nullptr;
}

const Rendering::Model *AssetManager::getModel(ModelHandle handle) const
{
    return modelTable.isAlive(handle.index, handle.generation) ? models[handle.index].get() : nullptr;
}

uint32_t AssetManager::getModelRefCount(ModelHandle handle) const
{
    return modelTable.refCount(handle.index, handle.generation);
}

uint32_t AssetManager::getTotalModelRefCount() const noexcept
{
    return modelTable.totalRefCount();
}

std::size_t AssetManager::getLoadedModelCount() const noexcept
{
    return modelTable.liveCount();
}

std::size_t AssetManager::collectUnusedModels()
{
    const auto collected = modelTable.collectUnreferenced();

    for (const auto &entry : collected)
    {
        if (auto &model = models[entry.index])
        {
            model->destroy();
            model.reset();
        }
        Log::Print("Unloaded model: " + entry.key, "AssetManager", LogType::LOG_INFO);
    }

    return collected.size();
}

std::optional<std::string> AssetManager::makeAssetKey(std::string_view resourcePath, AssetType expected) const
{
    auto key = normaliseResourcePath(resourcePath);
    if (!key)
    {
        Log::Print("INVALID RESOURCE PATH: " + std::string(resourcePath), "AssetManager", LogType::LOG_ERROR);
        return std::nullopt;
    }

    if (const AssetType type = getAssetType(*key); type != expected)
    {
        Log::Print("EXPECTED " + std::string(assetTypeName(expected)) + " ASSET, GOT " +
                       std::string(assetTypeName(type)) + ": " + *key,
                   "AssetManager",
                   LogType::LOG_ERROR);
        return std::nullopt;
    }

    return key;
}

AudioClipHandle AssetManager::loadAudioClip(std::string_view resourcePath)
{
    auto key = makeAssetKey(resourcePath, AssetType::Audio);
    if (!key)
    {
        return {};
    }

    if (auto existing = audioClipTable.find(*key))
    {
        return AudioClipHandle{existing->index, existing->generation};
    }

    if (!project)
    {
        Log::Print("CANNOT LOAD AUDIO CLIP WITHOUT A PROJECT: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    auto filePath = project->resolveResourcePath(*key);
    if (!filePath)
    {
        return {};
    }

    AudioImportSettings settings;
    if (const auto *record = registry.findByPath(*key))
    {
        settings = record->audio;
    }

    Core::AudioClipData *clip = Core::Audio::loadClip(*filePath, settings.stream);
    if (!clip)
    {
        Log::Print("FAILED TO LOAD AUDIO CLIP: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    const auto slot = audioClipTable.allocate(*key);
    if (slot.index >= audioClips.size())
    {
        audioClips.resize(slot.index + 1, nullptr);
    }
    audioClips[slot.index] = clip;

    Log::Print("Loaded audio clip: " + *key + (settings.stream ? " (streamed)" : ""),
               "AssetManager",
               LogType::LOG_INFO);
    return AudioClipHandle{slot.index, slot.generation};
}

AudioClipHandle AssetManager::acquireAudioClip(std::string_view resourcePath)
{
    const AudioClipHandle handle = loadAudioClip(resourcePath);
    if (handle.isValid())
    {
        audioClipTable.addRef(handle.index, handle.generation);
    }
    return handle;
}

void AssetManager::releaseAudioClip(AudioClipHandle handle)
{
    audioClipTable.release(handle.index, handle.generation);
}

const Core::AudioClipData *AssetManager::getAudioClip(AudioClipHandle handle) const
{
    return audioClipTable.isAlive(handle.index, handle.generation) ? audioClips[handle.index] : nullptr;
}

uint32_t AssetManager::getAudioClipRefCount(AudioClipHandle handle) const
{
    return audioClipTable.refCount(handle.index, handle.generation);
}

uint32_t AssetManager::getTotalAudioClipRefCount() const noexcept
{
    return audioClipTable.totalRefCount();
}

std::size_t AssetManager::getLoadedAudioClipCount() const noexcept
{
    return audioClipTable.liveCount();
}

std::size_t AssetManager::collectUnusedAudioClips()
{
    const auto collected = audioClipTable.collectUnreferenced();

    for (const auto &entry : collected)
    {
        Core::Audio::destroyClip(audioClips[entry.index]);
        audioClips[entry.index] = nullptr;
        Log::Print("Unloaded audio clip: " + entry.key, "AssetManager", LogType::LOG_INFO);
    }

    return collected.size();
}

std::size_t AssetManager::collectUnusedAssets()
{
    return collectUnusedModels() + collectUnusedAudioClips() + collectUnusedWeaponDefinitions() + collectUnusedMaterialAssets();
}

void AssetManager::shutdown()
{
    for (auto &model : models)
    {
        if (model)
        {
            model->destroy();
        }
    }

    models.clear();
    modelTable.clear();

    for (auto *clip : audioClips)
    {
        Core::Audio::destroyClip(clip);
    }

    audioClips.clear();
    audioClipTable.clear();
    materials.clear();
    materialTable.clear();
    weaponDefinitions.clear();
    weaponTable.clear();
    registry.clear();
    registryLoaded = false;
    project = nullptr;
}

std::optional<AssetId> AssetManager::importFile(const std::filesystem::path &sourceFile, std::string_view destination)
{
    if (!project)
    {
        return importFailed("NO PROJECT");
    }

    if (!registry.isUsable())
    {
        return importFailed("ASSET REGISTRY IS UNUSABLE");
    }

    auto key = normaliseResourcePath(destination);
    if (!key)
    {
        return importFailed("BAD DESTINATION PATH: " + std::string(destination));
    }

    const AssetType type = getAssetType(*key);
    if (type == AssetType::Unknown)
    {
        return importFailed("UNKNOWN ASSET TYPE: " + *key);
    }

    if (getAssetType(Utils::pathToUtf8(sourceFile.extension())) != type)
    {
        return importFailed("SOURCE AND DESTINATION TYPES DIFFER: " + *key);
    }

    if (isInHiddenFolder(*key))
    {
        return importFailed("DESTINATION IS IN A HIDDEN FOLDER: " + *key);
    }

    std::error_code error;
    if (!std::filesystem::is_regular_file(sourceFile, error))
    {
        return importFailed("SOURCE IS NOT A FILE: " + Utils::pathToUtf8(sourceFile));
    }

    auto target = project->resolveResourcePath(*key);
    if (!target)
    {
        return importFailed("DESTINATION IS OUTSIDE THE PROJECT: " + *key);
    }

    if (std::filesystem::exists(*target, error))
    {
        return importFailed("DESTINATION ALREADY EXISTS: " + *key);
    }

    std::filesystem::create_directories(target->parent_path(), error);
    if (error)
    {
        return importFailed("CANNOT CREATE FOLDER FOR: " + *key);
    }

    if (!std::filesystem::copy_file(sourceFile, *target, std::filesystem::copy_options::none, error) || error)
    {
        return importFailed("COPY FAILED: " + error.message());
    }

    auto id = registry.registerFile(*key);
    if (!id)
    {
        std::filesystem::remove(*target, error);
        return importFailed("COULD NOT REGISTER: " + *key);
    }

    if (type == AssetType::Model)
    {
        extractImportedModelMaterials(*target, *key);
    }

    Log::Print("Imported " + *key, "AssetManager", LogType::LOG_SUCCESS);
    return id;
}

bool AssetManager::moveFile(AssetId id, std::string_view destination)
{
    if (!project)
    {
        return moveFailed("NO PROJECT");
    }

    if (!registry.isUsable())
    {
        return moveFailed("ASSET REGISTRY IS UNUSABLE");
    }

    const AssetRecord *record = registry.findById(id);
    if (!record)
    {
        return moveFailed("UNKNOWN ASSET");
    }

    if (record->missing)
    {
        return moveFailed("ASSET FILE IS MISSING: " + record->path);
    }

    const std::string oldKey = record->path;
    const AssetType type = record->type;

    auto key = normaliseResourcePath(destination);
    if (!key)
    {
        return moveFailed("BAD DESTINATION PATH: " + std::string(destination));
    }

    if (*key == oldKey)
    {
        return true;
    }

    if (getAssetType(*key) != type)
    {
        return moveFailed("A MOVE CANNOT CHANGE THE ASSET TYPE: " + *key);
    }

    if (isInHiddenFolder(*key))
    {
        return moveFailed("DESTINATION IS IN A HIDDEN FOLDER: " + *key);
    }

    auto from = project->resolveResourcePath(oldKey);
    auto to = project->resolveResourcePath(*key);
    if (!from || !to)
    {
        return moveFailed("PATH IS OUTSIDE THE PROJECT: " + *key);
    }

    std::error_code error;

    if (!std::filesystem::is_regular_file(*from, error) || error)
    {
        return moveFailed("SOURCE IS NOT A REGULAR FILE: " + oldKey);
    }

    if (std::filesystem::exists(*to, error))
    {
        return moveFailed("DESTINATION ALREADY EXISTS: " + *key);
    }

    const auto audioSlot = audioClipTable.find(oldKey);
    std::filesystem::path audioPath = audioSlot ? *to : std::filesystem::path{};

    std::filesystem::create_directories(to->parent_path(), error);
    if (error)
    {
        return moveFailed("CANNOT CREATE FOLDER FOR: " + *key);
    }

    std::filesystem::rename(*from, *to, error);
    if (error)
    {
        return moveFailed("RENAME FAILED: " + error.message());
    }

    if (!registry.setPath(id, *key))
    {
        std::filesystem::rename(*to, *from, error);
        return moveFailed("COULD NOT UPDATE REGISTRY: " + *key);
    }

    if (audioSlot)
    {
        Core::Audio::setClipSourcePath(audioClips[audioSlot->index], std::move(audioPath));
    }

    modelTable.renameKey(oldKey, *key);
    materialTable.renameKey(oldKey, *key);
    audioClipTable.renameKey(oldKey, *key);
    weaponTable.renameKey(oldKey, *key);

    Log::Print("Moved " + oldKey + " -> " + *key, "AssetManager", LogType::LOG_SUCCESS);
    return true;
}

bool AssetManager::deleteFile(AssetId id)
{
    if (!project)
    {
        return deleteFailed("NO PROJECT");
    }

    if (!registry.isUsable())
    {
        return deleteFailed("ASSET REGISTRY IS UNUSABLE");
    }

    const AssetRecord *record = registry.findById(id);
    if (!record)
    {
        return deleteFailed("UNKNOWN ASSET");
    }

    if (project->isMainScene(*record, registry))
        return deleteFailed("CLEAR OR CHANGE THE MAIN SCENE IN PROJECT SETTINGS FIRST");

    const std::string key = record->path;

    if (!record->missing)
    {
        collectUnusedAssets();

        if (modelTable.find(key) || audioClipTable.find(key) || weaponTable.find(key) || materialTable.find(key))
        {
            return deleteFailed("ASSET IS STILL IN USE: " + key);
        }

        auto file = project->resolveResourcePath(key);
        if (!file || !Core::Platform::moveToTrash(*file))
        {
            return deleteFailed("COULD NOT MOVE TO THE RECYCLE BIN: " + key);
        }
    }

    registry.markMissing(id);
    if (!registry.forget(id))
    {
        return deleteFailed("FILE TRASHED BUT REGISTRY NOT UPDATED: " + key);
    }

    Log::Print("Deleted " + key, "AssetManager", LogType::LOG_SUCCESS);
    return true;
}

bool AssetManager::setAudioImportSettings(AssetId id, const AudioImportSettings &settings)
{
    const AssetRecord *record = registry.findById(id);
    if (!record || record->type != AssetType::Audio)
    {
        return settingsFailed("NOT AN AUDIO ASSET");
    }

    if (record->audio == settings)
    {
        return true;
    }

    const std::string key = record->path;

    Core::AudioClipData *rebuilt = nullptr;
    const auto slot = audioClipTable.find(key);
    if (slot)
    {
        auto file = project ? project->resolveResourcePath(key) : std::nullopt;
        rebuilt = file ? Core::Audio::loadClip(*file, settings.stream) : nullptr;
        if (!rebuilt)
        {
            return settingsFailed("COULD NOT REIMPORT: " + key);
        }
    }

    if (!registry.setAudioImportSettings(id, settings))
    {
        Core::Audio::destroyClip(rebuilt);
        return settingsFailed("COULD NOT SAVE: " + key);
    }

    if (slot)
    {
        Core::AudioClipData *&current = audioClips[slot->index];
        Core::Audio::stopClipSounds(current);
        Core::Audio::destroyClip(current);
        current = rebuilt;

        Log::Print("Reimported " + key + (settings.stream ? " (streamed)" : ""), "AssetManager", LogType::LOG_SUCCESS);
    }

    return true;
}

WeaponDefinitionHandle AssetManager::loadWeaponDefinition(std::string_view resourcePath)
{
    auto key = makeAssetKey(resourcePath, AssetType::Weapon);
    if (!key)
    {
        return {};
    }

    if (auto existing = weaponTable.find(*key))
    {
        return WeaponDefinitionHandle{existing->index, existing->generation};
    }

    if (!project)
    {
        Log::Print("CANNOT LOAD WEAPON DEFINITION WITHOUT A PROJECT: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    auto filePath = project->resolveResourcePath(*key);
    if (!filePath)
    {
        return {};
    }

    auto loaded = loadWeaponDefinitionFile(*filePath);
    if (!loaded)
    {
        Log::Print("FAILED TO LOAD WEAPON DEFINITION: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    const auto slot = weaponTable.allocate(*key);
    if (slot.index >= weaponDefinitions.size())
    {
        weaponDefinitions.resize(slot.index + 1);
    }
    weaponDefinitions[slot.index] = std::make_unique<WeaponDefinition>(*loaded);

    Log::Print("Loaded weapon definition: " + *key, "AssetManager", LogType::LOG_INFO);
    return WeaponDefinitionHandle{slot.index, slot.generation};
}

WeaponDefinitionHandle AssetManager::acquireWeaponDefinition(std::string_view resourcePath)
{
    const WeaponDefinitionHandle handle = loadWeaponDefinition(resourcePath);
    if (handle.isValid())
    {
        weaponTable.addRef(handle.index, handle.generation);
    }
    return handle;
}

void AssetManager::releaseWeaponDefinition(WeaponDefinitionHandle handle)
{
    weaponTable.release(handle.index, handle.generation);
}

const WeaponDefinition *AssetManager::getWeaponDefinition(WeaponDefinitionHandle handle) const
{
    return weaponTable.isAlive(handle.index, handle.generation) ? weaponDefinitions[handle.index].get() : nullptr;
}

uint32_t AssetManager::getWeaponDefinitionRefCount(WeaponDefinitionHandle handle) const
{
    return weaponTable.refCount(handle.index, handle.generation);
}

uint32_t AssetManager::getTotalWeaponDefinitionRefCount() const noexcept
{
    return weaponTable.totalRefCount();
}

std::size_t AssetManager::getLoadedWeaponDefinitionCount() const noexcept
{
    return weaponTable.liveCount();
}

std::size_t AssetManager::collectUnusedWeaponDefinitions()
{
    const auto collected = weaponTable.collectUnreferenced();
    for (const auto &entry : collected)
    {
        weaponDefinitions[entry.index].reset();
        Log::Print("Unloaded weapon definition: " + entry.key, "AssetManager", LogType::LOG_INFO);
    }
    return collected.size();
}

std::optional<AssetId> AssetManager::createWeaponDefinition(std::string_view resourcePath,
                                                             const WeaponDefinition &definition)
{
    auto fail = [](const std::string &why) -> std::optional<AssetId> {
        Log::Print("CREATE WEAPON FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
        return std::nullopt;
    };
    if (!project)
        return fail("NO PROJECT");
    if (!registry.isUsable())
        return fail("ASSET REGISTRY IS UNUSABLE");
    if (!isValidWeaponDefinition(definition))
        return fail("INVALID WEAPON DEFINITION VALUES");

    auto key = makeAssetKey(resourcePath, AssetType::Weapon);
    if (!key)
        return std::nullopt;
    if (isInHiddenFolder(*key))
        return fail("DESTINATION IS IN A HIDDEN FOLDER: " + *key);

    auto target = project->resolveResourcePath(*key);
    if (!target)
        return fail("DESTINATION IS OUTSIDE THE PROJECT: " + *key);

    std::error_code error;
    if (std::filesystem::exists(*target, error))
        return fail("DESTINATION ALREADY EXISTS: " + *key);
    if (!saveWeaponDefinitionFile(*target, definition))
        return fail("COULD NOT WRITE FILE: " + *key);

    auto id = registry.registerFile(*key);
    if (!id)
    {
        std::filesystem::remove(*target, error);
        return fail("COULD NOT REGISTER: " + *key);
    }

    Log::Print("Created weapon definition " + *key, "AssetManager", LogType::LOG_SUCCESS);
    return id;
}

bool AssetManager::saveWeaponDefinition(AssetId id, const WeaponDefinition &definition)
{
    auto fail = [](const std::string &why) {
        Log::Print("SAVE WEAPON FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
        return false;
    };
    if (!project)
        return fail("NO PROJECT");
    if (!registry.isUsable())
        return fail("ASSET REGISTRY IS UNUSABLE");
    if (!isValidWeaponDefinition(definition))
        return fail("INVALID WEAPON DEFINITION VALUES");

    const AssetRecord *record = registry.findById(id);
    if (!record || record->type != AssetType::Weapon)
        return fail("NOT A WEAPON ASSET");
    if (record->missing)
        return fail("WEAPON ASSET FILE IS MISSING: " + record->path);

    auto target = project->resolveResourcePath(record->path);
    if (!target)
        return fail("PATH IS OUTSIDE THE PROJECT: " + record->path);
    if (!saveWeaponDefinitionFile(*target, definition))
        return fail("COULD NOT WRITE FILE: " + record->path);

    if (const auto slot = weaponTable.find(record->path))
    {
        if (slot->index < weaponDefinitions.size() && weaponDefinitions[slot->index])
        {
            *weaponDefinitions[slot->index] = definition;
        }
    }

    Log::Print("Saved weapon definition " + record->path, "AssetManager", LogType::LOG_SUCCESS);
    return true;
}

MaterialAssetHandle AssetManager::loadMaterialAsset(std::string_view resourcePath)
{
    auto key = makeAssetKey(resourcePath, AssetType::Material);
    if (!key)
        return {};

    if (auto existing = materialTable.find(*key))
        return MaterialAssetHandle{existing->index, existing->generation};

    if (!project)
    {
        Log::Print("CANNOT LOAD MATERIAL ASSET WITHOUT A PROJECT: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    auto filePath = project->resolveResourcePath(*key);
    if (!filePath)
        return {};

    auto loaded = loadMaterialAssetFile(*filePath);
    if (!loaded)
    {
        Log::Print("FAILED TO LOAD MATERIAL ASSET: " + *key, "AssetManager", LogType::LOG_ERROR);
        return {};
    }

    const auto slot = materialTable.allocate(*key);
    if (slot.index >= materials.size())
        materials.resize(slot.index + 1);
    materials[slot.index] = std::make_unique<MaterialAsset>(std::move(*loaded));

    Log::Print("Loaded material asset: " + *key, "AssetManager", LogType::LOG_INFO);
    return MaterialAssetHandle{slot.index, slot.generation};
}

MaterialAssetHandle AssetManager::acquireMaterialAsset(std::string_view resourcePath)
{
    const MaterialAssetHandle handle = loadMaterialAsset(resourcePath);
    if (handle.isValid())
        materialTable.addRef(handle.index, handle.generation);
    return handle;
}

void AssetManager::releaseMaterialAsset(MaterialAssetHandle handle)
{
    materialTable.release(handle.index, handle.generation);
}

const MaterialAsset *AssetManager::getMaterialAsset(MaterialAssetHandle handle) const
{
    return materialTable.isAlive(handle.index, handle.generation) ? materials[handle.index].get() : nullptr;
}

uint32_t AssetManager::getMaterialAssetRefCount(MaterialAssetHandle handle) const
{
    return materialTable.refCount(handle.index, handle.generation);
}

uint32_t AssetManager::getTotalMaterialAssetRefCount() const noexcept
{
    return materialTable.totalRefCount();
}

std::size_t AssetManager::getLoadedMaterialAssetCount() const noexcept
{
    return materialTable.liveCount();
}

std::size_t AssetManager::collectUnusedMaterialAssets()
{
    const auto collected = materialTable.collectUnreferenced();
    for (const auto &entry : collected)
    {
        materials[entry.index].reset();
        Log::Print("Unloaded material asset: " + entry.key, "AssetManager", LogType::LOG_INFO);
    }
    return collected.size();
}

std::optional<AssetId> AssetManager::createMaterialAsset(std::string_view resourcePath, const MaterialAsset &material)
{
    auto fail = [](const std::string &why) -> std::optional<AssetId> {
        Log::Print("CREATE MATERIAL FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
        return std::nullopt;
    };
    if (!project)
        return fail("NO PROJECT");
    if (!registry.isUsable())
        return fail("ASSET REGISTRY IS UNUSABLE");
    if (!isValidMaterialAsset(material))
        return fail("INVALID MATERIAL ASSET VALUES");

    auto key = makeAssetKey(resourcePath, AssetType::Material);
    if (!key)
        return std::nullopt;
    if (isInHiddenFolder(*key))
        return fail("DESTINATION IS IN A HIDDEN FOLDER: " + *key);

    auto target = project->resolveResourcePath(*key);
    if (!target)
        return fail("DESTINATION IS OUTSIDE THE PROJECT: " + *key);

    std::error_code error;
    if (std::filesystem::exists(*target, error))
        return fail("DESTINATION ALREADY EXISTS: " + *key);
    if (!saveMaterialAssetFile(*target, material))
        return fail("COULD NOT WRITE FILE: " + *key);

    auto id = registry.registerFile(*key);
    if (!id)
    {
        std::filesystem::remove(*target, error);
        return fail("COULD NOT REGISTER: " + *key);
    }

    Log::Print("Created material asset " + *key, "AssetManager", LogType::LOG_SUCCESS);
    return id;
}

bool AssetManager::saveMaterialAsset(AssetId id, const MaterialAsset &material)
{
    auto fail = [](const std::string &why) {
        Log::Print("SAVE MATERIAL FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
        return false;
    };
    if (!project)
        return fail("NO PROJECT");
    if (!registry.isUsable())
        return fail("ASSET REGISTRY IS UNUSABLE");
    if (!isValidMaterialAsset(material))
        return fail("INVALID MATERIAL ASSET VALUES");

    const AssetRecord *record = registry.findById(id);
    if (!record || record->type != AssetType::Material)
        return fail("NOT A MATERIAL ASSET");
    if (record->missing)
        return fail("MATERIAL ASSET FILE IS MISSING: " + record->path);

    auto target = project->resolveResourcePath(record->path);
    if (!target)
        return fail("PATH IS OUTSIDE THE PROJECT: " + record->path);
    if (!saveMaterialAssetFile(*target, material))
        return fail("COULD NOT WRITE FILE: " + record->path);

    if (const auto slot = materialTable.find(record->path))
    {
        if (slot->index < materials.size() && materials[slot->index])
        {
            *materials[slot->index] = material;
        }
    }

    Log::Print("Saved material asset " + record->path, "AssetManager", LogType::LOG_SUCCESS);
    return true;
}

void AssetManager::previewMaterialAsset(AssetId id, const MaterialAsset &material)
{
    if (!isValidMaterialAsset(material))
        return;

    const AssetRecord *record = registry.findById(id);
    if (!record || record->type != AssetType::Material)
        return;

    if (const auto slot = materialTable.find(record->path))
    {
        if (slot->index < materials.size() && materials[slot->index])
        {
            *materials[slot->index] = material;
        }
    }
}

std::size_t AssetManager::extractModelMaterials(AssetId id)
{
    if (!project || !registry.isUsable())
        return 0;

    const AssetRecord *record = registry.findById(id);
    if (!record || record->type != AssetType::Model || record->missing)
        return 0;

    const auto file = project->resolveResourcePath(record->path);
    if (!file)
        return 0;

    return extractImportedModelMaterials(*file, record->path);
}

std::size_t AssetManager::extractImportedModelMaterials(const std::filesystem::path &modelFile,
                                                        std::string_view modelResourcePath)
{
    if (!project || !registry.isUsable())
        return 0;

    auto extracted = Rendering::ModelLoader::extractGltfMaterials(Utils::pathToUtf8(modelFile));
    if (!extracted || extracted->materials.empty())
        return 0;

    const std::size_t slash = modelResourcePath.find_last_of('/');
    const std::string folder =
        (slash == std::string_view::npos) ? "res://" : std::string(modelResourcePath.substr(0, slash + 1));
    const std::string modelStem = Utils::pathToUtf8(modelFile.stem());

    const auto sanitizeName = [](std::string_view raw) -> std::string {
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
    };

    const auto uniqueResourcePath = [&](const std::string &baseStem, std::string_view ext) -> std::optional<std::string> {
        constexpr std::size_t maxAttempts = 10000;
        for (std::size_t suffix = 1; suffix <= maxAttempts; ++suffix)
        {
            const std::string stem = suffix == 1 ? baseStem : (baseStem + "_" + std::to_string(suffix));
            const std::string candidate = folder + stem + std::string(ext);
            const auto resolved = project->resolveResourcePath(candidate);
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
        const auto texFile = project->resolveResourcePath(*texResource);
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

        const std::string cleanMatName = sanitizeName(item.name);
        std::string baseStem;
        if (!cleanMatName.empty())
        {
            baseStem = (cleanMatName == modelStem) ? modelStem : (modelStem + "_" + cleanMatName);
        }
        else
        {
            baseStem = extracted->materials.size() == 1 ? (modelStem + "_Material")
                                                        : (modelStem + "_Material_" + std::to_string(i + 1));
        }

        const auto matResource = uniqueResourcePath(baseStem, ".material");
        if (matResource && createMaterialAsset(*matResource, mat))
            ++createdCount;
    }

    return createdCount;
}

} // namespace Cthulhu::Assets
