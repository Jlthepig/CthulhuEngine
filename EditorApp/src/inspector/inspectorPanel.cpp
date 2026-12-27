#include "inspectorPanel.hpp"
#include "editorMetrics.hpp"
#include "editorPanels.hpp"
#include "assetEditorRegistry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "components.hpp"
#include "engine.hpp"
#include "scene.hpp"
#include "session.hpp"
#include "assetRegistry.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
namespace
{
constexpr double degreesPerRadian = 57.29577951308232;

constexpr float MinLabelWidth = 58.0f;
constexpr float MaxLabelWidth = 130.0f;
constexpr float MinNumericWidth = 42.0f;

// Turns descriptor names into display text: "maxWalkableSlope" -> "Max Walkable Slope".
// Scribe calls and saved scenes keep the original names.
std::string prettyLabel(std::string_view name)
{
    if (name == "fov")
        return "FOV";

    const auto isUpper = [](char c) {
        return c >= 'A' && c <= 'Z';
    };
    const auto isLower = [](char c) {
        return c >= 'a' && c <= 'z';
    };
    const auto isDigit = [](char c) {
        return c >= '0' && c <= '9';
    };

    std::string out;
    out.reserve(name.size() + 4);
    for (std::size_t i = 0; i < name.size(); ++i)
    {
        const char c = name[i];
        if (c == '_')
        {
            if (!out.empty() && out.back() != ' ')
                out.push_back(' ');
            continue;
        }

        if (i > 0 && !out.empty() && out.back() != ' ')
        {
            const char previous = name[i - 1];
            const bool nextLower = i + 1 < name.size() && isLower(name[i + 1]);
            const bool wordStart = (isUpper(c) && (!isUpper(previous) || nextLower)) ||
                                   (isDigit(c) && !isDigit(previous));
            if (wordStart)
                out.push_back(' ');
        }

        out.push_back(out.empty() && isLower(c) ? static_cast<char>(c - 'a' + 'A') : c);
    }
    return out;
}

constexpr f32 CompactSliderHeight = 10.0f;
constexpr f32 CompactSliderGap = 2.0f;

NodeHandle inspectorRow(Context &ctx,
                        NodeHandle parent,
                        std::string_view label,
                        float labelWidth,
                        std::vector<NodeHandle> &labels,
                        bool hasSlider = false)
{
    const f32 rowHeight = hasSlider ? (ControlHeight + CompactSliderGap + CompactSliderHeight) : ControlHeight;
    const NodeHandle row = ctx.createContainer(parent);
    auto rowLayout = ctx.layoutStyle(row);
    rowLayout.mode = LayoutMode::Horizontal;
    rowLayout.horizontalAlignment = Alignment::Stretch;
    rowLayout.verticalAlignment = hasSlider ? Alignment::Start : Alignment::Center;
    rowLayout.gap = SpaceS;
    rowLayout.minSize = Vec2{0.0f, rowHeight};
    rowLayout.preferredSize = Vec2{0.0f, rowHeight};

    const NodeHandle name = ctx.createLabel(row, prettyLabel(label));
    ctx.setTextAlign(name, TextAlign::Start, TextAlign::Center);
    ctx.style(name).all.text = ctx.theme().textMuted;
    auto nameLayout = ctx.layoutStyle(name);
    nameLayout.minSize = Vec2{labelWidth, ControlHeight};
    nameLayout.preferredSize = Vec2{labelWidth, ControlHeight};
    nameLayout.maxSize = Vec2{labelWidth, ControlHeight};
    nameLayout.verticalAlignment = hasSlider ? Alignment::Start : Alignment::Center;
    nameLayout.clip = true;
    labels.push_back(name);
    return row;
}

void styleCompactSlider(Context &ctx, NodeHandle slider, const EditorThemeSpec &spec)
{
    auto layout = ctx.layoutStyle(slider);
    layout.minSize = Vec2{80.0f, CompactSliderHeight};
    layout.preferredSize = Vec2{0.0f, CompactSliderHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, CompactSliderHeight};
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Center;
    layout.padding = Padding{0.0f};

    auto style = ctx.style(slider);
    style.borderWidth = 0.0f;
    style.shadow = ShadowStyle{};
    style.focusRing = FocusRingStyle{};
    style.normal.background = spec.base.border.withAlpha(0.32f);
    style.normal.indicator = spec.base.textMuted.withAlpha(0.45f);
    style.normal.border = spec.base.textMuted.withAlpha(0.65f);
    style.focused.background = style.normal.background;
    style.focused.indicator = spec.base.accent.withAlpha(0.75f);
    style.focused.border = spec.base.accent;
    style.hovered.background = spec.base.border.withAlpha(0.60f);
    style.hovered.indicator = spec.base.accent.withAlpha(0.85f);
    style.hovered.border = spec.base.accent;
    style.active.background = spec.base.border.withAlpha(0.75f);
    style.active.indicator = spec.base.accentActive;
    style.active.border = spec.base.accentActive;
    style.disabled.background = spec.base.border.withAlpha(0.18f);
    style.disabled.indicator = spec.base.textDisabled.withAlpha(0.30f);
    style.disabled.border = spec.base.textDisabled.withAlpha(0.35f);
}

bool fieldValuesEqual(const Scene::FieldValue &a, const Scene::FieldValue &b)
{
    if (a.index() != b.index())
        return false;
    if (const auto *fa = std::get_if<float>(&a))
        return std::fabs(*fa - std::get<float>(b)) <= 1e-4f;
    if (const auto *va = std::get_if<glm::vec3>(&a))
    {
        const glm::vec3 &vb = std::get<glm::vec3>(b);
        return std::fabs(va->x - vb.x) <= 1e-4f && std::fabs(va->y - vb.y) <= 1e-4f &&
               std::fabs(va->z - vb.z) <= 1e-4f;
    }
    return a == b;
}

Color transformAxisColor(std::size_t axis, const EditorThemeSpec &spec)
{
    if (axis == 0)
        return spec.axisX;
    if (axis == 1)
        return spec.axisY;
    return spec.axisZ;
}

std::string_view componentIconName(std::string_view name)
{
    if (name == "Transform")
        return "move";
    if (name.find("Mesh") != std::string_view::npos)
        return "box";
    if (name.find("Physics") != std::string_view::npos)
        return "physics";
    if (name.find("Camera") != std::string_view::npos)
        return "camera";
    if (name.find("Character") != std::string_view::npos)
        return "character";
    if (name.find("Weapon") != std::string_view::npos)
        return "weapon";
    if (name.find("Audio") != std::string_view::npos)
        return "audio";
    if (name.find("Environment") != std::string_view::npos)
        return "world-environment";
    if (name.find("Directional") != std::string_view::npos)
        return "sun";
    if (name.find("Point") != std::string_view::npos)
        return "point-light";
    if (name.find("Spot") != std::string_view::npos)
        return "spot-light";
    if (name.find("Area") != std::string_view::npos)
        return "area-light";
    return "sliders";
}

std::string_view entityBannerIcon(const flecs::entity &entity)
{
    if (entity.has<Scene::TagPlayer>())
        return "player";
    if (entity.has<Scene::CameraComponent>())
        return "camera";
    if (entity.has<Scene::CharacterControllerComponent>())
        return "character";
    if (entity.has<Scene::WeaponComponent>())
        return "weapon";
    if (entity.has<Scene::AudioSourceComponent>())
        return "audio";
    if (entity.has<Scene::SceneEnvironmentComponent>())
        return "world-environment";
    if (entity.has<Scene::DirectionalLightComponent>())
        return "sun";
    if (entity.has<Scene::PointLightComponent>())
        return "point-light";
    if (entity.has<Scene::SpotLightComponent>())
        return "spot-light";
    if (entity.has<Scene::AreaLightComponent>())
        return "area-light";
    if (entity.has<Scene::PhysicsComponent>())
        return "physics";
    if (entity.has<Scene::MeshComponent>())
        return "mesh";
    return "entity";
}

bool labelIndicatesMissing(std::string_view label)
{
    return label.find("(missing)") != std::string_view::npos || label.find("<Missing") != std::string_view::npos;
}

void fitInspectorControl(Context &ctx, NodeHandle control)
{
    auto layout = ctx.layoutStyle(control);
    layout.minSize = Vec2{80.0f, ControlHeight};
    layout.preferredSize = Vec2{0.0f, ControlHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Center;
}

} // namespace

void InspectorPanel::build(Context &ctx, NodeHandle panelNode)
{
    content = ctx.createContainer(panelNode);
    auto layout = ctx.layoutStyle(content);
    layout.mode = LayoutMode::Vertical;
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Stretch;
    layout.gap = SpaceS;
    layout.scrollY = true;
    resetContent(ctx);
}

void InspectorPanel::applyTheme(Context &ctx, Engine &engine, Scene::Scene *scene, const EditorThemeSpec &spec)
{
    themeSpec = &spec;
    if (initialized)
        rebuild(ctx, engine, scene);
}

void InspectorPanel::update(Context &ctx,
                            Engine &engine,
                            Scribe::Session &session,
                            Scene::Scene *scene,
                            std::optional<Scene::EntityId> entityId,
                            std::span<const octogui::UIEvent> events,
                            std::uint64_t inputGeneration,
                            bool assetsChanged)
{
    const std::uint64_t generation = engine.getSceneGeneration();
    const bool playing = engine.isPlaying();

    if (initialized && boundGeneration == generation && inputGeneration == generation && boundPlaying == playing)
    {
        syncTransform(ctx, engine, session);
        processEvents(ctx, engine, session, events, assetsChanged);
    }

    selectedEntity = entityId;
    std::vector<std::string> attached;
    if (scene && selectedEntity)
    {
        const auto entity = scene->findEntity(*selectedEntity);
        if (entity)
        {
            for (const Scene::ComponentDescriptor &component : engine.getComponentRegistry().getAll())
            {
                if (component.has(*entity))
                {
                    attached.push_back(component.name);
                }
            }
        }
        else
        {
            selectedEntity.reset();
        }
    }

    if (!initialized || boundGeneration != generation || boundPlaying != playing || builtEntity != selectedEntity ||
        attached != componentNames)
    {
        if (initialized)
        {
            session.endMerge();
        }
        rebuild(ctx, engine, scene);
    }
    else if (assetsChanged)
    {
        refreshAssetChoices(ctx, engine);
    }

    syncTransform(ctx, engine, session);
    refreshValues(ctx, engine);

    if (ctx.isValid(entityNameLabel) && scene && selectedEntity)
    {
        if (const auto entity = scene->findEntity(*selectedEntity))
        {
            const auto *name = entity->try_get<Scene::NameComponent>();
            const std::string_view text = name ? std::string_view{name->name} : std::string_view{"Entity"};
            if (ctx.text(entityNameLabel) != text)
                ctx.setText(entityNameLabel, text);
        }
    }

    const float available = ctx.tree().rect(generatedContent).w - SpaceS - SpaceM;
    if (available > 0.0f)
    {
        const float vectorRow = 3.0f * (AxisChipWidth + MinNumericWidth) + 3.0f * SpaceS;
        const float width = std::clamp(std::floor(available - vectorRow), MinLabelWidth, MaxLabelWidth);
        if (width != labelWidth)
        {
            labelWidth = width;
            for (const NodeHandle label : labelNodes)
            {
                auto layout = ctx.layoutStyle(label);
                layout.minSize = Vec2{width, ControlHeight};
                layout.preferredSize = Vec2{width, ControlHeight};
                layout.maxSize = Vec2{width, ControlHeight};
            }
        }
    }
}

void InspectorPanel::resetContent(Context &ctx)
{
    if (ctx.isValid(generatedContent))
    {
        ctx.destroyNode(generatedContent);
    }
    generatedContent = ctx.createContainer(content);
    auto layout = ctx.layoutStyle(generatedContent);
    layout.mode = LayoutMode::Vertical;
    layout.horizontalAlignment = Alignment::Stretch;
    layout.verticalAlignment = Alignment::Start;
    layout.fitContentY = true;
    layout.gap = SpaceS;
}

void InspectorPanel::rebuild(Context &ctx, Engine &engine, Scene::Scene *scene)
{
    // Reset generated UI and bindings
    resetContent(ctx);
    boundGeneration = engine.getSceneGeneration();
    boundPlaying = engine.isPlaying();
    availableComponents.clear();
    addComponentCombo = {};
    addComponentButton = {};
    bindings.clear();
    removeBindings.clear();
    resetBindings.clear();
    sections.clear();
    const EditorThemeSpec &spec = *themeSpec;
    componentNames.clear();
    labelNodes.clear();
    entityNameLabel = {};
    builtEntity = selectedEntity;

    // Empty inspector message
    const auto addMessage = [&](std::string_view message) {
        const NodeHandle box = ctx.createContainer(generatedContent);
        auto boxLayout = ctx.layoutStyle(box);
        boxLayout.mode = LayoutMode::Vertical;
        boxLayout.horizontalAlignment = Alignment::Center;
        boxLayout.gap = SpaceM;
        boxLayout.padding = Padding{0.0f, 2.0f * SpaceXl, 0.0f, 0.0f};
        boxLayout.fitContentY = true;

        const NodeHandle icon = ctx.createIcon(box, "cursor");
        ctx.setIconSize(icon, 2.0f * IconSize);
        ctx.setIconColor(icon, ctx.theme().textDisabled);
        auto iconLayout = ctx.layoutStyle(icon);
        iconLayout.minSize = Vec2{2.0f * IconSize, 2.0f * IconSize};
        iconLayout.preferredSize = Vec2{2.0f * IconSize, 2.0f * IconSize};
        iconLayout.maxSize = Vec2{2.0f * IconSize, 2.0f * IconSize};

        const NodeHandle label = ctx.createLabel(box, message);
        ctx.style(label).all.text = ctx.theme().textMuted;
    };

    // Validate the selected entity
    if (!scene || !selectedEntity)
    {
        addMessage("Select an entity in the Hierarchy");
        initialized = true;
        return;
    }

    auto entity = scene->findEntity(*selectedEntity);
    if (!entity)
    {
        selectedEntity.reset();
        builtEntity.reset();
        addMessage("Selected entity no longer exists");
        initialized = true;
        return;
    }

    // Collect entity reference choices
    std::vector<std::pair<Scene::EntityId, std::string>> sceneEntities;
    const auto collectEntities = [&](auto &&self, std::optional<Scene::EntityId> parentId) -> void {
        const std::vector<Scene::EntityId> children = parentId ? scene->getChildren(*parentId)
                                                               : scene->getRootEntities();
        for (const Scene::EntityId id : children)
        {
            const auto currentEntity = scene->findEntity(id);
            if (!currentEntity)
            {
                continue;
            }
            const auto *name = currentEntity->try_get<Scene::NameComponent>();
            sceneEntities.emplace_back(id, name ? name->name : "Entity");
            self(self, id);
        }
    };
    collectEntities(collectEntities, std::nullopt);

    // Build the entity banner
    {
#ifndef NDEBUG
        constexpr float bannerHeight = 48.0f;
        constexpr float stackHeight = 36.0f;
#else
        constexpr float bannerHeight = 40.0f;
        constexpr float stackHeight = 22.0f;
#endif
        const NodeHandle banner = ctx.createPanel(generatedContent);
        auto bannerLayout = ctx.layoutStyle(banner);
        bannerLayout.mode = LayoutMode::Horizontal;
        bannerLayout.verticalAlignment = Alignment::Center;
        bannerLayout.gap = SpaceM;
        bannerLayout.padding = Padding{SpaceM, SpaceS};
        bannerLayout.minSize = Vec2{0.0f, bannerHeight};
        bannerLayout.preferredSize = Vec2{0.0f, bannerHeight};
        bannerLayout.maxSize = Vec2{InfiniteLayoutSize, bannerHeight};
        bannerLayout.clip = true;
        auto bannerStyle = ctx.style(banner);
        bannerStyle.all.background = spec.panelBgSecondary;
        bannerStyle.all.gradient = LinearGradient{};
        bannerStyle.all.border = spec.base.border;
        bannerStyle.borderWidth = 1.0f;
        bannerStyle.cornerRadius = spec.base.smallRadius;
        bannerStyle.cornerStyle = spec.cornerStyle;
        bannerStyle.bevel = spec.panelBevel;
        bannerStyle.shadow = ShadowStyle{};
        const NodeHandle badge = ctx.createPanel(banner);
        auto badgeLayout = ctx.layoutStyle(badge);
        badgeLayout.mode = LayoutMode::Horizontal;
        badgeLayout.horizontalAlignment = Alignment::Center;
        badgeLayout.verticalAlignment = Alignment::Center;
        badgeLayout.minSize = Vec2{30.0f, 30.0f};
        badgeLayout.preferredSize = Vec2{30.0f, 30.0f};
        badgeLayout.maxSize = Vec2{30.0f, 30.0f};
        auto badgeStyle = ctx.style(badge);
        badgeStyle.all.background = spec.wellBg;
        badgeStyle.all.border = spec.wellBorder;
        badgeStyle.borderWidth = 1.0f;
        badgeStyle.cornerRadius = spec.base.smallRadius;
        badgeStyle.cornerStyle = spec.cornerStyle;
        badgeStyle.bevel = spec.wellBevel;
        badgeStyle.shadow = ShadowStyle{};
        const NodeHandle icon = ctx.createIcon(badge, entityBannerIcon(*entity));
        ctx.setIconSize(icon, IconSize);
        ctx.setIconColor(icon, spec.base.focus);
        const NodeHandle titleStack = ctx.createContainer(banner);
        auto stackLayout = ctx.layoutStyle(titleStack);
        stackLayout.mode = LayoutMode::Vertical;
        stackLayout.horizontalAlignment = Alignment::Stretch;
        stackLayout.verticalAlignment = Alignment::Center;
        stackLayout.minSize = Vec2{0.0f, stackHeight};
        stackLayout.preferredSize = Vec2{0.0f, stackHeight};
        stackLayout.maxSize = Vec2{InfiniteLayoutSize, stackHeight};
        stackLayout.gap = 2.0f;
        stackLayout.clip = true;
        const auto *name = entity->try_get<Scene::NameComponent>();
        entityNameLabel = ctx.createLabel(titleStack, name ? std::string_view{name->name} : std::string_view{"Entity"});
        ctx.setFontSlot(entityNameLabel, FontSlot::Secondary);
        ctx.setTextAlign(entityNameLabel, TextAlign::Start, TextAlign::Center);
#ifndef NDEBUG
        ctx.layoutStyle(entityNameLabel).preferredSize = Vec2{0.0f, 18.0f};
#else
        ctx.layoutStyle(entityNameLabel).preferredSize = Vec2{0.0f, 22.0f};
#endif
        ctx.layoutStyle(entityNameLabel).clip = true;
        ctx.style(entityNameLabel).all.text = spec.base.text;
#ifndef NDEBUG
        const NodeHandle idLabel = ctx.createLabel(titleStack, "ID " + Scene::entityIdToString(*selectedEntity));
        ctx.setFontSlot(idLabel, FontSlot::Monospace);
        ctx.layoutStyle(idLabel).preferredSize = Vec2{0.0f, 16.0f};
        ctx.layoutStyle(idLabel).clip = true;
        ctx.style(idLabel).all.text = spec.base.textMuted;
#endif
    }

    // Generate component sections and field controls
    const Scene::ComponentRegistry &registry = engine.getComponentRegistry();
    for (const Scene::ComponentDescriptor &component : registry.getAll())
    {
        if (!component.has(*entity))
        {
            continue;
        }
        componentNames.push_back(component.name);

        const bool isTransform = component.name == "Transform";
        ComponentSection section = createComponentSection(ctx,
                                                          generatedContent,
                                                          componentIconName(component.name),
                                                          prettyLabel(component.name),
                                                          !component.core,
                                                          spec);
        section.collapsed = std::find(collapsedComponents.begin(), collapsedComponents.end(), component.name) !=
                            collapsedComponents.end();
        if (section.collapsed)
        {
            ctx.setVisible(section.body, false);
            ctx.setIcon(section.chevronIcon, "chevron-right");
        }
        if (!component.core && ctx.isValid(section.removeButton))
        {
            ctx.setEnabled(section.removeButton, !engine.isPlaying());
            removeBindings.push_back({section.removeButton, component.name});
        }
        sections.push_back({section, component.name});
        const NodeHandle sectionBody = section.body;
        const auto row = [&](std::string_view label, bool hasSlider = false) {
            return inspectorRow(ctx, sectionBody, label, labelWidth, labelNodes, hasSlider);
        };

        std::string_view activeGroup;
        for (const Scene::FieldDescriptor &field : component.fields)
        {
            if (field.hint == Scene::FieldHint::Hidden)
            {
                continue;
            }
            const auto currentValue = registry.getField(*entity, component.name, field.name);
            if (!currentValue)
            {
                continue;
            }
            const std::string_view fieldLabel =
                field.displayName.empty() ? std::string_view{field.name} : std::string_view{field.displayName};
            if (!field.group.empty() && field.group != activeGroup)
            {
                if (!activeGroup.empty())
                {
                    const NodeHandle sep = ctx.createSeparator(sectionBody);
                    auto sepLayout = ctx.layoutStyle(sep);
                    sepLayout.minSize = Vec2{0.0f, 1.0f};
                    sepLayout.preferredSize = Vec2{0.0f, 1.0f};
                }
                const NodeHandle groupLabel = ctx.createLabel(sectionBody, field.group);
                ctx.setFontSlot(groupLabel, FontSlot::Secondary);
                ctx.setTextAlign(groupLabel, TextAlign::Start, TextAlign::Center);
                ctx.style(groupLabel).all.text = spec.base.text;
                auto groupLayout = ctx.layoutStyle(groupLabel);
                groupLayout.minSize = Vec2{0.0f, 20.0f};
                groupLayout.preferredSize = Vec2{0.0f, 20.0f};
                groupLayout.maxSize = Vec2{InfiniteLayoutSize, 20.0f};
                activeGroup = field.group;
            }

            const auto bind = [&](NodeHandle control,
                                  std::size_t axis,
                                  std::vector<Scene::FieldValue> options = {},
                                  NodeHandle editButton = {},
                                  NodeHandle editIcon = {},
                                  NodeHandle slider = {},
                                  float sliderMin = 0.0f,
                                  float sliderMax = 0.0f) {
                const double shown = isNumericField(field.type) ? ctx.numericValue(control) : 0.0;
                bindings.push_back({control,
                                    slider,
                                    editButton,
                                    editIcon,
                                    component.name,
                                    field.name,
                                    field.type,
                                    field.hint,
                                    axis,
                                    shown,
                                    sliderMin,
                                    sliderMax,
                                    std::move(options)});
            };

            const auto addReset = [&](NodeHandle targetRow, bool hasSlider = false) {
                if (!field.defaultValue)
                    return;
                auto [btn, icon] = createResetButton(ctx, targetRow, spec, hasSlider);
                const bool show = !engine.isPlaying() && !fieldValuesEqual(*currentValue, *field.defaultValue);
                ctx.setVisible(btn, show);
                ctx.setEnabled(btn, !engine.isPlaying());
                resetBindings.push_back({btn, icon, component.name, field.name, *field.defaultValue});
            };

            // Boolean controls
            if (field.type == Scene::FieldType::Bool)
            {
                const NodeHandle boolRow = row(fieldLabel);
                const NodeHandle control = ctx.createCheckbox(boolRow, "", std::get<bool>(*currentValue));
                fitInspectorControl(ctx, control);
                styleCheckboxControl(ctx, control, spec);
                bind(control, 0);
                addReset(boolRow);
                continue;
            }

            // Numeric and vector controls
            if (field.type == Scene::FieldType::Float || field.type == Scene::FieldType::Int ||
                field.type == Scene::FieldType::Vec3 || field.type == Scene::FieldType::Color)
            {
                const bool isVector = field.type == Scene::FieldType::Vec3 || field.type == Scene::FieldType::Color;
                const bool showSlider =
                    !isVector && field.type == Scene::FieldType::Float && field.useSlider && field.sliderMin < field.sliderMax;
                const NodeHandle numericRow = row(fieldLabel, showSlider);
                const auto addNumeric = [&](NodeHandle parent, double value, std::size_t axis) {
                    NodeHandle numericParent = parent;
                    NodeHandle sliderStack{};
                    if (showSlider)
                    {
                        sliderStack = ctx.createContainer(parent);
                        auto stackLayout = ctx.layoutStyle(sliderStack);
                        stackLayout.mode = LayoutMode::Vertical;
                        stackLayout.horizontalAlignment = Alignment::Stretch;
                        stackLayout.verticalAlignment = Alignment::Start;
                        stackLayout.gap = CompactSliderGap;
                        stackLayout.minSize = Vec2{80.0f, ControlHeight + CompactSliderGap + CompactSliderHeight};
                        stackLayout.preferredSize = Vec2{0.0f, ControlHeight + CompactSliderGap + CompactSliderHeight};
                        stackLayout.maxSize =
                            Vec2{InfiniteLayoutSize, ControlHeight + CompactSliderGap + CompactSliderHeight};
                        numericParent = sliderStack;
                    }
                    else if (isVector)
                    {
                        const NodeHandle axisWell = ctx.createContainer(parent);
                        auto wellLayout = ctx.layoutStyle(axisWell);
                        wellLayout.mode = LayoutMode::Horizontal;
                        wellLayout.horizontalAlignment = Alignment::Stretch;
                        wellLayout.verticalAlignment = Alignment::Center;
                        wellLayout.gap = 0.0f;
                        wellLayout.minSize = Vec2{AxisChipWidth + MinNumericWidth, ControlHeight};
                        wellLayout.preferredSize = Vec2{0.0f, ControlHeight};
                        wellLayout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
                        numericParent = axisWell;
                        constexpr std::string_view vecNames[] = {"X", "Y", "Z"};
                        constexpr std::string_view colorNames[] = {"R", "G", "B"};
                        const std::string_view axisText =
                            field.type == Scene::FieldType::Color ? colorNames[axis] : vecNames[axis];
                        const NodeHandle axisLabel = ctx.createLabel(numericParent, axisText);
                        ctx.setFontSlot(axisLabel, FontSlot::Secondary);
                        ctx.setTextAlign(axisLabel, TextAlign::Center, TextAlign::Center);
                        auto labelLayout = ctx.layoutStyle(axisLabel);
                        labelLayout.minSize = Vec2{AxisChipWidth, ControlHeight};
                        labelLayout.preferredSize = Vec2{AxisChipWidth, ControlHeight};
                        labelLayout.maxSize = Vec2{AxisChipWidth, ControlHeight};
                        const Color axisColor = transformAxisColor(axis, spec);
                        auto chip = ctx.style(axisLabel);
                        chip.all.text = Color::white();
                        chip.all.background = axisColor;
                        chip.cornerRadius = spec.base.smallRadius;
                        chip.cornerStyle = spec.cornerStyle;
                    }

                    const NumericInputType inputType = field.type == Scene::FieldType::Int ? NumericInputType::Integer
                                                                                           : NumericInputType::Float;
                    const NodeHandle control =
                        ctx.createNumericInput(numericParent, toInspectorUnits(value, field.hint), inputType);
                    ctx.setFontSlot(control, FontSlot::Monospace);
                    styleInputField(ctx, control, spec);
                    double minimum = field.min < field.max ? field.min : -std::numeric_limits<float>::max();
                    double maximum = field.min < field.max ? field.max : std::numeric_limits<float>::max();
                    if (field.type == Scene::FieldType::Int)
                    {
                        minimum = std::max(minimum, static_cast<double>(std::numeric_limits<int>::lowest()));
                        maximum = std::min(maximum, static_cast<double>(std::numeric_limits<int>::max()));
                    }
                    ctx.setNumericRange(control,
                                        toInspectorUnits(minimum, field.hint),
                                        toInspectorUnits(maximum, field.hint));
                    const float defaultStep = field.type == Scene::FieldType::Int ? 1.0f : 0.1f;
                    const float step = field.step > 0.0f ? field.step : defaultStep;
                    const double displayStep = isTransform && field.name == "rotation" && field.step <= 0.0f
                                                   ? 1.0
                                                   : toInspectorUnits(step, field.hint);
                    ctx.setNumericStep(control, displayStep);
                    if (isTransform || isVector)
                    {
                        auto controlLayout = ctx.layoutStyle(control);
                        controlLayout.minSize = Vec2{MinNumericWidth, ControlHeight};
                        controlLayout.preferredSize = Vec2{0.0f, ControlHeight};
                        controlLayout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
                        controlLayout.horizontalAlignment = Alignment::Stretch;
                        controlLayout.verticalAlignment = Alignment::Center;
                    }
                    else
                    {
                        fitInspectorControl(ctx, control);
                    }
                    NodeHandle slider{};
                    float sMin = 0.0f;
                    float sMax = 0.0f;
                    if (showSlider)
                    {
                        sMin = static_cast<float>(toInspectorUnits(field.sliderMin, field.hint));
                        sMax = static_cast<float>(toInspectorUnits(field.sliderMax, field.hint));
                        const float clamped =
                            std::clamp(static_cast<float>(toInspectorUnits(value, field.hint)), sMin, sMax);
                        slider = ctx.createSlider(sliderStack, clamped, sMin, sMax);
                        ctx.setSliderStep(slider, static_cast<float>(displayStep));
                        styleCompactSlider(ctx, slider, spec);
                    }
                    bind(control, axis, {}, {}, {}, slider, sMin, sMax);
                };

                if (isVector)
                {
                    const glm::vec3 value = std::get<glm::vec3>(*currentValue);
                    for (std::size_t axis = 0; axis < 3; ++axis)
                    {
                        addNumeric(numericRow, getVectorAxis(value, axis), axis);
                    }
                }
                else if (field.type == Scene::FieldType::Float)
                {
                    addNumeric(numericRow, std::get<float>(*currentValue), 0);
                }
                else
                {
                    addNumeric(numericRow, static_cast<double>(std::get<int>(*currentValue)), 0);
                }
                addReset(numericRow, showSlider);
                continue;
            }

            // Text controls
            if (field.type == Scene::FieldType::String)
            {
                const NodeHandle textRow = row(fieldLabel);
                const NodeHandle control = ctx.createTextInput(textRow, std::get<std::string>(*currentValue));
                fitInspectorControl(ctx, control);
                styleInputField(ctx, control, spec);
                bind(control, 0);
                addReset(textRow);
                continue;
            }

            // Enum, asset and entity reference choices
            std::vector<std::string> labels;
            std::vector<Scene::FieldValue> options;
            if (field.type == Scene::FieldType::Enum)
            {
                for (std::size_t i = 0; i < field.enumNames.size(); ++i)
                {
                    labels.push_back(field.enumNames[i]);
                    options.emplace_back(static_cast<int>(i));
                }
            }
            else if (field.type == Scene::FieldType::AssetRef)
            {
                assetChoices(engine.getAssetManager().getRegistry(), field.assetType, *currentValue, labels, options);
            }
            else if (field.type == Scene::FieldType::EntityRef)
            {
                labels.emplace_back("<None>");
                options.emplace_back(Scene::EntityId{});
                for (const auto &[id, name] : sceneEntities)
                {
                    labels.push_back(name + " (" + Scene::entityIdToString(id) + ")");
                    options.emplace_back(id);
                }
                const Scene::EntityId currentId = std::get<Scene::EntityId>(*currentValue);
                if (currentId.isValid() && findChoiceIndex(options, *currentValue) < 0)
                {
                    labels.push_back("<Missing entity> " + Scene::entityIdToString(currentId));
                    options.emplace_back(currentId);
                }
            }
            else
            {
                continue;
            }

            const int selectedIndex = findChoiceIndex(options, *currentValue);
            const NodeHandle choiceRow = row(fieldLabel);
            const NodeHandle control = ctx.createComboBox(choiceRow, labels, selectedIndex);
            fitInspectorControl(ctx, control);
            const bool isMissing = selectedIndex >= 0 && static_cast<std::size_t>(selectedIndex) < labels.size() &&
                                   labelIndicatesMissing(labels[static_cast<std::size_t>(selectedIndex)]);
            styleInputField(ctx, control, spec, isMissing);
            NodeHandle editButton{};
            NodeHandle editIcon{};
            if (field.type == Scene::FieldType::AssetRef && assetEditorRegistry().canEdit(field.assetType))
            {
                const NodeHandle actionRow = ctx.createContainer(sectionBody);
                auto actionLayout = ctx.layoutStyle(actionRow);
                actionLayout.mode = LayoutMode::Horizontal;
                actionLayout.verticalAlignment = Alignment::Center;
                actionLayout.minSize = Vec2{0.0f, ControlHeight};
                actionLayout.preferredSize = Vec2{0.0f, ControlHeight};
                actionLayout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};

                const NodeHandle spacer = ctx.createContainer(actionRow);
                auto spacerLayout = ctx.layoutStyle(spacer);
                spacerLayout.minSize = Vec2{0.0f, 0.0f};
                spacerLayout.preferredSize = Vec2{0.0f, 0.0f};
                spacerLayout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};

                editButton = ctx.createButton(actionRow, "Edit");
                auto editLayout = ctx.layoutStyle(editButton);
                editLayout.mode = LayoutMode::Horizontal;
                editLayout.horizontalAlignment = Alignment::End;
                editLayout.verticalAlignment = Alignment::Center;
                editLayout.padding = Padding{SpaceM,0.0f};
                editLayout.minSize = Vec2{68.0f, ControlHeight};
                editLayout.preferredSize = Vec2{68.0f, ControlHeight};
                editLayout.maxSize = Vec2{68.0f, ControlHeight};
                ctx.setTextAlign(editButton, TextAlign::Start, TextAlign::Center);
                styleButtonRole(ctx, editButton, ButtonRole::Neutral, spec);

                editIcon = ctx.createIcon(editButton, "sliders");
                ctx.setIconSize(editIcon, IconSize);
                auto iconLayout = ctx.layoutStyle(editIcon);
                iconLayout.minSize = Vec2{IconSize, IconSize};
                iconLayout.preferredSize = Vec2{IconSize, IconSize};
                iconLayout.maxSize = Vec2{IconSize, IconSize};
            }
            bind(control, 0, std::move(options), editButton, editIcon);
            addReset(choiceRow);
        }
    }

    // Build the add-component controls
    if (scene && selectedEntity)
    {
        for (const auto &descriptor : registry.getAll())
        {
            if (descriptor.core)
            {
                continue;
            }
            if (descriptor.has(*entity))
            {
                continue;
            }
            availableComponents.push_back(descriptor.name);
        }

        const NodeHandle spacer = ctx.createContainer(generatedContent);
        auto spacerLayout = ctx.layoutStyle(spacer);
        spacerLayout.minSize = Vec2{0.0f, SpaceS};
        spacerLayout.preferredSize = Vec2{0.0f, SpaceS};
        spacerLayout.maxSize = Vec2{InfiniteLayoutSize, SpaceS};

        const NodeHandle addRow = ctx.createContainer(generatedContent);
        auto rowLayout = ctx.layoutStyle(addRow);
        rowLayout.mode = LayoutMode::Horizontal;
        rowLayout.horizontalAlignment = Alignment::Stretch;
        rowLayout.verticalAlignment = Alignment::Center;
        rowLayout.gap = SpaceS;
        rowLayout.minSize = Vec2{0.0f, ControlHeight};
        rowLayout.preferredSize = Vec2{0.0f, ControlHeight};

        if (availableComponents.empty())
        {
            addComponentCombo = ctx.createComboBox(addRow, std::vector<std::string>{"<No components to add>"}, 0);
        }
        else
        {
            std::vector<std::string> displayNames;
            displayNames.reserve(availableComponents.size());
            for (const auto &name : availableComponents)
                displayNames.push_back(prettyLabel(name));
            addComponentCombo = ctx.createComboBox(addRow, displayNames, 0);
        }

        fitInspectorControl(ctx, addComponentCombo);
        styleInputField(ctx, addComponentCombo, spec);
        addComponentButton = ctx.createButton(addRow, "Add");
        auto buttonLayout = ctx.layoutStyle(addComponentButton);
        buttonLayout.minSize = Vec2{56.0f, ControlHeight};
        buttonLayout.preferredSize = Vec2{56.0f, ControlHeight};
        buttonLayout.maxSize = Vec2{56.0f, ControlHeight};
        styleButtonRole(ctx, addComponentButton, ButtonRole::Primary, spec);

        const bool canAdd = !availableComponents.empty() && !engine.isPlaying();
        ctx.setEnabled(addComponentCombo, canAdd);
        ctx.setEnabled(addComponentButton, canAdd);
        ctx.setEnabled(addRow, !engine.isPlaying());
    }
    else
    {
        addComponentCombo = {};
        addComponentButton = {};
    }

    initialized = true;
}

bool InspectorPanel::isNumericField(Scene::FieldType type)
{
    return type == Scene::FieldType::Float || type == Scene::FieldType::Int || type == Scene::FieldType::Vec3 ||
           type == Scene::FieldType::Color;
}

double InspectorPanel::toInspectorUnits(double value, Scene::FieldHint hint)
{
    return hint == Scene::FieldHint::Degrees ? value * degreesPerRadian : value;
}

double InspectorPanel::fromInspectorUnits(double value, Scene::FieldHint hint)
{
    return hint == Scene::FieldHint::Degrees ? value / degreesPerRadian : value;
}

float InspectorPanel::getVectorAxis(const glm::vec3 &value, std::size_t axis)
{
    if (axis == 0)
        return value.x;
    if (axis == 1)
        return value.y;
    return value.z;
}

int InspectorPanel::findChoiceIndex(const std::vector<Scene::FieldValue> &options, const Scene::FieldValue &value)
{
    const auto found = std::find(options.begin(), options.end(), value);
    return found == options.end() ? -1 : static_cast<int>(found - options.begin());
}

void InspectorPanel::assetChoices(const Assets::AssetRegistry &registry,
                                  Assets::AssetType type,
                                  const Scene::FieldValue &current,
                                  std::vector<std::string> &labels,
                                  std::vector<Scene::FieldValue> &options)
{
    labels.clear();
    options.clear();
    labels.emplace_back("<None>");
    options.emplace_back(std::string{});

    for (const Assets::AssetRecord &record : registry.getRecords())
    {
        if (record.type != type)
            continue;
        labels.push_back(record.path + (record.missing ? " (missing)" : ""));
        options.emplace_back(record.path);
    }

    const std::string &path = std::get<std::string>(current);
    if (!path.empty() && findChoiceIndex(options, current) < 0)
    {
        labels.push_back("<Missing> " + path);
        options.emplace_back(path);
    }
}

} // namespace Cthulhu::Editor
