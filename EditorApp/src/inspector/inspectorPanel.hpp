#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "OctoGui/Context.h"
#include "OctoGui/Event.h"
#include "assetDrag.hpp"
#include "assetId.hpp"
#include "componentRegistry.hpp"
#include "editorPanels.hpp"

namespace Cthulhu
{
class Engine;
}

namespace Cthulhu::Scribe
{
class Session;
}

namespace Cthulhu::Scene
{
class Scene;
}

namespace Cthulhu::Assets
{
class AssetRegistry;
struct AssetRecord;
} // namespace Cthulhu::Assets

namespace Cthulhu::Editor
{
class InspectorPanel
{
  public:
    void build(octogui::Context &ctx, octogui::NodeHandle panel);
    void applyTheme(octogui::Context &ctx, Engine &engine, Scene::Scene *scene, const EditorThemeSpec &spec);
    void update(octogui::Context &ctx,
                Engine &engine,
                Scribe::Session &session,
                Scene::Scene *scene,
                std::optional<Scene::EntityId> selectedEntity,
                std::span<const octogui::UIEvent> events,
                std::uint64_t inputGeneration,
                bool assetsChanged);

    [[nodiscard]] octogui::NodeHandle contentNode() const noexcept
    {
        return content;
    }

    [[nodiscard]] octogui::NodeHandle generatedNode() const noexcept
    {
        return generatedContent;
    }

    AssetDropFeedback assetDrop(octogui::Context &ctx,
                                Engine &engine,
                                Scribe::Session &session,
                                const Assets::AssetRecord &asset,
                                bool commit,
                                octogui::DrawList &feedback);

    [[nodiscard]] Assets::AssetId takeAssetOpenRequest();

  private:
    static double toInspectorUnits(double value, Scene::FieldHint hint);
    static double fromInspectorUnits(double value, Scene::FieldHint hint);
    static bool isNumericField(Scene::FieldType type);

    static int findChoiceIndex(const std::vector<Scene::FieldValue> &options, const Scene::FieldValue &value);

    static void assetChoices(const Assets::AssetRegistry &registry,
                             Assets::AssetType type,
                             const Scene::FieldValue &current,
                             std::vector<std::string> &labels,
                             std::vector<Scene::FieldValue> &options);

    static float getVectorAxis(const glm::vec3 &value, std::size_t axis);

    struct Binding
    {
        octogui::NodeHandle control{};
        octogui::NodeHandle slider{};
        octogui::NodeHandle editButton{};
        octogui::NodeHandle editIcon{};
        std::string component;
        std::string field;
        Scene::FieldType type = Scene::FieldType::Float;
        Scene::FieldHint hint = Scene::FieldHint::None;
        std::size_t axis = 0;
        double shownValue = 0.0;
        float sliderMin = 0.0f;
        float sliderMax = 0.0f;
        std::vector<Scene::FieldValue> options;
    };

    octogui::NodeHandle content{};
    octogui::NodeHandle generatedContent{};
    std::vector<Binding> bindings;
    std::vector<std::string> componentNames;
    std::vector<std::string> availableComponents;
    std::uint64_t boundGeneration{};
    bool boundPlaying = false;
    std::optional<Scene::EntityId> selectedEntity;
    std::optional<Scene::EntityId> builtEntity;
    octogui::NodeHandle addComponentCombo{};
    octogui::NodeHandle addComponentButton{};

    struct SectionBinding
    {
        ComponentSection section{};
        std::string component;
    };

    std::vector<SectionBinding> sections;
    std::vector<std::string> collapsedComponents;
    const EditorThemeSpec *themeSpec = &editorThemeSpec(EditorThemeId::Dark);

    struct RemoveBinding
    {
        octogui::NodeHandle button{};
        std::string component;
    };
    struct ResetBinding
    {
        octogui::NodeHandle button{};
        octogui::NodeHandle icon{};
        std::string component;
        std::string field;
        Scene::FieldValue defaultValue{};
    };

    std::vector<ResetBinding> resetBindings;
    std::vector<RemoveBinding> removeBindings;
    std::vector<octogui::NodeHandle> labelNodes;
    octogui::NodeHandle entityNameLabel{};
    float labelWidth = 96.0f;
    bool initialized = false;

    Assets::AssetId assetOpenRequest{};

    void resetContent(octogui::Context &ctx);
    void rebuild(octogui::Context &ctx, Engine &engine, Scene::Scene *scene);
    void processEvents(octogui::Context &ctx,
                       Engine &engine,
                       Scribe::Session &session,
                       std::span<const octogui::UIEvent> events,
                       bool assetsChanged);
    void refreshAssetChoices(octogui::Context &ctx, Engine &engine);
    void syncTransform(octogui::Context &ctx, Engine &engine, Scribe::Session &session);
    void refreshValues(octogui::Context &ctx, Engine &engine);
};
} // namespace Cthulhu::Editor
