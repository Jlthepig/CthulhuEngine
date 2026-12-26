#include <cmath>
#include <filesystem>

#include "components.hpp"
#include "engine.hpp"
#include "pathEncoding.hpp"
#include "session.hpp"

namespace Cthulhu::Scribe
{
namespace
{
class PlaceModelCommand final : public Command
{
  public:
    PlaceModelCommand(Engine &engine, Scene::EntityId id, Assets::AssetId asset, glm::vec3 position)
        : engine(engine),
          id(id),
          asset(asset),
          position(position)
    {}

    std::string_view name() const override
    {
        return "Place Model";
    }

    Result apply(Context &context) override
    {
        auto &assets = engine.getAssetManager();
        const auto *project = engine.getProject();
        const auto *record = assets.getRegistry().findById(asset);
        if (!project || !record || record->type != Assets::AssetType::Model || record->missing)
        {
            return Result::failed("MODEL ASSET IS UNAVAILABLE");
        }

        const auto file = project->resolveResourcePath(record->path);
        std::error_code error;
        if (!file || !std::filesystem::is_regular_file(*file, error))
        {
            return Result::failed("MODEL FILE IS UNAVAILABLE: " + record->path);
        }

        if (!resolvedMesh)
        {
            Scene::MeshComponent mesh{record->path};
            const auto modelHandle = assets.loadModel(mesh.modelPath);
            const auto *loadedModel = assets.getModel(modelHandle);
            if (!loadedModel)
            {
                return Result::failed("COULD NOT LOAD MODEL: " + mesh.modelPath);
            }

            if (loadedModel->materials.size() == 1)
            {
                const std::size_t slash = record->path.find_last_of('/');
                const std::string folder =
                    (slash == std::string::npos) ? "res://" : record->path.substr(0, slash + 1);
                const std::string modelStem = Utils::pathToUtf8(file->stem());

                std::string cleanName = loadedModel->materials[0].name;
                for (char &c : cleanName)
                {
                    const auto byte = static_cast<unsigned char>(c);
                    if (byte < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' ||
                        c == '<' || c == '>' || c == '|')
                        c = '_';
                }
                while (!cleanName.empty() &&
                       (std::isspace(static_cast<unsigned char>(cleanName.front())) || cleanName.front() == '.'))
                    cleanName.erase(cleanName.begin());
                while (!cleanName.empty() &&
                       (std::isspace(static_cast<unsigned char>(cleanName.back())) || cleanName.back() == '.'))
                    cleanName.pop_back();

                const std::string sidecarPath =
                    !cleanName.empty()
                        ? (cleanName == modelStem ? (folder + modelStem + ".material")
                                                  : (folder + modelStem + "_" + cleanName + ".material"))
                        : (folder + modelStem + "_Material.material");

                if (const auto *matRec = assets.getRegistry().findByPath(sidecarPath);
                    matRec && matRec->type == Assets::AssetType::Material && !matRec->missing)
                {
                    mesh.materialPath = matRec->path;
                }
            }

            resolvedMesh = std::move(mesh);
            resolvedName = Utils::pathToUtf8(file->stem());
        }

        auto entity = context.scene.createEntityWithId(id, resolvedName);
        if (!entity)
        {
            return Result::failed("FAILED TO CREATE MODEL ENTITY");
        }

        entity->set(Scene::TransformComponent{.position = position});
        entity->set(*resolvedMesh);
        context.emit(ChangeType::EntityCreated, id);
        return Result::applied();
    }

    Result revert(Context &context) override
    {
        if (!context.scene.destroyEntity(id))
        {
            return Result::failed("MODEL ENTITY DOES NOT EXIST");
        }

        context.emit(ChangeType::EntityDestroyed, id);
        return Result::applied();
    }

  private:
    Engine &engine;
    Scene::EntityId id;
    Assets::AssetId asset;
    glm::vec3 position;
    std::optional<Scene::MeshComponent> resolvedMesh;
    std::string resolvedName;
};
} // namespace

EntityResult Session::placeModel(Assets::AssetId asset, glm::vec3 position)
{
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
    {
        return {Result::failed("INVALID MODEL POSITION"), {}};
    }

    auto *scene = syncScene();
    if (!scene)
    {
        return {Result::failed("NO ACTIVE SCENE"), {}};
    }

    auto id = Scene::generateEntityId();
    while (scene->isEntityAlive(id))
    {
        id = Scene::generateEntityId();
    }

    Result result = execute(std::make_unique<PlaceModelCommand>(engine, id, asset, position));
    return {result, result.status == Result::Status::Applied ? id : Scene::EntityId{}};
}
} // namespace Cthulhu::Scribe
