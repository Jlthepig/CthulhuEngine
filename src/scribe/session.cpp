#include <algorithm>
#include <string>
#include <utility>

#include "componentCommands.hpp"
#include "engine.hpp"
#include "entityCommands.hpp"
#include "log_utils.hpp"
#include "scene.hpp"
#include "scopedFlag.hpp"
#include "session.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Scribe
{
namespace
{

bool usesResourcePath(std::string_view path, std::string_view key)
{
    return path == key || Assets::normaliseResourcePath(path) == key;
}

bool updateSnapshotReferences(std::span<Scene::EntitySnapshot> entities,
                              const Scene::ComponentRegistry &registry,
                              std::string_view from,
                              std::optional<std::string_view> replacement = std::nullopt)
{
    bool found = false;
    for (auto &entity : entities)
    {
        for (auto &component : entity.components)
        {
            const auto *descriptor = registry.find(component.component);
            if (!descriptor)
                continue;

            for (auto &field : component.fields)
            {
                auto *path = std::get_if<std::string>(&field.value);
                const auto *definition = Scene::findField(*descriptor, field.field);
                if (!path || !definition || definition->type != Scene::FieldType::AssetRef ||
                    !usesResourcePath(*path, from))
                    continue;

                if (!replacement)
                    return true;

                *path = *replacement;
                found = true;
            }
        }
    }

    return found;
}

class RenameSceneCommand final : public Command
{
  public:
    explicit RenameSceneCommand(std::string requestedName)
        : newName(std::move(requestedName))
    {}

    std::string_view name() const override
    {
        return "Rename Scene";
    }

    Result apply(Context &context) override
    {
        if (newName.empty())
        {
            return Result::failed("SCENE NAME CANNOT BE EMPTY");
        }

        oldName = context.scene.getName();
        if (oldName == newName)
        {
            return Result::noChange();
        }

        context.scene.setName(newName);
        context.emit(ChangeType::SceneRenamed);
        return Result::applied();
    }

    Result revert(Context &context) override
    {
        context.scene.setName(oldName);
        context.emit(ChangeType::SceneRenamed);
        return Result::applied();
    }

    bool mergeWith(const Command &next) override
    {
        const auto *rename = dynamic_cast<const RenameSceneCommand *>(&next);
        if (!rename)
        {
            return false;
        }

        newName = rename->newName;
        return true;
    }

    bool isEmpty() const override
    {
        return oldName == newName;
    }

  private:
    std::string newName;
    std::string oldName;
};
} // namespace

Session::Session(Engine &engine)
    : engine(engine),
      boundGeneration(engine.getSceneGeneration())
{}

Scene::Scene *Session::syncScene()
{
    const bool playing = engine.isPlaying();

    if (transformActive && (playing || engine.getSceneGeneration() != transformGeneration))
    {
        transformActive = false;
        transformBefore.clear();
        transformAfter.clear();
        if (engine.getTransformOwner() == this)
        {
            engine.setTransformOwner(nullptr);
        }
    }

    if (playing != boundPlaying)
    {
        boundPlaying = playing;
        history.endMerge();
        events.push_back({playing ? ChangeType::PlayStarted : ChangeType::PlayStopped});
    }

    if (!playing)
    {
        const uint64_t generation = engine.getSceneGeneration();
        if (generation != boundGeneration)
        {
            boundGeneration = generation;
            history.clear();
            events.push_back({ChangeType::SceneReplaced});
        }
    }
    return engine.getActiveScene();
}

bool Session::refuseEdit()
{
    syncScene();
    const bool blockedOwner = engine.hasTransformOwner() && engine.getTransformOwner() != this;
    if (!engine.isPlaying() && !transformActive && !blockedOwner)
    {
        return false;
    }

    Log::Print("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW", "Scribe", LogType::LOG_ERROR);
    return true;
}

bool Session::canUndo() const noexcept
{
    return !engine.isPlaying() && !transformActive && history.canUndo();
}

bool Session::canRedo() const noexcept
{
    return !engine.isPlaying() && !transformActive && history.canRedo();
}

bool Session::canPasteEntities() const
{
    const auto *project = engine.getProject();

    return !engine.isPlaying() && !transformActive && !clipboardEntities.empty() && project &&
           clipboardProject == project->getProjectFilePath();
}

void Session::refreshDirty(Scene::Scene &scene)
{
    if (history.isAtSavePoint())
    {
        scene.markClean();
    }
    else
    {
        scene.markDirty();
    }
}

Result Session::execute(std::unique_ptr<Command> command)
{
    const Core::ScopedFlag dispatch(engine.dispatchingEdits);
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    Scene::Scene *scene = syncScene();
    if (!scene)
    {
        return Result::failed("NO ACTIVE SCENE");
    }

    if (!command)
    {
        return Result::failed("NULL COMMAND");
    }

    Context context{*scene, events};

    const uint64_t genBefore = engine.getSceneGeneration();
    Result result = command->apply(context);
    if (engine.getSceneGeneration() != genBefore || engine.getActiveScene() != scene)
    {
        return Result::failed("COMMAND CHANGED ACTIVE SCENE");
    }

    if (result.status == Result::Status::Applied)
    {
        history.record(std::move(command));
        refreshDirty(*scene);
    }
    else if (result.status == Result::Status::Failed)
    {
        Log::Print(std::string(command->name()) + " FAILED: " + result.error, "Scribe", LogType::LOG_ERROR);
    }

    return result;
}

bool Session::undo()
{
    const Core::ScopedFlag dispatch(engine.dispatchingEdits);
    if (refuseEdit())
    {
        return false;
    }

    Scene::Scene *scene = syncScene();
    if (!scene)
    {
        return false;
    }

    Context context{*scene, events};
    if (!history.undo(context))
    {
        return false;
    }

    refreshDirty(*scene);
    return true;
}

bool Session::redo()
{
    const Core::ScopedFlag dispatch(engine.dispatchingEdits);
    if (refuseEdit())
    {
        return false;
    }

    Scene::Scene *scene = syncScene();
    if (!scene)
    {
        return false;
    }

    Context context{*scene, events};
    if (!history.redo(context))
    {
        return false;
    }

    refreshDirty(*scene);
    return true;
}

Result Session::save()
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    if (!syncScene())
    {
        return Result::failed("NO ACTIVE SCENE");
    }

    if (!engine.saveActiveScene())
    {
        return Result::failed("SAVE FAILED");
    }

    history.markSaved();
    return Result::applied();
}

Result Session::saveAs(std::string_view resourcePath)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    if (!syncScene())
    {
        return Result::failed("NO ACTIVE SCENE");
    }

    if (!engine.saveActiveSceneAs(resourcePath))
    {
        return Result::failed("SAVE FAILED: " + std::string(resourcePath));
    }

    history.markSaved();
    return Result::applied();
}

std::vector<ChangeEvent> Session::takeEvents()
{
    syncScene();

    std::vector<ChangeEvent> drained;
    drained.swap(events);
    return drained;
}

Result Session::renameScene(std::string_view newName)
{
    return execute(std::make_unique<RenameSceneCommand>(std::string(newName)));
}

EntityResult Session::createEntity(std::string_view name, std::optional<Scene::EntityId> parent)
{
    Scene::Scene *scene = syncScene();
    if (!scene)
    {
        return {Result::failed("NO ACTIVE SCENE"), {}};
    }

    Scene::EntityId id = Scene::generateEntityId();
    while (scene->isEntityAlive(id))
    {
        id = Scene::generateEntityId();
    }

    Result result = execute(Commands::createEntity(id, std::string(name), parent));
    return {result, result.status == Result::Status::Applied ? id : Scene::EntityId{}};
}

Result Session::deleteEntity(Scene::EntityId id)
{
    return deleteEntities(std::span{&id, 1});
}

EntityResult Session::duplicateEntity(Scene::EntityId id)
{
    auto duplicated = duplicateEntities(std::span{&id, 1});
    const auto root = duplicated.ids.empty() ? Scene::EntityId{} : duplicated.ids.front();

    return {std::move(duplicated.result), root};
}

Result Session::renameEntity(Scene::EntityId id, std::string_view newName)
{
    return execute(Commands::renameEntity(id, std::string(newName)));
}

Result Session::reparentEntity(Scene::EntityId child,
                               std::optional<Scene::EntityId> newParent,
                               std::optional<std::size_t> siblingIndex)
{
    return execute(Commands::reparentEntity(child, newParent, siblingIndex));
}

Result Session::addComponent(Scene::EntityId id, std::string_view component)
{
    return execute(Commands::addComponent(id, std::string(component)));
}

Result Session::removeComponent(Scene::EntityId id, std::string_view component)
{
    return execute(Commands::removeComponent(id, std::string(component)));
}

Result Session::setField(Scene::EntityId id,
                         std::string_view component,
                         std::string_view field,
                         const Scene::FieldValue &value)
{
    return execute(Commands::setField(id, std::string(component), std::string(field), value));
}

Result Session::setTransforms(std::span<const TransformValue> values)
{
    return execute(Commands::setTransforms(std::vector<TransformValue>(values.begin(), values.end())));
}

Result Session::refreshAssets()
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }
    if (!engine.getProject())
    {
        return Result::failed("NO OPEN PROJECT");
    }

    history.endMerge();
    if (!engine.getAssetManager().refreshRegistry().ok)
    {
        return Result::failed("Could not refresh project assets. See the log.");
    }
    engine.getRenderer().invalidateMaterialTextureCache();

    events.push_back({ChangeType::AssetRegistryRefreshed});
    return Result::applied();
}

AssetResult Session::importAsset(const std::filesystem::path &sourceFile, std::string_view destination)
{
    if (refuseEdit())
    {
        return {Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW"), {}};
    }

    syncScene();

    auto id = engine.getAssetManager().importFile(sourceFile, destination);
    if (!id)
    {
        return {Result::failed("IMPORT FAILED: " + std::string(destination)), {}};
    }

    engine.getRenderer().invalidateMaterialTextureCache();

    ChangeEvent event;
    event.type = ChangeType::AssetImported;
    event.assetId = *id;
    events.push_back(std::move(event));

    return {Result::applied(), *id};
}

Result Session::setProjectDetails(std::string_view name, uint32_t width, uint32_t height)
{
    if (engine.getWorldMode() != WorldMode::Edit || engine.transitionBlocked() || engine.hasTransformOwner() ||
        refuseEdit())
        return Result::failed("Project Settings require Edit mode.");

    if (!engine.project)
        return Result::failed("No open project.");

    const auto error = engine.project->setDetails(name, width, height);
    return error.empty() ? Result::applied() : Result::failed(std::string(error));
}

Result Session::setProjectInput(const Project::ProjectInputMap &input)
{
    if (engine.getWorldMode() != WorldMode::Edit || engine.transitionBlocked() || engine.hasTransformOwner() ||
        refuseEdit())
        return Result::failed("Project Settings require Edit mode.");

    if (!engine.project)
        return Result::failed("No open project.");

    auto error = engine.project->setInputMap(input);
    return error.empty() ? Result::applied() : Result::failed(std::move(error));
}

Result Session::setProjectRendering(const Project::ProjectRenderingSettings &settings)
{
    if (engine.getWorldMode() != WorldMode::Edit || engine.transitionBlocked() || engine.hasTransformOwner() ||
        refuseEdit())
        return Result::failed("Project Settings require Edit mode.");

    if (!engine.project)
        return Result::failed("No open project.");

    auto error = engine.project->setRenderingSettings(settings);
    if (!error.empty())
        return Result::failed(std::move(error));

    engine.getRenderer().setRenderingSettings(engine.project->getConfig().rendering);
    return Result::applied();
}

Result Session::setMainScene(std::string_view resourcePath)
{
    if (engine.getWorldMode() != WorldMode::Edit || engine.transitionBlocked() || engine.hasTransformOwner() ||
        refuseEdit())
        return Result::failed("Project Settings require Edit mode.");

    if (!engine.project)
        return Result::failed("No open project.");

    auto &project = *engine.project;
    std::optional<Assets::AssetId> id;
    if (!resourcePath.empty())
    {
        const auto key = Assets::normaliseResourcePath(resourcePath);
        const auto file = key ? project.resolveResourcePath(*key) : std::nullopt;
        std::error_code error;
        if (!key || Assets::getAssetType(*key) != Assets::AssetType::Scene || !file ||
            !std::filesystem::is_regular_file(*file, error) || error)
        {
            return Result::failed("Choose a saved .scene file inside this project.");
        }

        auto &registry = engine.getAssetManager().getRegistry();
        if (const auto *record = registry.findByPath(*key))
        {
            id = registry.registerFile(record->path);
        }
        else
        {
            for (const auto &record : registry.getRecords())
            {
                if (record.type != Assets::AssetType::Scene)
                    continue;

                const auto candidate = project.resolveResourcePath(record.path);
                if (candidate && std::filesystem::equivalent(*file, *candidate, error) && !error)
                {
                    id = registry.registerFile(record.path);
                    break;
                }
            }

            if (!id)
                id = registry.registerFile(*key);
        }

        if (!id)
            return Result::failed("Could not register the scene. See the log.");
    }

    const auto &config = project.getConfig();
    if (!config.mainScene && config.mainSceneId == id)
        return Result::noChange();

    return project.setMainScene(id) ? Result::applied()
                                    : Result::failed("Could not save project settings. See the log.");
}

Result Session::moveAsset(Assets::AssetId id, std::string_view destination)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    Scene::Scene *scene = syncScene();
    auto &assets = engine.getAssetManager();

    const auto *record = assets.getRegistry().findById(id);
    if (!record)
    {
        return Result::failed("UNKNOWN ASSET");
    }

    const std::string oldPath = record->path;
    const auto newPath = Assets::normaliseResourcePath(destination);
    if (newPath && *newPath == oldPath)
    {
        return Result::noChange();
    }

    if (!newPath)
        return Result::failed("INVALID DESTINATION PATH");

    if (engine.project && engine.project->getConfig().mainSceneId != id &&
        engine.project->isMainScene(*record, assets.getRegistry()) && !engine.project->setMainScene(id))
    {
        return Result::failed("Could not save the main-scene assignment. The file was left in place.");
    }

    bool movesOpenScene = false;
    std::vector<Scene::SceneSnapshot *> movedDocuments;
    if (record->type == Assets::AssetType::Scene)
    {
        if (const auto *project = engine.getProject())
        {
            const auto originalFile = project->resolveResourcePath(oldPath);
            const auto sameFile = [&](std::string_view path) {
                const auto key = Assets::normaliseResourcePath(path);
                if (key && *key == oldPath)
                    return true;

                const auto file = project->resolveResourcePath(path);
                std::error_code error;
                return originalFile && file && std::filesystem::equivalent(*originalFile, *file, error) && !error;
            };

            movesOpenScene = scene && scene->getResourcePath() && sameFile(*scene->getResourcePath());

            for (auto &doc : inactiveDocuments)
            {
                if (doc.snapshot.resourcePath && sameFile(*doc.snapshot.resourcePath))
                    movedDocuments.push_back(&doc.snapshot);
            }
        }
    }

    if (!assets.moveFile(id, destination))
    {
        return Result::failed("MOVE FAILED: " + oldPath);
    }

    engine.getRenderer().invalidateMaterialTextureCache();

    ChangeEvent event;
    event.type = ChangeType::AssetMoved;
    event.assetId = id;
    events.push_back(std::move(event));

    if (scene)
    {
        rewriteReferences(*scene, oldPath, *newPath);
        if (movesOpenScene)
            scene->setResourcePath(*newPath);
    }

    for (auto *snapshot : movedDocuments)
        snapshot->resourcePath = *newPath;

    for (auto &doc : inactiveDocuments)
    {
        if (updateSnapshotReferences(doc.snapshot.entities, engine.getComponentRegistry(), oldPath, *newPath))
            doc.snapshot.dirty = true;
    }

    if (const auto *project = engine.getProject(); project && clipboardProject == project->getProjectFilePath())
    {
        (void)updateSnapshotReferences(clipboardEntities, engine.getComponentRegistry(), oldPath, *newPath);
    }

    resetHistoryAfterAssetChange();

    return Result::applied();
}

Result Session::replaceReferences(std::string_view from, std::string_view to)
{
    return execute(Commands::replaceReferences(std::string(from), std::string(to)));
}

Result Session::repairReferences(std::uint64_t sceneGeneration, std::string_view from, std::string_view to)
{
    if (sceneGeneration != engine.getSceneGeneration())
        return Result::failed("The displayed scene changed. Reopen reference repair.");

    if (engine.getWorldMode() != WorldMode::Edit || refuseEdit())
        return Result::failed("Reference repair requires Edit mode without a transform preview.");

    if (!engine.hasActiveScene() || !engine.getProject())
        return Result::failed("There is no open scene and project to repair.");

    std::string replacement;
    if (!to.empty())
    {
        const auto key = Assets::normaliseResourcePath(to);
        const auto *record = key ? engine.getAssetManager().getRegistry().findByPath(*key) : nullptr;
        const auto file = record ? engine.getProject()->resolveResourcePath(record->path) : std::nullopt;

        std::error_code error;
        if (!record || record->missing || !file || !std::filesystem::is_regular_file(*file, error) || error)
        {
            return Result::failed("Choose an existing project asset. Import outside files first.");
        }

        replacement = record->path;
    }

    history.endMerge();
    return replaceReferences(from, replacement);
}

std::vector<SceneAssetUsage> Session::findAssetUsage(Assets::AssetId id)
{
    std::vector<SceneAssetUsage> out;
    const auto *scene = syncScene();
    const auto *record = engine.getAssetManager().getRegistry().findById(id);
    if (!record)
        return out;

    const auto isBackingFile = [&](const std::optional<std::string> &path) {
        if (!path || record->type != Assets::AssetType::Scene)
            return false;

        if (usesResourcePath(*path, record->path))
            return true;

        const auto *project = engine.getProject();
        const auto source = project ? project->resolveResourcePath(record->path) : std::nullopt;
        const auto backing = project ? project->resolveResourcePath(*path) : std::nullopt;
        std::error_code error;
        return source && backing && std::filesystem::equivalent(*source, *backing, error) && !error;
    };

    if (scene)
    {
        SceneAssetUsage usage{scene->getName(),
                              scene->getResourcePath(),
                              isBackingFile(scene->getResourcePath()),
                              scene->findAssetReferences(record->path)};

        if (usage.backingFile || !usage.references.empty())
            out.push_back(std::move(usage));
    }

    const auto &registry = engine.getComponentRegistry();
    for (const auto &document : inactiveDocuments)
    {
        const auto &snapshot = document.snapshot;
        SceneAssetUsage usage{snapshot.name, snapshot.resourcePath, isBackingFile(snapshot.resourcePath), {}};

        for (const auto &entity : snapshot.entities)
        {
            for (const auto &component : entity.components)
            {
                const auto *descriptor = registry.find(component.component);
                if (!descriptor)
                    continue;

                for (const auto &field : component.fields)
                {
                    const auto *path = std::get_if<std::string>(&field.value);
                    const auto *definition = Scene::findField(*descriptor, field.field);

                    if (!path || !definition || definition->type != Scene::FieldType::AssetRef ||
                        !usesResourcePath(*path, record->path))
                        continue;

                    usage.references.push_back({entity.id, component.component, field.field, *path});
                }
            }
        }

        if (usage.backingFile || !usage.references.empty())
            out.push_back(std::move(usage));
    }

    return out;
}

Result Session::deleteAsset(Assets::AssetId id)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    syncScene();
    auto &assets = engine.getAssetManager();

    const auto *record = assets.getRegistry().findById(id);
    if (!record)
        return Result::failed("UNKNOWN ASSET");

    if (const auto *project = engine.getProject(); project && project->isMainScene(*record, assets.getRegistry()))
        return Result::failed("Clear or change the main scene in Project Settings before deleting this file.");

    const auto usage = findAssetUsage(id);
    if (!usage.empty())
    {
        const auto &first = usage.front();
        const std::string name = first.sceneName.empty() ? "Untitled" : first.sceneName;

        return Result::failed(first.backingFile ? "THIS SCENE FILE IS OPEN: " + name
                                                : "ASSET IS USED BY OPEN SCENE: " + name);
    }

    const bool wasMissing = record->missing;
    if (!assets.deleteFile(id))
    {
        const auto *remaining = assets.getRegistry().findById(id);
        if (!wasMissing && remaining && remaining->missing)
        {
            resetHistoryAfterAssetChange();
            events.push_back({ChangeType::AssetRegistryRefreshed, {}, {}, id});
            return Result::failed("FILE MOVED TO THE RECYCLE BIN, BUT THE ASSET REGISTRY COULD NOT BE SAVED");
        }
        return Result::failed("DELETE FAILED");
    }

    engine.getRenderer().invalidateMaterialTextureCache();

    resetHistoryAfterAssetChange();

    ChangeEvent event;
    event.type = ChangeType::AssetDeleted;
    event.assetId = id;
    events.push_back(std::move(event));

    return Result::applied();
}

std::vector<MissingAsset> Session::findMissingAssets()
{
    std::vector<MissingAsset> out;

    Scene::Scene *scene = syncScene();
    const auto *project = engine.getProject();
    if (!scene || !project)
    {
        return out;
    }

    for (auto &ref : scene->getAssetReferences())
    {
        const auto file = project->resolveResourcePath(ref.path);
        std::error_code error;
        if (file && std::filesystem::is_regular_file(*file, error))
        {
            continue;
        }

        const std::string key = Assets::normaliseResourcePath(ref.path).value_or(ref.path);
        auto group = std::find_if(out.begin(), out.end(), [&](const MissingAsset &m) { return m.path == key; });
        if (group == out.end())
        {
            out.push_back({key, {}});
            group = out.end() - 1;
        }

        group->references.push_back(std::move(ref));
    }

    std::sort(out.begin(), out.end(), [](const MissingAsset &a, const MissingAsset &b) { return a.path < b.path; });
    return out;
}

// not undoable on purpose <<the file already moved>> <<going back would break the reference>>
void Session::rewriteReferences(Scene::Scene &scene, std::string_view from, std::string_view to)
{
    const Core::ScopedFlag dispatch(engine.dispatchingEdits);
    const auto references = scene.findAssetReferences(from);
    if (references.empty())
    {
        return;
    }

    const auto &registry = *scene.getComponentRegistry();
    for (const auto &ref : references)
    {
        auto entity = scene.findEntity(ref.entity);
        if (entity && registry.setField(*entity, ref.component, ref.field, Scene::FieldValue{std::string(to)}))
        {
            events.push_back({ChangeType::ComponentChanged, ref.entity, ref.component});
        }
    }

    scene.markDirty();
}

void Session::resetHistoryAfterAssetChange()
{
    for (auto &doc : inactiveDocuments)
    {
        doc.history.clear();
        if (doc.snapshot.dirty)
            doc.history.invalidateSavePoint();
    }

    history.clear();
    if (const auto *scene = engine.getActiveScene(); scene && scene->isDirty())
    {
        history.invalidateSavePoint();
    }
}

Result Session::setAudioImportSettings(Assets::AssetId id, const Assets::AudioImportSettings &settings)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    syncScene();
    auto &assets = engine.getAssetManager();

    const auto *record = assets.getRegistry().findById(id);
    if (!record)
    {
        return Result::failed("UNKNOWN ASSET");
    }

    const std::string path = record->path;
    if (record->type == Assets::AssetType::Audio && record->audio == settings)
    {
        return Result::noChange();
    }

    if (!assets.setAudioImportSettings(id, settings))
    {
        return Result::failed("IMPORT SETTINGS FAILED: " + path);
    }

    ChangeEvent event;
    event.type = ChangeType::AssetSettingsChanged;
    event.assetId = id;
    events.push_back(std::move(event));

    return Result::applied();
}

AssetResult Session::createWeaponDefinition(std::string_view resourcePath, const Assets::WeaponDefinition &definition)
{
    if (refuseEdit())
    {
        return {Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW"), {}};
    }

    syncScene();
    const auto id = engine.getAssetManager().createWeaponDefinition(resourcePath, definition);
    if (!id)
    {
        return {Result::failed("CREATE WEAPON FAILED: " + std::string(resourcePath)), {}};
    }

    ChangeEvent event;
    event.type = ChangeType::AssetCreated;
    event.assetId = *id;
    events.push_back(std::move(event));

    return {Result::applied(), *id};
}

Result Session::saveWeaponDefinition(Assets::AssetId id, const Assets::WeaponDefinition &definition)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    syncScene();
    auto &assets = engine.getAssetManager();

    const auto *record = assets.getRegistry().findById(id);
    if (!record)
    {
        return Result::failed("UNKNOWN ASSET");
    }

    const std::string path = record->path;
    if (!assets.saveWeaponDefinition(id, definition))
    {
        return Result::failed("SAVE WEAPON FAILED: " + path);
    }

    ChangeEvent event;
    event.type = ChangeType::AssetSaved;
    event.assetId = id;
    events.push_back(std::move(event));

    return Result::applied();
}

AssetResult Session::createMaterialAsset(std::string_view resourcePath, const Assets::MaterialAsset &material)
{
    if (refuseEdit())
    {
        return {Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW"), {}};
    }

    syncScene();
    const auto id = engine.getAssetManager().createMaterialAsset(resourcePath, material);
    if (!id)
    {
        return {Result::failed("CREATE MATERIAL FAILED: " + std::string(resourcePath)), {}};
    }

    ChangeEvent event;
    event.type = ChangeType::AssetCreated;
    event.assetId = *id;
    events.push_back(std::move(event));

    return {Result::applied(), *id};
}

Result Session::saveMaterialAsset(Assets::AssetId id, const Assets::MaterialAsset &material)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    syncScene();
    auto &assets = engine.getAssetManager();

    const auto *record = assets.getRegistry().findById(id);
    if (!record)
    {
        return Result::failed("UNKNOWN ASSET");
    }

    const std::string path = record->path;
    if (!assets.saveMaterialAsset(id, material))
    {
        return Result::failed("SAVE MATERIAL FAILED: " + path);
    }

    ChangeEvent event;
    event.type = ChangeType::AssetSaved;
    event.assetId = id;
    events.push_back(std::move(event));

    return Result::applied();
}

Result Session::extractModelMaterials(Assets::AssetId id)
{
    if (refuseEdit())
    {
        return Result::failed("CANNOT EDIT DURING PLAY OR A TRANSFORM PREVIEW");
    }

    syncScene();
    auto &assets = engine.getAssetManager();

    const auto *record = assets.getRegistry().findById(id);
    if (!record || record->type != Assets::AssetType::Model || record->missing)
    {
        return Result::failed("MODEL ASSET IS UNAVAILABLE");
    }

    const std::size_t count = assets.extractModelMaterials(id);
    if (count == 0)
    {
        return Result::failed("NO MATERIALS FOUND IN MODEL");
    }

    engine.getRenderer().invalidateMaterialTextureCache();
    events.push_back({ChangeType::AssetRegistryRefreshed, {}, {}, id});
    return Result::applied();
}

} // namespace Cthulhu::Scribe
