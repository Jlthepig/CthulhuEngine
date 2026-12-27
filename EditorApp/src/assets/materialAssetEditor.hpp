#pragma once

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "assetEditor.hpp"
#include "editorPanels.hpp"
#include "materialAsset.hpp"
#include "materialPreviewRenderer.hpp"

namespace Cthulhu::Editor
{
class MaterialAssetEditor final : public AssetEditor
{
  public:
    MaterialAssetEditor(Assets::AssetId id, std::string_view resourcePath);

    ~MaterialAssetEditor() override;

    void renderViewport(const EditorUi &ui, Engine &engine, int fbWidth, int fbHeight) override;

    [[nodiscard]] Assets::AssetId assetId() const noexcept override
    {
        return id;
    }

    [[nodiscard]] Assets::AssetType assetType() const noexcept override
    {
        return Assets::AssetType::Material;
    }

    [[nodiscard]] std::string_view assetPath() const noexcept override
    {
        return path;
    }

    [[nodiscard]] std::string_view title() const noexcept override
    {
        return titleText;
    }

    bool load(Engine &engine, std::string &error) override;
    void build(octogui::Context &ctx, octogui::NodeHandle parent) override;
    void applyTheme(octogui::Context &ctx, const EditorThemeSpec &spec) override;
    void update(octogui::Context &ctx, Engine &engine, Scribe::Session &session, bool canEdit) override;

    [[nodiscard]] bool isDirty() const noexcept override
    {
        return draft != saved;
    }

    bool save(octogui::Context &ctx, Engine &engine, Scribe::Session &session, std::string &error) override;
    bool revert(octogui::Context &ctx, Engine &engine, std::string &error) override;
    void onAssetMoved(std::string_view newPath) override;

  private:
    struct WidgetNodeBinding
    {
        uint32_t dataId = 0;
        octogui::GraphNodeId widgetNode{};
        std::vector<octogui::GraphPinId> inputPins{};
        std::vector<octogui::GraphPinId> outputPins{};
    };

    void setPath(std::string_view newPath);
    void rebuildGraphWidget(octogui::Context &ctx);
    void syncGraphDataFromWidget(octogui::Context &ctx);
    void spawnNode(octogui::Context &ctx, Assets::MaterialNodeKind kind, octogui::Vec2 pos, Engine &engine);
    void recompileAndPreview(octogui::Context &ctx, Engine &engine);
    void refreshTextureChoices(octogui::Context &ctx, Engine &engine);
    void syncDetailsFromSelection(octogui::Context &ctx);
    void syncResetButtons(octogui::Context &ctx, bool canEdit);
    void syncDraftFromDetails(octogui::Context &ctx, Engine &engine);
    [[nodiscard]] Assets::MaterialGraphNode *findSelectedDataNode() noexcept;
    [[nodiscard]] bool isOutputPinConnected(uint32_t pinIndex) const noexcept;
    void refreshNodePreview(octogui::Context &ctx, const Assets::MaterialGraphNode &node);

    Assets::AssetId id{};
    std::string path;
    std::string titleText;

    Assets::MaterialAsset saved{};
    Assets::MaterialAsset draft{};

    uint32_t nextNodeDataId = 1;
    uint32_t selectedDataNodeId = 0;
    octogui::Vec2 contextMenuGraphPos{};
    bool syncingUi = false;
    bool lastCanEdit = true;

    std::vector<WidgetNodeBinding> bindings{};
    std::vector<std::string> textureChoices{};

    // Layout
    octogui::NodeHandle split{};
    octogui::NodeHandle graphPane{};
    octogui::NodeHandle toolbar{};
    octogui::NodeHandle addTexBtn{}, addScalarBtn{}, addColorBtn{}, addVec2Btn{}, addNormBtn{}, addMulBtn{}, resetViewBtn{};
    octogui::NodeHandle graphWidget{};

    // Right details panel
    octogui::NodeHandle detailsScroll{};
    ComponentSection surfaceSection{};
    ComponentSection manualSection{};
    ComponentSection nodeSection{};

    // Left live preview
    octogui::NodeHandle outerSplit{};
    octogui::NodeHandle previewPane{};
    octogui::NodeHandle previewBar{};
    octogui::NodeHandle sphereBtn{}, cubeBtn{}, planeBtn{};
    octogui::NodeHandle previewViewport{};

    MaterialPreviewRenderer previewRenderer{};
    PreviewShape previewShape = PreviewShape::Sphere;
    float previewYaw = 0.55f;
    float previewPitch = 0.25f;
    float previewDistance = 2.6f;
    bool orbitingPreview = false;
    octogui::Vec2 lastOrbitMouse{};

    // Surface controls
    octogui::NodeHandle alphaModeCombo{};
    octogui::NodeHandle alphaCutoffInput{};
    octogui::NodeHandle doubleSidedCheck{};

    // Manual fallback controls (for unwired Output pins)
    std::array<octogui::NodeHandle, 4> baseColorInputs{};
    octogui::NodeHandle metallicInput{};
    octogui::NodeHandle roughnessInput{};
    octogui::NodeHandle aoStrengthInput{};
    octogui::NodeHandle normalStrengthInput{};
    std::array<octogui::NodeHandle, 3> emissiveColorInputs{};
    octogui::NodeHandle emissiveIntensityInput{};
    std::array<octogui::NodeHandle, 2> uvTilingInputs{};
    std::array<IconButton, 11> resetButtons{};

    // Selected node controls
    octogui::NodeHandle nodeNameRow{}, nodeNameInput{};
    octogui::NodeHandle nodeTexRow{}, nodeTexCombo{};
    octogui::NodeHandle nodeScalarRow{}, nodeScalarInput{};
    octogui::NodeHandle nodeColorRow{};
    std::array<octogui::NodeHandle, 4> nodeColorInputs{};
    octogui::NodeHandle nodeVec2Row{};
    std::array<octogui::NodeHandle, 2> nodeVec2Inputs{};
    octogui::NodeHandle nodeDeleteBtn{};

    std::vector<octogui::NodeHandle> fieldLabels{};
};

[[nodiscard]] std::unique_ptr<AssetEditor> createMaterialAssetEditor(Assets::AssetId id, std::string_view resourcePath);
} // namespace Cthulhu::Editor