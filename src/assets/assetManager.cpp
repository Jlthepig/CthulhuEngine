#include <algorithm>
#include <filesystem>
#include <functional>
#include <utility>

#include "assetManager.hpp"
#include "audio.hpp"
#include "log_utils.hpp"
#include "modelLoader.hpp"
#include "modelMaterials.hpp"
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

std::optional<Cthulhu::Assets::AssetId> createJsonAsset(
    const Cthulhu::Project::Project *project,
    Cthulhu::Assets::AssetRegistry &registry,
    bool valid,
    const char *label,
    const std::function<std::optional<std::string>()> &makeKey,
    const std::function<bool(const std::filesystem::path &)> &writeFile)
{
    auto fail = [&](const std::string &why) -> std::optional<Cthulhu::Assets::AssetId> {
        Log::Print(std::string("CREATE ") + label + " FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
        return std::nullopt;
    };
    if (!project)
        return fail("NO PROJECT");
    if (!registry.isUsable())
        return fail("ASSET REGISTRY IS UNUSABLE");
    if (!valid)
        return fail(std::string("INVALID ") + label + " VALUES");

    auto key = makeKey();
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
    if (!writeFile(*target))
        return fail("COULD NOT WRITE FILE: " + *key);

    auto id = registry.registerFile(*key);
    if (!id)
    {
        std::filesystem::remove(*target, error);
        return fail("COULD NOT REGISTER: " + *key);
    }

    Log::Print(std::string("Created ") + label + " " + *key, "AssetManager", LogType::LOG_SUCCESS);
    return id;
}

bool saveJsonAsset(
    const Cthulhu::Project::Project *project,
    const Cthulhu::Assets::AssetRegistry &registry,
    Cthulhu::Assets::AssetId id,
    Cthulhu::Assets::AssetType expectedType,
    bool valid,
    const char *label,
    const std::function<bool(const std::filesystem::path &)> &writeFile,
    const std::function<void(const std::string &)> &updateCache)
{
    auto fail = [&](const std::string &why) {
        Log::Print(std::string("SAVE ") + label + " FAILED: " + why, "AssetManager", LogType::LOG_ERROR);
        return false;
    };
    if (!project)
        return fail("NO PROJECT");
    if (!registry.isUsable())
        return fail("ASSET REGISTRY IS UNUSABLE");
    if (!valid)
        return fail(std::string("INVALID ") + label + " VALUES");

    const Cthulhu::Assets::AssetRecord *record = registry.findById(id);
    if (!record || record->type != expectedType)
        return fail(std::string("NOT A ") + label + " ASSET");
    if (record->missing)
        return fail(std::string(label) + " FILE IS MISSING: " + record->path);

    auto target = project->resolveResourcePath(record->path);
    if (!target)
        return fail("PATH IS OUTSIDE THE PROJECT: " + record->path);
    if (!writeFile(*target))
        return fail("COULD NOT WRITE FILE: " + record->path);

    updateCache(record->path);
    Log::Print(std::string("Saved ") + label + " " + record->path, "AssetManager", LogType::LOG_SUCCESS);
    return true;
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

void AudioClipDeleter::operator()(Core::AudioClipData *clip) const noexcept
{
    Core::Audio::destroyClip(clip);
}

void logAssetOverRelease(std::string_view key)
{
    Log::Print("ASSET OVER-RELEASED: " + std::string(key), "AssetManager", LogType::LOG_WARNING);
}

AssetManager::~AssetManager()
{
    if (modelPool.liveCount() != 0 || audioClipPool.liveCount() != 0 || weaponPool.liveCount() != 0 || materialPool.liveCount() != 0)
    {
        Log::Print("ASSET MANAGER DESTROYED WITHOUT SHUTDOWN", "AssetManager", LogType::LOG_WARNING);
        shutdown();
    }
}

bool AssetManager::setProject(const Project::Project *activeProject)
{
    if (modelPool.liveCount() != 0 || audioClipPool.liveCount() != 0 || weaponPool.liveCount() != 0 || materialPool.liveCount() != 0)
    {
        Log::Print("CANNOT CHANGE PROJECT WHILE ASSETS ARE LOADED", "AssetManager", LogType::LOG_ERROR);
        return false;
    }

    modelPool.clear();
    audioClipPool.clear();
    materialPool.clear();
    weaponPool.clear();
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

    if (auto existing = modelPool.find(*key); existing.isValid())
    {
        return existing;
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

    Log::Print("Loaded model: " + *key, "AssetManager", LogType::LOG_INFO);
    return modelPool.insert(*key, std::make_unique<Rendering::Model>(std::move(*loaded)));
}

ModelHandle AssetManager::acquireModel(std::string_view resourcePath)
{
    const ModelHandle handle = loadModel(resourcePath);
    if (handle.isValid())
    {
        modelPool.addRef(handle);
    }
    return handle;
}

void AssetManager::releaseModel(ModelHandle handle)
{
    modelPool.release(handle);
}

Rendering::Model *AssetManager::getModel(ModelHandle handle)
{
    return modelPool.get(handle);
}

const Rendering::Model *AssetManager::getModel(ModelHandle handle) const
{
    return modelPool.get(handle);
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

    if (auto existing = audioClipPool.find(*key); existing.isValid())
    {
        return existing;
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

    Log::Print("Loaded audio clip: " + *key + (settings.stream ? " (streamed)" : ""),
               "AssetManager",
               LogType::LOG_INFO);
    return audioClipPool.insert(*key, std::unique_ptr<Core::AudioClipData, AudioClipDeleter>(clip));
}

AudioClipHandle AssetManager::acquireAudioClip(std::string_view resourcePath)
{
    const AudioClipHandle handle = loadAudioClip(resourcePath);
    if (handle.isValid())
    {
        audioClipPool.addRef(handle);
    }
    return handle;
}

void AssetManager::releaseAudioClip(AudioClipHandle handle)
{
    audioClipPool.release(handle);
}

const Core::AudioClipData *AssetManager::getAudioClip(AudioClipHandle handle) const
{
    return audioClipPool.get(handle);
}

std::size_t AssetManager::collectUnusedAssets()
{
    const auto logAndCount = [](const std::vector<std::string> &unloaded, const char *label) {
        for (const auto &entry : unloaded)
        {
            Log::Print(std::string("Unloaded ") + label + ": " + entry, "AssetManager", LogType::LOG_INFO);
        }
        return unloaded.size();
    };

    return logAndCount(modelPool.collectUnused(), "model") +
           logAndCount(audioClipPool.collectUnused(), "audio clip") +
           logAndCount(weaponPool.collectUnused(), "weapon definition") +
           logAndCount(materialPool.collectUnused(), "material asset");
}

void AssetManager::shutdown()
{
    modelPool.clear();
    weaponPool.clear();
    audioClipPool.clear();
    materialPool.clear();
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
        extractGltfMaterials(*this, *project, *target, *key);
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

    const AudioClipHandle audioHandle = audioClipPool.find(oldKey);
    std::filesystem::path audioPath = audioHandle.isValid() ? *to : std::filesystem::path{};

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

    if (auto *clip = audioClipPool.get(audioHandle))
    {
        Core::Audio::setClipSourcePath(clip, std::move(audioPath));
    }

    modelPool.renameKey(oldKey, *key);
    materialPool.renameKey(oldKey, *key);
    audioClipPool.renameKey(oldKey, *key);
    weaponPool.renameKey(oldKey, *key);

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

        if (modelPool.find(key).isValid() || audioClipPool.find(key).isValid() || weaponPool.find(key).isValid() || materialPool.find(key).isValid())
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

    std::unique_ptr<Core::AudioClipData, AudioClipDeleter> rebuilt;
    const AudioClipHandle audioHandle = audioClipPool.find(key);
    if (audioHandle.isValid())
    {
        auto file = project ? project->resolveResourcePath(key) : std::nullopt;
        rebuilt.reset(file ? Core::Audio::loadClip(*file, settings.stream) : nullptr);
        if (!rebuilt)
        {
            return settingsFailed("COULD NOT REIMPORT: " + key);
        }
    }

    if (!registry.setAudioImportSettings(id, settings))
    {
        return settingsFailed("COULD NOT SAVE: " + key);
    }

    if (auto *current = audioClipPool.get(audioHandle))
    {
        Core::Audio::stopClipSounds(current);
        audioClipPool.replace(audioHandle, std::move(rebuilt));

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

    if (auto existing = weaponPool.find(*key); existing.isValid())
    {
        return existing;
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

    Log::Print("Loaded weapon definition: " + *key, "AssetManager", LogType::LOG_INFO);
    return weaponPool.insert(*key, std::make_unique<WeaponDefinition>(std::move(*loaded)));
}

WeaponDefinitionHandle AssetManager::acquireWeaponDefinition(std::string_view resourcePath)
{
    const WeaponDefinitionHandle handle = loadWeaponDefinition(resourcePath);
    if (handle.isValid())
    {
        weaponPool.addRef(handle);
    }
    return handle;
}

void AssetManager::releaseWeaponDefinition(WeaponDefinitionHandle handle)
{
    weaponPool.release(handle);
}

const WeaponDefinition *AssetManager::getWeaponDefinition(WeaponDefinitionHandle handle) const
{
    return weaponPool.get(handle);
}

std::optional<AssetId> AssetManager::createWeaponDefinition(std::string_view resourcePath,
                                                             const WeaponDefinition &definition)
{
    return createJsonAsset(
        project, registry, isValidWeaponDefinition(definition), "WEAPON",
        [&]() { return makeAssetKey(resourcePath, AssetType::Weapon); },
        [&](const auto &target) { return saveWeaponDefinitionFile(target, definition); });
}

bool AssetManager::saveWeaponDefinition(AssetId id, const WeaponDefinition &definition)
{
    return saveJsonAsset(
        project, registry, id, AssetType::Weapon, isValidWeaponDefinition(definition), "WEAPON",
        [&](const auto &target) { return saveWeaponDefinitionFile(target, definition); },
        [&](const std::string &path) {
            if (auto *existing = weaponPool.get(weaponPool.find(path)))
                *existing = definition;
        });
}

MaterialAssetHandle AssetManager::loadMaterialAsset(std::string_view resourcePath)
{
    auto key = makeAssetKey(resourcePath, AssetType::Material);
    if (!key)
        return {};

    if (auto existing = materialPool.find(*key); existing.isValid())
        return existing;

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

    Log::Print("Loaded material asset: " + *key, "AssetManager", LogType::LOG_INFO);
    return materialPool.insert(*key, std::make_unique<MaterialAsset>(std::move(*loaded)));
}

MaterialAssetHandle AssetManager::acquireMaterialAsset(std::string_view resourcePath)
{
    const MaterialAssetHandle handle = loadMaterialAsset(resourcePath);
    if (handle.isValid())
        materialPool.addRef(handle);
    return handle;
}

void AssetManager::releaseMaterialAsset(MaterialAssetHandle handle)
{
    materialPool.release(handle);
}

const MaterialAsset *AssetManager::getMaterialAsset(MaterialAssetHandle handle) const
{
    return materialPool.get(handle);
}

std::optional<AssetId> AssetManager::createMaterialAsset(std::string_view resourcePath, const MaterialAsset &material)
{
    return createJsonAsset(
        project, registry, isValidMaterialAsset(material), "MATERIAL",
        [&]() { return makeAssetKey(resourcePath, AssetType::Material); },
        [&](const auto &target) { return saveMaterialAssetFile(target, material); });
}

bool AssetManager::saveMaterialAsset(AssetId id, const MaterialAsset &material)
{
    return saveJsonAsset(
        project, registry, id, AssetType::Material, isValidMaterialAsset(material), "MATERIAL",
        [&](const auto &target) { return saveMaterialAssetFile(target, material); },
        [&](const std::string &path) {
            if (auto *existing = materialPool.get(materialPool.find(path)))
                *existing = material;
        });
}

void AssetManager::previewMaterialAsset(AssetId id, const MaterialAsset &material)
{
    if (!isValidMaterialAsset(material))
        return;

    const AssetRecord *record = registry.findById(id);
    if (!record || record->type != AssetType::Material)
        return;

    if (auto *existing = materialPool.get(materialPool.find(record->path)))
    {
        *existing = material;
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

    return extractGltfMaterials(*this, *project, *file, record->path);
}

} // namespace Cthulhu::Assets
