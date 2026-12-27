#include "materialAssetEditor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "assetRegistry.hpp"
#include "editorMetrics.hpp"
#include "engine.hpp"
#include "project.hpp"
#include "session.hpp"
#include "editorUi.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
namespace
{
constexpr u32 PinFloat = 1u << 0;
constexpr u32 PinVec2 = 1u << 1;
constexpr u32 PinColor = 1u << 2;
constexpr u32 PinNormal = 1u << 3;
constexpr u32 PinAnyNum = PinFloat | PinColor;

const Color ColFloat = Color::fromRGBA8(168, 224, 152);
const Color ColVec2 = Color::fromRGBA8(116, 206, 232);
const Color ColColor = Color::fromRGBA8(242, 204, 96);
const Color ColNormal = Color::fromRGBA8(130, 150, 255);
const Color ColR = Color::fromRGBA8(232, 96, 96);
const Color ColG = Color::fromRGBA8(102, 212, 118);
const Color ColB = Color::fromRGBA8(96, 156, 240);

const Color HdrTex = Color::fromRGBA8(48, 108, 168);
const Color HdrParam = Color::fromRGBA8(72, 134, 68);
const Color HdrUtil = Color::fromRGBA8(110, 82, 156);
const Color HdrOut = Color::fromRGBA8(146, 56, 62);

constexpr u64 MenuAddTex = 1;
constexpr u64 MenuAddScalar = 2;
constexpr u64 MenuAddColor = 3;
constexpr u64 MenuAddVec2 = 4;
constexpr u64 MenuAddNormalStr = 5;
constexpr u64 MenuAddMultiply = 6;

std::string formatFloat(float v)
{
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(v));
    return std::string(buf);
}

std::string formatVec2(glm::vec2 v)
{
    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "%.2f, %.2f", static_cast<double>(v.x), static_cast<double>(v.y));
    return std::string(buf);
}

std::string shortFileName(std::string_view resPath)
{
    if (resPath.empty())
        return "(None)";
    const std::size_t slash = resPath.find_last_of('/');
    return std::string(slash == std::string_view::npos ? resPath : resPath.substr(slash + 1));
}

NodeHandle addToolButton(Context &ctx, NodeHandle parent, std::string_view text, float width)
{
    const NodeHandle btn = ctx.createButton(parent, text);
    auto layout = ctx.layoutStyle(btn);
    layout.minSize = Vec2{width, ControlHeight};
    layout.preferredSize = Vec2{width, ControlHeight};
    layout.maxSize = Vec2{width, ControlHeight};
    styleGhostButton(ctx, btn);
    return btn;
}

NodeHandle addRow(Context &ctx, NodeHandle parent, std::string_view labelText, std::vector<NodeHandle> &labels)
{
    const NodeHandle row = ctx.createContainer(parent);
    auto layout = ctx.layoutStyle(row);
    layout.mode = LayoutMode::Horizontal;
    layout.verticalAlignment = Alignment::Center;
    layout.minSize = Vec2{0.0f, ControlHeight};
    layout.preferredSize = Vec2{0.0f, ControlHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    layout.gap = SpaceS;

    const NodeHandle lbl = ctx.createLabel(row, labelText);
    auto ll = ctx.layoutStyle(lbl);
    ll.minSize = Vec2{112.0f, ControlHeight};
    ll.preferredSize = Vec2{112.0f, ControlHeight};
    ll.maxSize = Vec2{112.0f, ControlHeight};
    ctx.setTextAlign(lbl, TextAlign::Start, TextAlign::Center);
    labels.push_back(lbl);
    return row;
}

NodeHandle addFloatBox(Context &ctx,
                       NodeHandle parent,
                       double value,
                       double minVal,
                       double maxVal,
                       double step,
                       const EditorThemeSpec &spec,
                       float minW = 54.0f)
{
    const NodeHandle input = ctx.createNumericInput(parent, value, NumericInputType::Float);
    ctx.setFontSlot(input, FontSlot::Monospace);
    ctx.setNumericRange(input, minVal, maxVal);
    ctx.setNumericStep(input, step);
    styleInputField(ctx, input, spec);
    auto layout = ctx.layoutStyle(input);
    layout.minSize = Vec2{minW, ControlHeight};
    layout.preferredSize = Vec2{0.0f, ControlHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    return input;
}

void updateSectionToggle(Context &ctx, ComponentSection &section)
{
    if (!ctx.isValid(section.toggleButton) || !ctx.isClicked(section.toggleButton))
        return;
    section.collapsed = !section.collapsed;
    ctx.setVisible(section.body, !section.collapsed);
    ctx.setIcon(section.chevronIcon, section.collapsed ? "chevron-right" : "chevron-down");
}
} // namespace

MaterialAssetEditor::MaterialAssetEditor(Assets::AssetId id, std::string_view resourcePath) : id(id)
{
    setPath(resourcePath);
}

MaterialAssetEditor::~MaterialAssetEditor()
{
    previewRenderer.shutdown();
}

void MaterialAssetEditor::renderViewport(const EditorUi &ui, Engine &engine, int , int fbHeight)
{
    const PixelRect pr = ui.pixelRect(previewViewport);
    if (pr.width <= 2 || pr.height <= 2)
        return;

    const int glY = fbHeight - (pr.y + pr.height);
    previewRenderer.render(draft, engine.getProject(), previewShape, previewYaw, previewPitch, previewDistance,
                           pr.x, glY, pr.width, pr.height);
}

void MaterialAssetEditor::setPath(std::string_view newPath)
{
    path.assign(newPath);
    const std::size_t slash = newPath.find_last_of('/');
    titleText.assign(slash == std::string_view::npos ? newPath : newPath.substr(slash + 1));
    if (titleText.empty())
        titleText = "Material";
}

bool MaterialAssetEditor::load(Engine &engine, std::string &error)
{
    const auto *project = engine.getProject();
    if (!project)
    {
        error = "No active project.";
        return false;
    }

    const auto *record = engine.getAssetManager().getRegistry().findById(id);
    if (!record || record->type != Assets::AssetType::Material)
    {
        error = "Material asset record not found.";
        return false;
    }
    if (record->missing)
    {
        error = "Material file is missing.";
        return false;
    }

    setPath(record->path);
    const auto filePath = project->resolveResourcePath(record->path);
    if (!filePath)
    {
        error = "Material path is outside the project.";
        return false;
    }

    auto loaded = Assets::loadMaterialAssetFile(*filePath);
    if (!loaded)
    {
        error = "Failed to load material asset from disk.";
        return false;
    }

    if (loaded->graph.empty())
    {
        loaded->graph = Assets::buildDefaultMaterialGraph(*loaded);
    }

    saved = *loaded;
    draft = *loaded;

    nextNodeDataId = 1;
    for (const auto &n : draft.graph.nodes)
        nextNodeDataId = std::max(nextNodeDataId, n.id + 1);
    return true;
}

void MaterialAssetEditor::build(Context &ctx, NodeHandle parent)
{
    const auto &spec = editorThemeSpec(EditorThemeId::Dark);

    auto parentLayout = ctx.layoutStyle(parent);
    parentLayout.mode = LayoutMode::Horizontal;
    parentLayout.verticalAlignment = Alignment::Stretch;
    parentLayout.padding = Padding{0.0f};
    parentLayout.gap = 0.0f;

        outerSplit = ctx.createSplitContainer(parent, SplitOrientation::Horizontal, 0.24f);
    auto outerLayout = ctx.layoutStyle(outerSplit);
    outerLayout.minSize = Vec2{0.0f, 0.0f};
    outerLayout.preferredSize = Vec2{0.0f, 0.0f};
    outerLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};
    ctx.setSplitMinimumSizes(outerSplit, 220.0f, 520.0f);
    ctx.style(outerSplit).all.background = Color::transparent();
    ctx.style(outerSplit).all.border = Color::transparent();

    // <<< Left 3D Material Preview < Sphere / Cube / Plane > >>>
    previewPane = ctx.splitFirstPane(outerSplit);
    auto ppLayout = ctx.layoutStyle(previewPane);
    ppLayout.mode = LayoutMode::Vertical;
    ppLayout.horizontalAlignment = Alignment::Stretch;
    ppLayout.padding = Padding{0.0f};
    ppLayout.gap = 0.0f;
    ctx.style(previewPane).all.background = Color::transparent();
    ctx.style(previewPane).all.border = Color::transparent();

    previewBar = ctx.createContainer(previewPane);
    auto pbLayout = ctx.layoutStyle(previewBar);
    pbLayout.mode = LayoutMode::Horizontal;
    pbLayout.verticalAlignment = Alignment::Center;
    pbLayout.padding = Padding{SpaceS, SpaceXs};
    pbLayout.gap = SpaceXs;
    pbLayout.minSize = Vec2{0.0f, 36.0f};
    pbLayout.preferredSize = Vec2{0.0f, 36.0f};
    pbLayout.maxSize = Vec2{InfiniteLayoutSize, 36.0f};

    sphereBtn = addToolButton(ctx, previewBar, "Sphere", 64.0f);
    cubeBtn = addToolButton(ctx, previewBar, "Cube", 56.0f);
    planeBtn = addToolButton(ctx, previewBar, "Plane", 58.0f);

    previewViewport = ctx.createContainer(previewPane);
    auto pvLayout = ctx.layoutStyle(previewViewport);
    pvLayout.minSize = Vec2{180.0f, 180.0f};
    pvLayout.preferredSize = Vec2{0.0f, 0.0f};
    pvLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};
    ctx.style(previewViewport).all.background = Color::transparent();
    ctx.style(previewViewport).all.border = Color::transparent();
    ctx.style(previewViewport).borderWidth = 0.0f;

    // Existing graph + details panel split lives in the right pane of outerSplit
    NodeHandle rightHost = ctx.splitSecondPane(outerSplit);
    auto rhLayout = ctx.layoutStyle(rightHost);
    rhLayout.mode = LayoutMode::Horizontal;
    rhLayout.verticalAlignment = Alignment::Stretch;
    rhLayout.padding = Padding{0.0f};
    rhLayout.gap = 0.0f;

    split = ctx.createSplitContainer(rightHost, SplitOrientation::Horizontal, 0.68f);
    
    auto splitLayout = ctx.layoutStyle(split);
    splitLayout.minSize = Vec2{0.0f, 0.0f};
    splitLayout.preferredSize = Vec2{0.0f, 0.0f};
    splitLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};
    ctx.setSplitMinimumSizes(split, 360.0f, 290.0f);

    // <<< Left/Center Graph Toolbar + NodeGraph >>>
    graphPane = ctx.splitFirstPane(split);
    auto gpLayout = ctx.layoutStyle(graphPane);
    gpLayout.mode = LayoutMode::Vertical;
    gpLayout.horizontalAlignment = Alignment::Stretch;
    gpLayout.padding = Padding{0.0f};
    gpLayout.gap = 0.0f;

    toolbar = ctx.createContainer(graphPane);
    auto tbLayout = ctx.layoutStyle(toolbar);
    tbLayout.mode = LayoutMode::Horizontal;
    tbLayout.verticalAlignment = Alignment::Center;
    tbLayout.padding = Padding{SpaceM, SpaceXs};
    tbLayout.gap = SpaceXs;
    tbLayout.minSize = Vec2{0.0f, 36.0f};
    tbLayout.preferredSize = Vec2{0.0f, 36.0f};
    tbLayout.maxSize = Vec2{InfiniteLayoutSize, 36.0f};

    addTexBtn = addToolButton(ctx, toolbar, "+ Texture", 86.0f);
    addScalarBtn = addToolButton(ctx, toolbar, "+ Scalar", 76.0f);
    addColorBtn = addToolButton(ctx, toolbar, "+ Color", 72.0f);
    addVec2Btn = addToolButton(ctx, toolbar, "+ Vec2", 68.0f);
    addNormBtn = addToolButton(ctx, toolbar, "+ Normal Str", 104.0f);
    addMulBtn = addToolButton(ctx, toolbar, "+ Multiply", 86.0f);
    resetViewBtn = addToolButton(ctx, toolbar, "Reset View", 90.0f);

    graphWidget = ctx.createNodeGraph(graphPane);
    auto gwLayout = ctx.layoutStyle(graphWidget);
    gwLayout.minSize = Vec2{200.0f, 200.0f};
    gwLayout.preferredSize = Vec2{0.0f, 0.0f};
    gwLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};

    // <<< Right Details Panel >>>
    detailsScroll = ctx.splitSecondPane(split);
    auto detLayout = ctx.layoutStyle(detailsScroll);
    detLayout.mode = LayoutMode::Vertical;
    detLayout.horizontalAlignment = Alignment::Stretch;
    detLayout.scrollY = true;
    detLayout.padding = Padding{SpaceM};
    detLayout.gap = SpaceM;

    // 1. Selected Node section
    nodeSection = createComponentSection(ctx, detailsScroll, "sliders", "Selected Node", false, spec);
    {
        nodeNameRow = addRow(ctx, nodeSection.body, "Name", fieldLabels);
        nodeNameInput = ctx.createTextInput(nodeNameRow, "");
        styleInputField(ctx, nodeNameInput, spec);
        ctx.layoutStyle(nodeNameInput).preferredSize = Vec2{0.0f, ControlHeight};
        ctx.layoutStyle(nodeNameInput).maxSize = Vec2{InfiniteLayoutSize, ControlHeight};

        nodeTexRow = addRow(ctx, nodeSection.body, "Texture", fieldLabels);
        nodeTexCombo = ctx.createComboBox(nodeTexRow, {"(None)"}, 0);
        styleInputField(ctx, nodeTexCombo, spec);
        ctx.layoutStyle(nodeTexCombo).preferredSize = Vec2{0.0f, ControlHeight};
        ctx.layoutStyle(nodeTexCombo).maxSize = Vec2{InfiniteLayoutSize, ControlHeight};

        nodeScalarRow = addRow(ctx, nodeSection.body, "Value", fieldLabels);
        nodeScalarInput = addFloatBox(ctx, nodeScalarRow, 0.5, -1000.0, 1000.0, 0.05, spec);

        nodeColorRow = addRow(ctx, nodeSection.body, "RGBA", fieldLabels);
        for (std::size_t i = 0; i < 4; ++i)
            nodeColorInputs[i] = addFloatBox(ctx, nodeColorRow, 1.0, 0.0, 10.0, 0.05, spec, 38.0f);

        nodeVec2Row = addRow(ctx, nodeSection.body, "UV (X, Y)", fieldLabels);
        for (std::size_t i = 0; i < 2; ++i)
            nodeVec2Inputs[i] = addFloatBox(ctx, nodeVec2Row, 1.0, 0.001, 1000.0, 0.1, spec, 54.0f);

        nodeDeleteBtn = ctx.createButton(nodeSection.body, "Delete Node");
        styleGhostButton(ctx, nodeDeleteBtn);
        ctx.layoutStyle(nodeDeleteBtn).minSize = Vec2{0.0f, ControlHeight};
        ctx.layoutStyle(nodeDeleteBtn).preferredSize = Vec2{0.0f, ControlHeight};
        ctx.layoutStyle(nodeDeleteBtn).maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    }

    // 2. Surface Properties section
    surfaceSection = createComponentSection(ctx, detailsScroll, "mesh", "Surface", false, spec);
    {
        const NodeHandle r1 = addRow(ctx, surfaceSection.body, "Alpha Mode", fieldLabels);
        alphaModeCombo = ctx.createComboBox(r1, {"Opaque", "Mask", "Blend"}, static_cast<i32>(draft.alphaMode));
        styleInputField(ctx, alphaModeCombo, spec);
        ctx.layoutStyle(alphaModeCombo).preferredSize = Vec2{0.0f, ControlHeight};
        ctx.layoutStyle(alphaModeCombo).maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
        resetButtons[0] = createResetButton(ctx, r1, spec);

        const NodeHandle r2 = addRow(ctx, surfaceSection.body, "Alpha Cutoff", fieldLabels);
        alphaCutoffInput = addFloatBox(ctx, r2, draft.alphaCutoff, 0.0, 1.0, 0.05, spec);
        resetButtons[1] = createResetButton(ctx, r2, spec);

        const NodeHandle r3 = addRow(ctx, surfaceSection.body, "Double Sided", fieldLabels);
        doubleSidedCheck = ctx.createCheckbox(r3, "", draft.doubleSided);
        resetButtons[2] = createResetButton(ctx, r3, spec);
    }

    // 3. Manual Fallbacks (used when Output pin is unconnected)
    manualSection = createComponentSection(ctx, detailsScroll, "tool", "Manual Defaults", false, spec);
    {
        const NodeHandle rBase = addRow(ctx, manualSection.body, "Base Color", fieldLabels);
        for (std::size_t i = 0; i < 4; ++i)
            baseColorInputs[i] = addFloatBox(ctx, rBase, draft.baseColorFactor[static_cast<int>(i)], 0.0, 10.0, 0.05, spec, 38.0f);
        resetButtons[3] = createResetButton(ctx, rBase, spec);

        const NodeHandle rMet = addRow(ctx, manualSection.body, "Metallic", fieldLabels);
        metallicInput = addFloatBox(ctx, rMet, draft.metallicFactor, 0.0, 1.0, 0.05, spec);
        resetButtons[4] = createResetButton(ctx, rMet, spec);

        const NodeHandle rRgh = addRow(ctx, manualSection.body, "Roughness", fieldLabels);
        roughnessInput = addFloatBox(ctx, rRgh, draft.roughnessFactor, 0.0, 1.0, 0.05, spec);
        resetButtons[5] = createResetButton(ctx, rRgh, spec);

        const NodeHandle rAo = addRow(ctx, manualSection.body, "AO Strength", fieldLabels);
        aoStrengthInput = addFloatBox(ctx, rAo, draft.aoStrength, 0.0, 1.0, 0.05, spec);
        resetButtons[6] = createResetButton(ctx, rAo, spec);

        const NodeHandle rNorm = addRow(ctx, manualSection.body, "Normal Strength", fieldLabels);
        normalStrengthInput = addFloatBox(ctx, rNorm, draft.normalStrength, 0.0, 10.0, 0.05, spec);
        resetButtons[7] = createResetButton(ctx, rNorm, spec);

        const NodeHandle rEm = addRow(ctx, manualSection.body, "Emissive RGB", fieldLabels);
        for (std::size_t i = 0; i < 3; ++i)
            emissiveColorInputs[i] = addFloatBox(ctx, rEm, draft.emissiveColor[static_cast<int>(i)], 0.0, 10.0, 0.05, spec, 44.0f);
        resetButtons[8] = createResetButton(ctx, rEm, spec);

        const NodeHandle rEmI = addRow(ctx, manualSection.body, "Emissive Power", fieldLabels);
        emissiveIntensityInput = addFloatBox(ctx, rEmI, draft.emissiveIntensity, 0.0, 100.0, 0.1, spec);
        resetButtons[9] = createResetButton(ctx, rEmI, spec);

        const NodeHandle rUv = addRow(ctx, manualSection.body, "UV Tiling", fieldLabels);
        uvTilingInputs[0] = addFloatBox(ctx, rUv, draft.uvTiling.x, 0.001, 1000.0, 0.1, spec, 54.0f);
        uvTilingInputs[1] = addFloatBox(ctx, rUv, draft.uvTiling.y, 0.001, 1000.0, 0.1, spec, 54.0f);
        resetButtons[10] = createResetButton(ctx, rUv, spec);
    }

    rebuildGraphWidget(ctx);
    syncDetailsFromSelection(ctx);
}

void MaterialAssetEditor::applyTheme(Context &ctx, const EditorThemeSpec &spec)
{
    styleComponentSection(ctx, nodeSection, spec);
    styleComponentSection(ctx, surfaceSection, spec);
    styleComponentSection(ctx, manualSection, spec);
    for (const auto &reset : resetButtons)
        styleResetButton(ctx, reset, spec);
    for (NodeHandle lbl : fieldLabels)
    {
        if (ctx.isValid(lbl))
            ctx.style(lbl).all.text = ctx.theme().textMuted;
    }

    ctx.style(outerSplit).all.background = Color::transparent();
    ctx.style(previewPane).all.background = Color::transparent();
    ctx.style(previewViewport).all.background = Color::transparent();
    ctx.style(previewBar).all.background = spec.panelBgSecondary;
}

void MaterialAssetEditor::refreshNodePreview(Context &ctx, const Assets::MaterialGraphNode &node)
{
    for (const auto &b : bindings)
    {
        if (b.dataId != node.id)
            continue;
        ctx.setGraphNodeTitle(graphWidget, b.widgetNode, node.name);
        switch (node.kind)
        {
            case Assets::MaterialNodeKind::Scalar:
            case Assets::MaterialNodeKind::NormalStrength:
                ctx.setGraphNodePreviewText(graphWidget, b.widgetNode, formatFloat(node.scalarValue));
                break;
            case Assets::MaterialNodeKind::Vec2:
                ctx.setGraphNodePreviewText(graphWidget, b.widgetNode, formatVec2(node.vec2Value));
                break;
            case Assets::MaterialNodeKind::Color:
                ctx.setGraphNodePreviewColor(graphWidget, b.widgetNode,
                                             Color{std::clamp(node.colorValue.r, 0.0f, 1.0f),
                                                   std::clamp(node.colorValue.g, 0.0f, 1.0f),
                                                   std::clamp(node.colorValue.b, 0.0f, 1.0f), 1.0f});
                break;
            case Assets::MaterialNodeKind::TextureSample:
                ctx.setGraphNodePreviewText(graphWidget, b.widgetNode, shortFileName(node.texturePath));
                break;
            default:
                break;
        }
        break;
    }
}

void MaterialAssetEditor::rebuildGraphWidget(Context &ctx)
{
    ctx.clearNodeGraph(graphWidget);
    ctx.setGraphView(graphWidget, Vec2{36.0f, 24.0f}, 0.92f);
    bindings.clear();

    std::unordered_map<uint32_t, std::size_t> idToBinding;

    for (const auto &n : draft.graph.nodes)
    {
        WidgetNodeBinding b{};
        b.dataId = n.id;

        switch (n.kind)
        {
            case Assets::MaterialNodeKind::Output:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "Kraken Material Output" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrOut, n.id);
                ctx.setGraphNodeWidth(graphWidget, b.widgetNode, 210.0f);
                ctx.setGraphNodeDeletable(graphWidget, b.widgetNode, false);
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Base Color", ColColor, PinColor, 0));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Metallic", ColFloat, PinFloat, 1));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Roughness", ColFloat, PinFloat, 2));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Ambient Occlusion", ColFloat, PinFloat, 3));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Normal", ColNormal, PinNormal, 4));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Emissive", ColColor, PinColor, 5));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "UV Tiling", ColVec2, PinVec2 | PinFloat, 6));
                break;

            case Assets::MaterialNodeKind::TextureSample:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "Texture Sample" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrTex, n.id);
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "RGB", ColColor, PinColor | PinNormal, 0));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "R", ColR, PinFloat, 1));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "G", ColG, PinFloat, 2));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "B", ColB, PinFloat, 3));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "A", ColFloat, PinFloat, 4));
                break;

            case Assets::MaterialNodeKind::Scalar:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "Scalar" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrParam, n.id);
                ctx.setGraphNodeWidth(graphWidget, b.widgetNode, 150.0f);
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "Value", ColFloat, PinFloat, 0));
                break;

            case Assets::MaterialNodeKind::Color:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "Color" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrParam, n.id);
                ctx.setGraphNodeWidth(graphWidget, b.widgetNode, 160.0f);
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "RGBA", ColColor, PinColor, 0));
                break;

            case Assets::MaterialNodeKind::Vec2:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "UV Tiling" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrParam, n.id);
                ctx.setGraphNodeWidth(graphWidget, b.widgetNode, 155.0f);
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "UV", ColVec2, PinVec2, 0));
                break;

            case Assets::MaterialNodeKind::NormalStrength:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "Normal Strength" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrUtil, n.id);
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Normal", ColNormal, PinNormal, 0));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "Strength", ColFloat, PinFloat, 1));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "Normal", ColNormal, PinNormal, 0));
                break;

            case Assets::MaterialNodeKind::Multiply:
                b.widgetNode = ctx.addGraphNode(graphWidget, n.name.empty() ? "Multiply" : n.name,
                                                Vec2{n.position.x, n.position.y}, HdrUtil, n.id);
                ctx.setGraphNodeWidth(graphWidget, b.widgetNode, 150.0f);
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "A", ColColor, PinAnyNum, 0));
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "B", ColColor, PinAnyNum, 1));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "Result", ColColor, PinAnyNum, 0));
                break;

            case Assets::MaterialNodeKind::Reroute:
                b.widgetNode = ctx.addGraphNode(graphWidget, "", Vec2{n.position.x, n.position.y}, ColColor, n.id);
                if (NodeGraphState *gs = ctx.tree().nodeGraphState(graphWidget);
                    gs && b.widgetNode.index < gs->nodes.size())
                {
                    gs->nodes[b.widgetNode.index].reroute = true;
                    gs->nodes[b.widgetNode.index].width = 20.0f;
                }
                b.inputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Input, "", ColColor, PinAnyNum | PinNormal | PinVec2, 0));
                b.outputPins.push_back(ctx.addGraphPin(graphWidget, b.widgetNode, GraphPinDirection::Output, "", ColColor, PinAnyNum | PinNormal | PinVec2, 0));
                break;
        }

        idToBinding.emplace(n.id, bindings.size());
        bindings.push_back(std::move(b));
        refreshNodePreview(ctx, n);
    }

    for (const auto &l : draft.graph.links)
    {
        const auto fromIt = idToBinding.find(l.fromNode);
        const auto toIt = idToBinding.find(l.toNode);
        if (fromIt == idToBinding.end() || toIt == idToBinding.end())
            continue;
        const auto &fb = bindings[fromIt->second];
        const auto &tb = bindings[toIt->second];
        if (l.fromPin < fb.outputPins.size() && l.toPin < tb.inputPins.size())
        {
            (void)ctx.addGraphLink(graphWidget, fb.outputPins[l.fromPin], tb.inputPins[l.toPin]);
        }
    }
}

void MaterialAssetEditor::syncGraphDataFromWidget(Context &ctx)
{
    NodeGraphState *gs = ctx.tree().nodeGraphState(graphWidget);
    if (!gs)
        return;

    std::unordered_map<u32, uint32_t> widgetIdxToDataId;
    std::vector<Assets::MaterialGraphNode> newNodes;

    for (const GraphNodeId wid : gs->drawOrder)
    {
        if (wid.index >= gs->nodes.size() || !gs->nodes[wid.index].alive)
            continue;
        auto &slot = gs->nodes[wid.index];

        uint32_t dataId = static_cast<uint32_t>(slot.userValue);
        if (dataId == 0)
        {
            dataId = nextNodeDataId++;
            slot.userValue = dataId;
        }
        widgetIdxToDataId.emplace(wid.index, dataId);

        Assets::MaterialGraphNode existing{};
        bool foundExisting = false;
        for (const auto &old : draft.graph.nodes)
        {
            if (old.id == dataId)
            {
                existing = old;
                foundExisting = true;
                break;
            }
        }

        if (!foundExisting)
        {
            existing.id = dataId;
            existing.kind = slot.reroute ? Assets::MaterialNodeKind::Reroute : Assets::MaterialNodeKind::Scalar;
            existing.name = slot.title;
        }
        existing.position = glm::vec2(slot.position.x, slot.position.y);
        newNodes.push_back(std::move(existing));
    }

    std::vector<Assets::MaterialGraphLink> newLinks;
    for (const auto &link : gs->links)
    {
        if (!link.alive)
            continue;
        if (link.fromPin.index >= gs->pins.size() || link.toPin.index >= gs->pins.size())
            continue;
        const auto &fp = gs->pins[link.fromPin.index];
        const auto &tp = gs->pins[link.toPin.index];
        const auto fIt = widgetIdxToDataId.find(fp.node.index);
        const auto tIt = widgetIdxToDataId.find(tp.node.index);
        if (fIt == widgetIdxToDataId.end() || tIt == widgetIdxToDataId.end())
            continue;
        newLinks.push_back({fIt->second, static_cast<uint32_t>(fp.userValue), tIt->second,
                            static_cast<uint32_t>(tp.userValue)});
    }

    draft.graph.nodes = std::move(newNodes);
    draft.graph.links = std::move(newLinks);
}

void MaterialAssetEditor::spawnNode(Context &ctx, Assets::MaterialNodeKind kind, Vec2 pos, Engine &engine)
{
    Assets::MaterialGraphNode node{};
    node.id = nextNodeDataId++;
    node.kind = kind;
    node.position = glm::vec2(pos.x, pos.y);
    switch (kind)
    {
        case Assets::MaterialNodeKind::TextureSample:
            node.name = "Texture Sample";
            break;
        case Assets::MaterialNodeKind::Scalar:
            node.name = "Scalar";
            node.scalarValue = 0.5f;
            break;
        case Assets::MaterialNodeKind::Color:
            node.name = "Color";
            node.colorValue = glm::vec4(1.0f);
            break;
        case Assets::MaterialNodeKind::Vec2:
            node.name = "UV Tiling";
            node.vec2Value = glm::vec2(1.0f, 1.0f);
            break;
        case Assets::MaterialNodeKind::NormalStrength:
            node.name = "Normal Strength";
            node.scalarValue = 1.0f;
            break;
        case Assets::MaterialNodeKind::Multiply:
            node.name = "Multiply";
            break;
        default:
            break;
    }

    draft.graph.nodes.push_back(node);
    selectedDataNodeId = node.id;
    rebuildGraphWidget(ctx);
    for (const auto &b : bindings)
    {
        if (b.dataId == selectedDataNodeId)
        {
            ctx.setGraphSelectedNode(graphWidget, b.widgetNode);
            break;
        }
    }
    recompileAndPreview(ctx, engine);
}

void MaterialAssetEditor::recompileAndPreview(Context &ctx, Engine &engine)
{
    Assets::compileMaterialGraph(draft);
    engine.getAssetManager().previewMaterialAsset(id, draft);
    syncDetailsFromSelection(ctx);
}

void MaterialAssetEditor::refreshTextureChoices(Context &ctx, Engine &engine)
{
    std::vector<std::string> nextChoices{"(None)"};
    for (const auto &rec : engine.getAssetManager().getRegistry().getRecords())
    {
        if (!rec.missing && rec.type == Assets::AssetType::Texture)
            nextChoices.push_back(rec.path);
    }
    std::sort(nextChoices.begin() + 1, nextChoices.end());
    if (nextChoices != textureChoices)
    {
        textureChoices = std::move(nextChoices);
        ctx.setComboBoxItems(nodeTexCombo, textureChoices);
    }
}

Assets::MaterialGraphNode *MaterialAssetEditor::findSelectedDataNode() noexcept
{
    for (auto &n : draft.graph.nodes)
    {
        if (n.id == selectedDataNodeId)
            return &n;
    }
    return nullptr;
}

bool MaterialAssetEditor::isOutputPinConnected(uint32_t pinIndex) const noexcept
{
    uint32_t outId = 0;
    for (const auto &n : draft.graph.nodes)
    {
        if (n.kind == Assets::MaterialNodeKind::Output)
        {
            outId = n.id;
            break;
        }
    }
    if (outId == 0)
        return false;
    for (const auto &l : draft.graph.links)
    {
        if (l.toNode == outId && l.toPin == pinIndex)
            return true;
    }
    return false;
}

void MaterialAssetEditor::syncDetailsFromSelection(Context &ctx)
{
    syncingUi = true;

    // Surface properties
    ctx.setComboBoxSelectedIndex(alphaModeCombo, static_cast<i32>(draft.alphaMode));
    ctx.setEnabled(alphaModeCombo, lastCanEdit);
    ctx.setNumericValue(alphaCutoffInput, draft.alphaCutoff);
    ctx.setEnabled(alphaCutoffInput, lastCanEdit);
    ctx.setChecked(doubleSidedCheck, draft.doubleSided);
    ctx.setEnabled(doubleSidedCheck, lastCanEdit);

    // Manual fallbacks (disable controls whose Output pin is driven by a wire)
    const bool baseDriven = isOutputPinConnected(0);
    const bool metDriven = isOutputPinConnected(1);
    const bool rghDriven = isOutputPinConnected(2);
    const bool aoDriven = isOutputPinConnected(3);
    const bool normDriven = isOutputPinConnected(4);
    const bool emDriven = isOutputPinConnected(5);
    const bool uvDriven = isOutputPinConnected(6);

    for (std::size_t i = 0; i < 4; ++i)
    {
        ctx.setNumericValue(baseColorInputs[i], draft.baseColorFactor[static_cast<int>(i)]);
        ctx.setEnabled(baseColorInputs[i], lastCanEdit && !baseDriven);
    }
    ctx.setNumericValue(metallicInput, draft.metallicFactor);
    ctx.setEnabled(metallicInput, lastCanEdit && !metDriven);
    ctx.setNumericValue(roughnessInput, draft.roughnessFactor);
    ctx.setEnabled(roughnessInput, lastCanEdit && !rghDriven);
    ctx.setNumericValue(aoStrengthInput, draft.aoStrength);
    ctx.setEnabled(aoStrengthInput, lastCanEdit && !aoDriven);
    ctx.setNumericValue(normalStrengthInput, draft.normalStrength);
    ctx.setEnabled(normalStrengthInput, lastCanEdit && !normDriven);
    for (std::size_t i = 0; i < 3; ++i)
    {
        ctx.setNumericValue(emissiveColorInputs[i], draft.emissiveColor[static_cast<int>(i)]);
        ctx.setEnabled(emissiveColorInputs[i], lastCanEdit && !emDriven);
    }
    ctx.setNumericValue(emissiveIntensityInput, draft.emissiveIntensity);
    ctx.setEnabled(emissiveIntensityInput, lastCanEdit && !emDriven);
    ctx.setNumericValue(uvTilingInputs[0], draft.uvTiling.x);
    ctx.setNumericValue(uvTilingInputs[1], draft.uvTiling.y);
    ctx.setEnabled(uvTilingInputs[0], lastCanEdit && !uvDriven);
    ctx.setEnabled(uvTilingInputs[1], lastCanEdit && !uvDriven);

    // Selected Node section
    const Assets::MaterialGraphNode *sel = findSelectedDataNode();
    const bool showNode = sel && sel->kind != Assets::MaterialNodeKind::Output &&
                          sel->kind != Assets::MaterialNodeKind::Reroute;
    ctx.setVisible(nodeSection.card, showNode);
    if (showNode)
    {
        ctx.setText(nodeNameInput, sel->name);
        ctx.setEnabled(nodeNameInput, lastCanEdit);
        ctx.setEnabled(nodeTexCombo, lastCanEdit);
        ctx.setEnabled(nodeScalarInput, lastCanEdit);
        for (std::size_t i = 0; i < 4; ++i)
            ctx.setEnabled(nodeColorInputs[i], lastCanEdit);
        for (std::size_t i = 0; i < 2; ++i)
            ctx.setEnabled(nodeVec2Inputs[i], lastCanEdit);

        ctx.setVisible(nodeTexRow, sel->kind == Assets::MaterialNodeKind::TextureSample);
        ctx.setVisible(nodeScalarRow, sel->kind == Assets::MaterialNodeKind::Scalar ||
                                          sel->kind == Assets::MaterialNodeKind::NormalStrength);
        ctx.setVisible(nodeColorRow, sel->kind == Assets::MaterialNodeKind::Color);
        ctx.setVisible(nodeVec2Row, sel->kind == Assets::MaterialNodeKind::Vec2);

        if (sel->kind == Assets::MaterialNodeKind::TextureSample)
        {
            i32 idx = 0;
            for (std::size_t i = 1; i < textureChoices.size(); ++i)
            {
                if (textureChoices[i] == sel->texturePath)
                {
                    idx = static_cast<i32>(i);
                    break;
                }
            }
            ctx.setComboBoxSelectedIndex(nodeTexCombo, idx);
        }
        else if (sel->kind == Assets::MaterialNodeKind::Scalar ||
                 sel->kind == Assets::MaterialNodeKind::NormalStrength)
        {
            ctx.setNumericValue(nodeScalarInput, sel->scalarValue);
        }
        else if (sel->kind == Assets::MaterialNodeKind::Color)
        {
            for (std::size_t i = 0; i < 4; ++i)
            {
                ctx.setNumericValue(nodeColorInputs[i], sel->colorValue[static_cast<int>(i)]);
            }
        }
        else if (sel->kind == Assets::MaterialNodeKind::Vec2)
        {
            ctx.setNumericValue(nodeVec2Inputs[0], sel->vec2Value.x);
            ctx.setNumericValue(nodeVec2Inputs[1], sel->vec2Value.y);
        }
    }

    syncingUi = false;
}

void MaterialAssetEditor::syncResetButtons(Context &ctx, bool canEdit)
{
    const Assets::MaterialAsset defaults{};
    const auto vec4Diff = [](const glm::vec4 &a, const glm::vec4 &b) {
        return glm::length(a - b) > 1e-4f;
    };
    const auto vec3Diff = [](const glm::vec3 &a, const glm::vec3 &b) {
        return glm::length(a - b) > 1e-4f;
    };
    const auto vec2Diff = [](const glm::vec2 &a, const glm::vec2 &b) {
        return glm::length(a - b) > 1e-4f;
    };
    const std::array<bool, 11> modified{
        draft.alphaMode != defaults.alphaMode,
        std::fabs(draft.alphaCutoff - defaults.alphaCutoff) > 1e-4f,
        draft.doubleSided != defaults.doubleSided,
        !isOutputPinConnected(0) && vec4Diff(draft.baseColorFactor, defaults.baseColorFactor),
        !isOutputPinConnected(1) && std::fabs(draft.metallicFactor - defaults.metallicFactor) > 1e-4f,
        !isOutputPinConnected(2) && std::fabs(draft.roughnessFactor - defaults.roughnessFactor) > 1e-4f,
        !isOutputPinConnected(3) && std::fabs(draft.aoStrength - defaults.aoStrength) > 1e-4f,
        !isOutputPinConnected(4) && std::fabs(draft.normalStrength - defaults.normalStrength) > 1e-4f,
        !isOutputPinConnected(5) && vec3Diff(draft.emissiveColor, defaults.emissiveColor),
        !isOutputPinConnected(5) && std::fabs(draft.emissiveIntensity - defaults.emissiveIntensity) > 1e-4f,
        !isOutputPinConnected(6) && vec2Diff(draft.uvTiling, defaults.uvTiling),
    };

    for (std::size_t i = 0; i < resetButtons.size(); ++i)
    {
        if (!ctx.isValid(resetButtons[i].button))
            continue;
        ctx.setVisible(resetButtons[i].button, canEdit && modified[i]);
        ctx.setEnabled(resetButtons[i].button, canEdit);
    }
}

void MaterialAssetEditor::syncDraftFromDetails(Context &ctx, Engine &engine)
{
    if (syncingUi)
        return;

    bool changed = false;

    const auto nextAlpha = static_cast<Rendering::AlphaMode>(std::clamp(ctx.comboBoxSelectedIndex(alphaModeCombo), 0, 2));
    if (draft.alphaMode != nextAlpha)
    {
        draft.alphaMode = nextAlpha;
        changed = true;
    }
    const float nextCut = std::clamp(static_cast<float>(ctx.numericValue(alphaCutoffInput)), 0.0f, 1.0f);
    if (std::fabs(draft.alphaCutoff - nextCut) > 1e-5f)
    {
        draft.alphaCutoff = nextCut;
        changed = true;
    }
    if (draft.doubleSided != ctx.isChecked(doubleSidedCheck))
    {
        draft.doubleSided = ctx.isChecked(doubleSidedCheck);
        changed = true;
    }

    // Manual fallbacks (only apply when unconnected)
    if (!isOutputPinConnected(0))
    {
        glm::vec4 c{};
        for (std::size_t i = 0; i < 4; ++i)
            c[static_cast<int>(i)] = static_cast<float>(ctx.numericValue(baseColorInputs[i]));
        c.a = std::clamp(c.a, 0.0f, 1.0f);
        if (c != draft.baseColorFactor)
        {
            draft.baseColorFactor = c;
            changed = true;
        }
    }
    if (!isOutputPinConnected(1))
    {
        const float v = std::clamp(static_cast<float>(ctx.numericValue(metallicInput)), 0.0f, 1.0f);
        if (std::fabs(v - draft.metallicFactor) > 1e-5f)
        {
            draft.metallicFactor = v;
            changed = true;
        }
    }
    if (!isOutputPinConnected(2))
    {
        const float v = std::clamp(static_cast<float>(ctx.numericValue(roughnessInput)), 0.0f, 1.0f);
        if (std::fabs(v - draft.roughnessFactor) > 1e-5f)
        {
            draft.roughnessFactor = v;
            changed = true;
        }
    }
    if (!isOutputPinConnected(3))
    {
        const float v = std::clamp(static_cast<float>(ctx.numericValue(aoStrengthInput)), 0.0f, 1.0f);
        if (std::fabs(v - draft.aoStrength) > 1e-5f)
        {
            draft.aoStrength = v;
            changed = true;
        }
    }
    if (!isOutputPinConnected(4))
    {
        const float v = std::max(0.0f, static_cast<float>(ctx.numericValue(normalStrengthInput)));
        if (std::fabs(v - draft.normalStrength) > 1e-5f)
        {
            draft.normalStrength = v;
            changed = true;
        }
    }
    if (!isOutputPinConnected(5))
    {
        glm::vec3 ec{};
        for (std::size_t i = 0; i < 3; ++i)
            ec[static_cast<int>(i)] = std::max(0.0f, static_cast<float>(ctx.numericValue(emissiveColorInputs[i])));
        const float ei = std::max(0.0f, static_cast<float>(ctx.numericValue(emissiveIntensityInput)));
        if (ec != draft.emissiveColor || std::fabs(ei - draft.emissiveIntensity) > 1e-5f)
        {
            draft.emissiveColor = ec;
            draft.emissiveIntensity = ei;
            changed = true;
        }
    }
    if (!isOutputPinConnected(6))
    {
        const glm::vec2 uv(std::max(0.001f, static_cast<float>(ctx.numericValue(uvTilingInputs[0]))),
                           std::max(0.001f, static_cast<float>(ctx.numericValue(uvTilingInputs[1]))));
        if (uv != draft.uvTiling)
        {
            draft.uvTiling = uv;
            changed = true;
        }
    }

    // Selected node edits
    if (Assets::MaterialGraphNode *sel = findSelectedDataNode();
        sel && sel->kind != Assets::MaterialNodeKind::Output && sel->kind != Assets::MaterialNodeKind::Reroute)
    {
        bool nodeChanged = false;
        const std::string newName(ctx.text(nodeNameInput));
        if (newName != sel->name)
        {
            sel->name = newName;
            nodeChanged = true;
        }
        if (sel->kind == Assets::MaterialNodeKind::TextureSample)
        {
            const i32 idx = ctx.comboBoxSelectedIndex(nodeTexCombo);
            const std::string chosen =
                (idx > 0 && static_cast<std::size_t>(idx) < textureChoices.size()) ? textureChoices[static_cast<std::size_t>(idx)] : "";
            if (chosen != sel->texturePath)
            {
                sel->texturePath = chosen;
                nodeChanged = true;
            }
        }
        else if (sel->kind == Assets::MaterialNodeKind::Scalar ||
                 sel->kind == Assets::MaterialNodeKind::NormalStrength)
        {
            const float v = static_cast<float>(ctx.numericValue(nodeScalarInput));
            if (std::fabs(v - sel->scalarValue) > 1e-5f)
            {
                sel->scalarValue = v;
                nodeChanged = true;
            }
        }
        else if (sel->kind == Assets::MaterialNodeKind::Color)
        {
            glm::vec4 c{};
            for (std::size_t i = 0; i < 4; ++i)
                c[static_cast<int>(i)] = static_cast<float>(ctx.numericValue(nodeColorInputs[i]));
            c.a = std::clamp(c.a, 0.0f, 1.0f);
            if (c != sel->colorValue)
            {
                sel->colorValue = c;
                nodeChanged = true;
            }
        }
        else if (sel->kind == Assets::MaterialNodeKind::Vec2)
        {
            const glm::vec2 uv(std::max(0.001f, static_cast<float>(ctx.numericValue(nodeVec2Inputs[0]))),
                               std::max(0.001f, static_cast<float>(ctx.numericValue(nodeVec2Inputs[1]))));
            if (uv != sel->vec2Value)
            {
                sel->vec2Value = uv;
                nodeChanged = true;
            }
        }

        if (nodeChanged)
        {
            refreshNodePreview(ctx, *sel);
            changed = true;
        }
    }

    if (changed)
    {
        Assets::compileMaterialGraph(draft);
        engine.getAssetManager().previewMaterialAsset(id, draft);
    }
}

void MaterialAssetEditor::update(Context &ctx, Engine &engine, Scribe::Session &, bool canEdit)
{
    refreshTextureChoices(ctx, engine);
    if (lastCanEdit != canEdit)
    {
        lastCanEdit = canEdit;
        syncDetailsFromSelection(ctx);
    }

    updateSectionToggle(ctx, nodeSection);
    updateSectionToggle(ctx, surfaceSection);
    updateSectionToggle(ctx, manualSection);
    syncResetButtons(ctx, canEdit);

    ctx.setEnabled(graphWidget, canEdit);
    ctx.setEnabled(addTexBtn, canEdit);
    ctx.setEnabled(addScalarBtn, canEdit);
    ctx.setEnabled(addColorBtn, canEdit);
    ctx.setEnabled(addVec2Btn, canEdit);
    ctx.setEnabled(addNormBtn, canEdit);
    ctx.setEnabled(addMulBtn, canEdit);
    ctx.setEnabled(nodeDeleteBtn, canEdit);

    if (ctx.isClicked(resetViewBtn))
        ctx.setGraphView(graphWidget, Vec2{36.0f, 24.0f}, 0.92f);

    if (canEdit)
    {
        const Assets::MaterialAsset defaults{};
        for (std::size_t i = 0; i < resetButtons.size(); ++i)
        {
            if (!ctx.isEnabled(resetButtons[i].button))
                continue;
            if (!ctx.isClicked(resetButtons[i].button))
                continue;

            switch (i)
            {
                case 0: draft.alphaMode = defaults.alphaMode; break;
                case 1: draft.alphaCutoff = defaults.alphaCutoff; break;
                case 2: draft.doubleSided = defaults.doubleSided; break;
                case 3: draft.baseColorFactor = defaults.baseColorFactor; break;
                case 4: draft.metallicFactor = defaults.metallicFactor; break;
                case 5: draft.roughnessFactor = defaults.roughnessFactor; break;
                case 6: draft.aoStrength = defaults.aoStrength; break;
                case 7: draft.normalStrength = defaults.normalStrength; break;
                case 8: draft.emissiveColor = defaults.emissiveColor; break;
                case 9: draft.emissiveIntensity = defaults.emissiveIntensity; break;
                case 10: draft.uvTiling = defaults.uvTiling; break;
            }
            syncDetailsFromSelection(ctx);
            recompileAndPreview(ctx, engine);
            syncResetButtons(ctx, canEdit);
            return;
        }

        if (ctx.isClicked(addTexBtn))
            spawnNode(ctx, Assets::MaterialNodeKind::TextureSample, Vec2{120.0f, 120.0f}, engine);
        else if (ctx.isClicked(addScalarBtn))
            spawnNode(ctx, Assets::MaterialNodeKind::Scalar, Vec2{140.0f, 140.0f}, engine);
        else if (ctx.isClicked(addColorBtn))
            spawnNode(ctx, Assets::MaterialNodeKind::Color, Vec2{140.0f, 160.0f}, engine);
        else if (ctx.isClicked(addVec2Btn))
            spawnNode(ctx, Assets::MaterialNodeKind::Vec2, Vec2{160.0f, 180.0f}, engine);
        else if (ctx.isClicked(addNormBtn))
            spawnNode(ctx, Assets::MaterialNodeKind::NormalStrength, Vec2{260.0f, 200.0f}, engine);
        else if (ctx.isClicked(addMulBtn))
            spawnNode(ctx, Assets::MaterialNodeKind::Multiply, Vec2{260.0f, 120.0f}, engine);

        if (ctx.isClicked(nodeDeleteBtn) && selectedDataNodeId != 0)
        {
            for (const auto &b : bindings)
            {
                if (b.dataId == selectedDataNodeId)
                {
                    (void)ctx.removeGraphNode(graphWidget, b.widgetNode);
                    selectedDataNodeId = 0;
                    syncGraphDataFromWidget(ctx);
                    recompileAndPreview(ctx, engine);
                    break;
                }
            }
        }

        ContextMenuSelection choice{};
        if (ctx.pollContextMenuSelection(choice) && choice.owner == graphWidget)
        {
            switch (choice.action)
            {
                case MenuAddTex:
                    spawnNode(ctx, Assets::MaterialNodeKind::TextureSample, contextMenuGraphPos, engine);
                    break;
                case MenuAddScalar:
                    spawnNode(ctx, Assets::MaterialNodeKind::Scalar, contextMenuGraphPos, engine);
                    break;
                case MenuAddColor:
                    spawnNode(ctx, Assets::MaterialNodeKind::Color, contextMenuGraphPos, engine);
                    break;
                case MenuAddVec2:
                    spawnNode(ctx, Assets::MaterialNodeKind::Vec2, contextMenuGraphPos, engine);
                    break;
                case MenuAddNormalStr:
                    spawnNode(ctx, Assets::MaterialNodeKind::NormalStrength, contextMenuGraphPos, engine);
                    break;
                case MenuAddMultiply:
                    spawnNode(ctx, Assets::MaterialNodeKind::Multiply, contextMenuGraphPos, engine);
                    break;
                default:
                    break;
            }
        }
    }

    if (ctx.isClicked(sphereBtn)) previewShape = PreviewShape::Sphere;
    if (ctx.isClicked(cubeBtn))   previewShape = PreviewShape::Cube;
    if (ctx.isClicked(planeBtn))  previewShape = PreviewShape::Plane;

    const Rect pvRect = ctx.visibleRect(previewViewport);
    const Vec2 mouse = ctx.input().mouse.position;
    const bool overPreview = !pvRect.isEmpty() && pvRect.contains(mouse) && !ctx.contextMenuOwnsInput();

    if (overPreview && ctx.input().mouse.pressed(MouseButton::Left))
    {
        orbitingPreview = true;
        lastOrbitMouse = mouse;
    }
    if (orbitingPreview)
    {
        if (ctx.input().mouse.isDown(MouseButton::Left))
        {
            const Vec2 delta{mouse.x - lastOrbitMouse.x, mouse.y - lastOrbitMouse.y};
            lastOrbitMouse = mouse;
            previewYaw -= delta.x * 0.01f;
            previewPitch = std::clamp(previewPitch + delta.y * 0.01f, -1.45f, 1.45f);
        }
        else
        {
            orbitingPreview = false;
        }
    }
    if (overPreview && ctx.input().mouse.wheel.y != 0.0f)
    {
        previewDistance = std::clamp(previewDistance - ctx.input().mouse.wheel.y * 0.25f, 1.35f, 5.5f);
    }
    if (overPreview && ctx.input().mouse.pressed(MouseButton::Right))
    {
        previewYaw = 0.55f;
        previewPitch = 0.25f;
        previewDistance = 2.6f;
    }

    bool graphDirty = false;
    GraphEvent ev{};
    while (ctx.pollGraphEvent(graphWidget, ev))
    {
        switch (ev.type)
        {
            case GraphEventType::NodeSelected: {
                selectedDataNodeId = 0;
                if (ev.node)
                {
                    if (const NodeGraphState *gs = ctx.tree().nodeGraphState(graphWidget);
                        gs && ev.node.index < gs->nodes.size() && gs->nodes[ev.node.index].alive)
                    {
                        selectedDataNodeId = static_cast<uint32_t>(gs->nodes[ev.node.index].userValue);
                    }
                }
                syncDetailsFromSelection(ctx);
                break;
            }
            case GraphEventType::NodeMoved:
            case GraphEventType::LinkCreated:
            case GraphEventType::LinkRemoved:
                graphDirty = true;
                break;
            case GraphEventType::NodeDeleteRequested:
                if (canEdit && ev.node)
                {
                    (void)ctx.removeGraphNode(graphWidget, ev.node);
                    selectedDataNodeId = 0;
                    graphDirty = true;
                }
                break;
            case GraphEventType::ContextMenuRequested:
                if (canEdit)
                {
                    contextMenuGraphPos = ev.position;
                    const ContextMenuItem items[] = {
                        {MenuAddTex, "Add Texture Sample", true},
                        {MenuAddScalar, "Add Scalar", true},
                        {MenuAddColor, "Add Color", true},
                        {MenuAddVec2, "Add UV Tiling (Vec2)", true},
                        {MenuAddNormalStr, "Add Normal Strength", true},
                        {MenuAddMultiply, "Add Multiply", true},
                    };
                    (void)ctx.openContextMenu(graphWidget, ev.screenPosition, items);
                }
                break;
            case GraphEventType::None:
                break;
        }
    }

    if (graphDirty)
    {
        syncGraphDataFromWidget(ctx);
        recompileAndPreview(ctx, engine);
    }

    if (canEdit)
    {
        syncDraftFromDetails(ctx, engine);
    }
    syncResetButtons(ctx, canEdit);
}

bool MaterialAssetEditor::save(Context &ctx, Engine &, Scribe::Session &session, std::string &error)
{
    syncGraphDataFromWidget(ctx);
    Assets::compileMaterialGraph(draft);

    if (!Assets::isValidMaterialAsset(draft))
    {
        error = "Material has out-of-range values.";
        return false;
    }

    const auto res = session.saveMaterialAsset(id, draft);
    if (!res.ok())
    {
        error = res.error;
        return false;
    }

    saved = draft;
    return true;
}

bool MaterialAssetEditor::revert(Context &ctx, Engine &engine, std::string &error)
{
    if (!load(engine, error))
        return false;
    selectedDataNodeId = 0;
    rebuildGraphWidget(ctx);
    recompileAndPreview(ctx, engine);
    return true;
}

void MaterialAssetEditor::onAssetMoved(std::string_view newPath)
{
    setPath(newPath);
}

std::unique_ptr<AssetEditor> createMaterialAssetEditor(Assets::AssetId id, std::string_view resourcePath)
{
    return std::make_unique<MaterialAssetEditor>(id, resourcePath);
}
} // namespace Cthulhu::Editor