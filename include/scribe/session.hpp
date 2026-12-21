#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "assetRegistry.hpp"
#include "command.hpp"
#include "componentRegistry.hpp"
#include "history.hpp"
#include "materialAsset.hpp"
#include "projectRendering.hpp"
#include "scene.hpp"
#include "transformValue.hpp"
#include "weaponDefinition.hpp"

namespace Cthulhu::Project
{
struct ProjectInputMap;
}

namespace Cthulhu::Scribe
{

struct EntitiesResult
{
    Result result;
    std::vector<Scene::EntityId> ids;
};

struct MissingAsset
{
    std::string path;
    std::vector<Scene::AssetReference> references;
};

struct SceneAssetUsage
{
    std::string sceneName;
    std::optional<std::string> scenePath;
    bool backingFile = false;
    std::vector<Scene::AssetReference> references;
};

struct SceneDocument
{
    Scene::SceneSnapshot snapshot;
    History history;
};

struct MainScenePlayResult
{
    Result result;
    bool needsMainScene = false;
};

struct DocumentSwitchResult
{
    Result result;
    SceneDocument *previous = nullptr;
};

enum class LightEntityKind : uint8_t
{
    Directional,
    Point,
    Spot,
    Area
};

// clang-format off
// ╔═══════════════════════════════════════════════════════════════════════════════╗
// ║ ▄▀▀▀ █  █ ▄▀▀▄ █    █      █▄  █ ▄▀▀▄ ▀▀█▀▀   █▀▀▄ █▀▀▀   █  █ ▄▀▀▀ █▀▀▀ █▀▀▄ ║
// ║ ▀▀▀▄ █▀▀█ █▀▀█ █    █      █ █ █ █  █   █     █▀▀▄ █▀▀    █  █ ▀▀▀▄ █▀▀  █  █ ║
// ║ ▀▀▀  █  █ █  █ ▀▀▀▀ ▀▀▀▀   █  ▀█ ▀▄▄▀   █     █▄▄▀ ▀▀▀▀   ▀▄▄▀ ▀▀▀  ▀▀▀▀ ▀▀▀  ║
// ║                                                                               ║
// ║ █▀▀▄ █  █   █▀▀▄ █  █ █▄  █ ▀▀█▀▀ ▀█▀ █▄ ▄█ █▀▀▀   ▄▀▀▀ ▄▀▀▄ █▀▀▄ █▀▀▀ █      ║
// ║ █▀▀▄ ▀▄▄█   █▀▀▄ █  █ █ █ █   █    █  █ ▀ █ █▀▀    █    █  █ █  █ █▀▀  █      ║
// ║ █▄▄▀ ▄▄▄▀   █  █ ▀▄▄▀ █  ▀█   █   ▀▀▀ █   █ ▀▀▀▀   ▀▄▄▄ ▀▄▄▀ ▀▀▀  ▀▀▀▀ ▄      ║
// ╚═══════════════════════════════════════════════════════════════════════════════╝
// clang-format on

class Session
{
  public:
    explicit Session(Engine &engine);

    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    ~Session();

    Result beginTransformEdit(std::span<const Scene::EntityId> selection);
    Result previewTransforms(std::span<const TransformValue> values);
    Result finishTransformEdit(bool commit);

    [[nodiscard]] bool transformEditActive() const noexcept
    {
        return transformActive;
    }

    // Borrowed until the edit finishes. Preview values must retain this ID order.
    [[nodiscard]] std::span<const TransformValue> transformStart() const noexcept
    {
        return transformActive ? std::span<const TransformValue>{transformBefore} : std::span<const TransformValue>{};
    }

    bool undo();
    bool redo();

    [[nodiscard]] bool canUndo() const noexcept;
    [[nodiscard]] bool canRedo() const noexcept;
    [[nodiscard]] bool canPasteEntities() const;

    [[nodiscard]] std::string_view undoName() const noexcept
    {
        return history.undoName();
    }

    [[nodiscard]] std::string_view redoName() const noexcept
    {
        return history.redoName();
    }

    // must be called when a drag or typing interaction of some kind finishes thus the next edit becomes its own undo
    // step
    void endMerge() noexcept
    {
        history.endMerge();
    }

    [[nodiscard]] DocumentSwitchResult newSceneDocument();
    [[nodiscard]] MainScenePlayResult playMainScene();
    [[nodiscard]] DocumentSwitchResult openSceneDocument(std::string_view resourcePath);
    [[nodiscard]] DocumentSwitchResult activateSceneDocument(SceneDocument *&target, bool keepCurrent = true);
    [[nodiscard]] Result closeActiveSceneDocument();
    [[nodiscard]] Result closeInactiveSceneDocument(SceneDocument *&target);

    Result save();
    Result saveAs(std::string_view resourcePath);

    [[nodiscard]] std::vector<ChangeEvent> takeEvents();

    Result renameScene(std::string_view newName);

    EntityResult createEntity(std::string_view name, std::optional<Scene::EntityId> parent = std::nullopt);
    EntityResult placeModel(Assets::AssetId asset, glm::vec3 position);
    EntityResult placePlayer(glm::vec3 position, float yaw);
    EntityResult placeLight(LightEntityKind kind, glm::vec3 position, std::optional<glm::vec3> rotationOverride = std::nullopt);
    EntityResult placeSceneEnvironment();
    Result deleteEntities(std::span<const Scene::EntityId> selection);
    Result copyEntities(std::span<const Scene::EntityId> selection, bool cut = false);
    EntitiesResult duplicateEntities(std::span<const Scene::EntityId> selection);
    EntitiesResult pasteEntities();
    Result deleteEntity(Scene::EntityId id);
    EntityResult duplicateEntity(Scene::EntityId id);
    Result renameEntity(Scene::EntityId id, std::string_view newName);
    Result reparentEntity(Scene::EntityId child,
                          std::optional<Scene::EntityId> newParent,
                          std::optional<std::size_t> siblingIndex = std::nullopt);
    Result addComponent(Scene::EntityId id, std::string_view component);
    Result removeComponent(Scene::EntityId id, std::string_view component);

    Result setField(Scene::EntityId id,
                    std::string_view component,
                    std::string_view field,
                    const Scene::FieldValue &value);
    Result setTransforms(std::span<const TransformValue> values);

    Result setMainScene(std::string_view resourcePath);
    Result setProjectDetails(std::string_view name, uint32_t width, uint32_t height);
    Result setProjectInput(const Project::ProjectInputMap &input);
    Result setProjectRendering(const Project::ProjectRenderingSettings &settings);

    // << assets applied immediately never undoable >>
    Result refreshAssets();
    AssetResult importAsset(const std::filesystem::path &sourceFile, std::string_view destination);

    // << successful moves and deletes clear undo/redo because stored asset paths can become invalid >>
    Result moveAsset(Assets::AssetId id, std::string_view destination);

    Result replaceReferences(std::string_view from, std::string_view to);
    Result repairReferences(std::uint64_t sceneGeneration, std::string_view from, std::string_view to);

    [[nodiscard]] std::vector<SceneAssetUsage> findAssetUsage(Assets::AssetId id);

    Result deleteAsset(Assets::AssetId id);

    // gets fixed with replace ref
    [[nodiscard]] std::vector<MissingAsset> findMissingAssets();

    Result setAudioImportSettings(Assets::AssetId id, const Assets::AudioImportSettings &settings);

    AssetResult createWeaponDefinition(std::string_view resourcePath,
                                       const Assets::WeaponDefinition &definition = {});
    Result saveWeaponDefinition(Assets::AssetId id, const Assets::WeaponDefinition &definition);

    AssetResult createMaterialAsset(std::string_view resourcePath, const Assets::MaterialAsset &material = {});
    Result saveMaterialAsset(Assets::AssetId id, const Assets::MaterialAsset &material);
    Result extractModelMaterials(Assets::AssetId id);

  private:
    Result captureEntities(std::span<const Scene::EntityId> selection, std::vector<Scene::EntitySnapshot> &out);
    EntitiesResult insertEntities(std::vector<Scene::EntitySnapshot> snapshots,
                                  std::uint64_t sourceGeneration,
                                  std::string_view title,
                                  bool keepNames);

    std::vector<Scene::EntitySnapshot> clipboardEntities;
    std::filesystem::path clipboardProject;
    std::uint64_t clipboardGeneration{};
    bool clipboardCut = false;

    Engine &engine;
    History history;
    std::vector<ChangeEvent> events;

    uint64_t boundGeneration{};
    bool boundPlaying = false;

    std::vector<TransformValue> transformBefore;
    std::vector<TransformValue> transformAfter;
    std::uint64_t transformGeneration{};
    bool transformActive = false;
    bool transformWasDirty = false;

    [[nodiscard]] bool canSwitchDocument();
    SceneDocument *finishDocumentSwitch(std::optional<Scene::SceneSnapshot> previous);
    std::list<SceneDocument> inactiveDocuments;

    Scene::Scene *syncScene();
    void refreshDirty(Scene::Scene &scene);

    Result execute(std::unique_ptr<Command> command);

    bool refuseEdit();

    void rewriteReferences(Scene::Scene &scene, std::string_view from, std::string_view to);
    void resetHistoryAfterAssetChange();
};
} // namespace Cthulhu::Scribe
