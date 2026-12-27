#include "inspectorPanel.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "assetEditorRegistry.hpp"
#include "assetRegistry.hpp"
#include "engine.hpp"
#include "log_utils.hpp"
#include "scene.hpp"
#include "session.hpp"

using namespace octogui;
using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Editor
{
namespace
{
void setVectorAxis(glm::vec3 &value, std::size_t axis, float component)
{
    if (axis == 0)
        value.x = component;
    else if (axis == 1)
        value.y = component;
    else
        value.z = component;
}
} // namespace

Assets::AssetId InspectorPanel::takeAssetOpenRequest()
{
    const auto id = assetOpenRequest;
    assetOpenRequest = {};
    return id;
}

void InspectorPanel::processEvents(Context &ctx,
                                   Engine &engine,
                                   Scribe::Session &session,
                                   std::span<const octogui::UIEvent> events,
                                   bool assetsChanged)
{
    for (const auto &event : events)
    {
        if (boundGeneration != engine.getSceneGeneration())
            return;

        const auto sectionIt = std::find_if(sections.begin(), sections.end(), [&](const SectionBinding &candidate) {
            return candidate.section.toggleButton == event.target;
        });
        if (sectionIt != sections.end() && event.type == octogui::UIEventType::Clicked)
        {
            sectionIt->section.collapsed = !sectionIt->section.collapsed;
            ctx.setVisible(sectionIt->section.body, !sectionIt->section.collapsed);
            ctx.setIcon(sectionIt->section.chevronIcon,
                        sectionIt->section.collapsed ? "chevron-right" : "chevron-down");
            if (sectionIt->section.collapsed)
            {
                if (std::find(collapsedComponents.begin(), collapsedComponents.end(), sectionIt->component) ==
                    collapsedComponents.end())
                    collapsedComponents.push_back(sectionIt->component);
            }
            else
            {
                std::erase(collapsedComponents, sectionIt->component);
            }
            continue;
        }

        const auto removeBinding =
            std::find_if(removeBindings.begin(), removeBindings.end(), [&](const RemoveBinding &candidate) {
                return candidate.button == event.target;
            });
        if (removeBinding != removeBindings.end() && event.type == octogui::UIEventType::Clicked)
        {
            if (!engine.isPlaying() && selectedEntity)
            {
                const auto result = session.removeComponent(*selectedEntity, removeBinding->component);
                if (!result.ok())
                {
                    Log::Print("REMOVE COMPONENT FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
                }
                else
                {
                    session.endMerge();
                }
            }
            continue;
        }

        const auto resetBinding = std::find_if(resetBindings.begin(), resetBindings.end(), [&](const ResetBinding &candidate) {
            return ctx.isValid(candidate.button) && candidate.button == event.target;
        });
        if (resetBinding != resetBindings.end() && event.type == octogui::UIEventType::Clicked)
        {
            if (!engine.isPlaying() && selectedEntity)
            {
                const auto result = session.setField(*selectedEntity,
                                                     resetBinding->component,
                                                     resetBinding->field,
                                                     resetBinding->defaultValue);
                if (!result.ok())
                {
                    Log::Print("RESET FIELD FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
                }
                else
                {
                    session.endMerge();
                }
            }
            continue;
        }

        if (event.target == addComponentButton && event.type == octogui::UIEventType::Clicked)
        {
            if (!engine.isPlaying() && selectedEntity && ctx.isValid(addComponentCombo))
            {
                const int index = ctx.comboBoxSelectedIndex(addComponentCombo);
                if (index >= 0 && static_cast<std::size_t>(index) < availableComponents.size())
                {
                    const auto result =
                        session.addComponent(*selectedEntity, availableComponents[static_cast<std::size_t>(index)]);
                    if (!result.ok())
                    {
                        Log::Print("ADD COMPONENT FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
                    }
                    else
                    {
                        session.endMerge();
                    }
                }
            }
            continue;
        }
        if (event.target == addComponentCombo)
        {
            if (event.type == octogui::UIEventType::SelectionChanged)
            {
                continue;
            }
        }

        // Handle clicks on the Edit button next to asset refs
        const auto editBinding = std::find_if(bindings.begin(), bindings.end(), [&](const Binding &candidate) {
            return ctx.isValid(candidate.editButton) && candidate.editButton == event.target;
        });
        if (editBinding != bindings.end() && event.type == octogui::UIEventType::Clicked)
        {
            if (!engine.isPlaying() && selectedEntity)
            {
                Scene::Scene *scene = engine.getActiveScene();
                const auto entity = scene ? scene->findEntity(*selectedEntity) : std::nullopt;
                const auto current =                    entity ? engine.getComponentRegistry().getField(*entity, editBinding->component, editBinding->field)                           : std::nullopt;
                if (current && std::holds_alternative<std::string>(*current))
                {
                    const auto *record =                        engine.getAssetManager().getRegistry().findByPath(std::get<std::string>(*current));
                    if (record && !record->missing && assetEditorRegistry().canEdit(record->type))
                        assetOpenRequest = record->id;
                }
            }
            continue;
        }

        const auto binding = std::find_if(bindings.begin(), bindings.end(), [&](const Binding &candidate) {
            return candidate.control == event.target ||
                   (ctx.isValid(candidate.slider) && candidate.slider == event.target);
        });
        if (binding == bindings.end())
        {
            continue;
        }
        const bool fromSlider = ctx.isValid(binding->slider) && binding->slider == event.target;

        if (event.type == octogui::UIEventType::FocusLost || event.type == octogui::UIEventType::FocusGained)
        {
            session.endMerge();
            continue;
        }
        if (event.type == octogui::UIEventType::PointerReleased && isNumericField(binding->type))
        {
            session.endMerge();
            continue;
        }
        if (event.type == octogui::UIEventType::ValueChanged && binding->component == "Transform" &&
            isNumericField(binding->type))
        {
            continue;
        }
        // Discard choices displayed before the asset change.
        if (assetsChanged && binding->type == Scene::FieldType::AssetRef)
        {
            continue;
        }
        if (engine.isPlaying() || !selectedEntity)
        {
            continue;
        }

        Scene::Scene *scene = engine.getActiveScene();
        std::optional<flecs::entity> entity;
        if (scene)
        {
            entity = scene->findEntity(*selectedEntity);
        }
        if (!entity)
        {
            continue;
        }
        const auto current = engine.getComponentRegistry().getField(*entity, binding->component, binding->field);
        if (!current)
        {
            continue;
        }

        std::optional<Scene::FieldValue> nextValue;
        bool discreteEdit = false;
        if (event.type == octogui::UIEventType::ValueChanged &&
            (binding->type == Scene::FieldType::Float || binding->type == Scene::FieldType::Int ||
             binding->type == Scene::FieldType::Vec3 || binding->type == Scene::FieldType::Color ||
             binding->type == Scene::FieldType::String))
        {
            if (binding->type == Scene::FieldType::Float)
            {
                const double raw = fromSlider ? static_cast<double>(ctx.sliderValue(binding->slider))
                                              : ctx.numericValue(binding->control);
                if (fromSlider)
                {
                    if (std::abs(ctx.numericValue(binding->control) - raw) > 0.000001)
                    {
                        ctx.setNumericValue(binding->control, raw);
                    }
                }
                else if (ctx.isValid(binding->slider))
                {
                    const float clamped = std::clamp(static_cast<float>(raw), binding->sliderMin, binding->sliderMax);
                    if (std::abs(ctx.sliderValue(binding->slider) - clamped) > 0.000001f)
                    {
                        ctx.setSliderValue(binding->slider, clamped);
                    }
                }
                const float value = static_cast<float>(fromInspectorUnits(raw, binding->hint));
                nextValue = Scene::FieldValue{value};
            }
            else if (binding->type == Scene::FieldType::Int)
            {
                nextValue = Scene::FieldValue{static_cast<int>(
                    std::llround(fromInspectorUnits(ctx.numericValue(binding->control), binding->hint)))};
            }
            else if (binding->type == Scene::FieldType::Vec3 || binding->type == Scene::FieldType::Color)
            {
                glm::vec3 value = std::get<glm::vec3>(*current);
                const float component =
                    static_cast<float>(fromInspectorUnits(ctx.numericValue(binding->control), binding->hint));
                setVectorAxis(value, binding->axis, component);
                nextValue = Scene::FieldValue{value};
            }
            else if (binding->type == Scene::FieldType::String)
            {
                nextValue = Scene::FieldValue{std::string(ctx.text(binding->control))};
            }
        }
        else if (event.type == octogui::UIEventType::CheckedChanged && binding->type == Scene::FieldType::Bool)
        {
            nextValue = Scene::FieldValue{ctx.isChecked(binding->control)};
            discreteEdit = true;
        }
        else if ((event.type == octogui::UIEventType::ValueChanged ||
                  event.type == octogui::UIEventType::SelectionChanged) &&
                 (binding->type == Scene::FieldType::Enum || binding->type == Scene::FieldType::AssetRef ||
                  binding->type == Scene::FieldType::EntityRef))
        {
            const int index = ctx.comboBoxSelectedIndex(binding->control);
            if (index >= 0 && static_cast<std::size_t>(index) < binding->options.size())
            {
                nextValue = binding->options[static_cast<std::size_t>(index)];
                discreteEdit = true;
            }
        }

        if (!nextValue || (binding->type == Scene::FieldType::AssetRef && *nextValue == *current))
        {
            continue;
        }

        const Scribe::Result result = session.setField(*selectedEntity, binding->component, binding->field, *nextValue);
        if (!result.ok())
        {
            Log::Print("INSPECTOR EDIT FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
        }
        if (discreteEdit)
        {
            session.endMerge();
        }
    }
}

void InspectorPanel::syncTransform(Context &ctx, Engine &engine, Scribe::Session &session)
{
    if (boundGeneration != engine.getSceneGeneration())
        return;

    if (!selectedEntity)
    {
        return;
    }

    Scene::Scene *scene = engine.getActiveScene();
    std::optional<flecs::entity> entity;
    if (scene)
    {
        entity = scene->findEntity(*selectedEntity);
    }
    if (!entity)
    {
        return;
    }

    const Scene::ComponentRegistry &registry = engine.getComponentRegistry();
    for (Binding &binding : bindings)
    {
        if (binding.component != "Transform" ||
            (binding.type != Scene::FieldType::Vec3 && binding.type != Scene::FieldType::Color))
        {
            continue;
        }

        const auto current = registry.getField(*entity, binding.component, binding.field);
        if (!current)
        {
            continue;
        }
        const double modelValue =
            toInspectorUnits(getVectorAxis(std::get<glm::vec3>(*current), binding.axis), binding.hint);
        const double uiValue = ctx.numericValue(binding.control);

        if (engine.isPlaying())
        {
            if (uiValue != modelValue)
            {
                ctx.setNumericValue(binding.control, modelValue);
            }
            binding.shownValue = ctx.numericValue(binding.control);
            continue;
        }

        if (uiValue != binding.shownValue)
        {
            binding.shownValue = uiValue;
            glm::vec3 updated = std::get<glm::vec3>(*current);
            const float storedValue = static_cast<float>(fromInspectorUnits(uiValue, binding.hint));
            setVectorAxis(updated, binding.axis, storedValue);

            const Scribe::Result result =
                session.setField(*selectedEntity, binding.component, binding.field, Scene::FieldValue{updated});
            if (!result.ok())
            {
                Log::Print("TRANSFORM EDIT FAILED: " + result.error, "Editor", LogType::LOG_ERROR);
            }
            continue;
        }

        if (modelValue != binding.shownValue && !ctx.isFocused(binding.control) && !ctx.isActive(binding.control))
        {
            ctx.setNumericValue(binding.control, modelValue);
            binding.shownValue = ctx.numericValue(binding.control);
        }
    }
}

void InspectorPanel::refreshAssetChoices(Context &ctx, Engine &engine)
{
    Scene::Scene *scene = engine.getActiveScene();
    if (!scene || !selectedEntity)
        return;

    const auto entity = scene->findEntity(*selectedEntity);
    if (!entity)
        return;

    const auto &components = engine.getComponentRegistry();
    const auto &assets = engine.getAssetManager().getRegistry();

    for (Binding &binding : bindings)
    {
        if (binding.type != Scene::FieldType::AssetRef)
            continue;

        const auto *component = components.find(binding.component);
        const auto *field = component ? Scene::findField(*component, binding.field) : nullptr;
        const auto current = components.getField(*entity, binding.component, binding.field);
        if (!field || !current)
            continue;

        std::vector<std::string> labels;
        assetChoices(assets, field->assetType, *current, labels, binding.options);
        ctx.setComboBoxItems(binding.control, labels);
        ctx.setComboBoxSelectedIndex(binding.control, findChoiceIndex(binding.options, *current));
        const int idx = findChoiceIndex(binding.options, *current);
        const bool isMissing = idx >= 0 && static_cast<std::size_t>(idx) < labels.size() &&
                               (labels[static_cast<std::size_t>(idx)].find("(missing)") != std::string::npos ||
                                labels[static_cast<std::size_t>(idx)].find("<Missing") != std::string::npos);
        styleInputField(ctx, binding.control, *themeSpec, isMissing);
    }
}

void InspectorPanel::refreshValues(Context &ctx, Engine &engine)
{
    if (boundGeneration != engine.getSceneGeneration())
        return;

    const bool playing = engine.isPlaying();
    for (const Binding &binding : bindings)
    {
        ctx.setEnabled(binding.control, !playing);
        if (ctx.isValid(binding.slider))
        {
            ctx.setEnabled(binding.slider, !playing);
        }
    }
    if (!selectedEntity)
    {
        return;
    }

    Scene::Scene *scene = engine.getActiveScene();
    std::optional<flecs::entity> entity;
    if (scene)
    {
        entity = scene->findEntity(*selectedEntity);
    }
    if (!entity)
    {
        return;
    }

    const Scene::ComponentRegistry &registry = engine.getComponentRegistry();
    const Assets::AssetRegistry &assetRegistry = engine.getAssetManager().getRegistry();
    for (const Binding &binding : bindings)
    {
        if (binding.component == "Transform" && isNumericField(binding.type))
        {
            continue;
        }
        const auto current = registry.getField(*entity, binding.component, binding.field);
        if (!current)
        {
            continue;
        }
        if (ctx.isValid(binding.editButton) && std::holds_alternative<std::string>(*current))
        {
            const std::string &path = std::get<std::string>(*current);
            const auto *record = path.empty() ? nullptr : assetRegistry.findByPath(path);
            const bool canEdit = !playing && record && !record->missing && assetEditorRegistry().canEdit(record->type);
            ctx.setEnabled(binding.editButton, canEdit);
            ctx.setIconColor(binding.editIcon, canEdit ? themeSpec->base.text : themeSpec->base.textDisabled);
            if (canEdit)
                ctx.setTooltip(binding.editButton, "Edit " + record->path);
            else if (playing)
                ctx.setTooltip(binding.editButton, "Stop Play mode to edit asset");
            else if (!path.empty())
                ctx.setTooltip(binding.editButton, "Asset file is missing");
            else
                ctx.setTooltip(binding.editButton, "Assign an asset to edit");
        }
        const bool sliderActive = ctx.isValid(binding.slider) && ctx.isActive(binding.slider);
        if (!playing && (ctx.isFocused(binding.control) || ctx.isActive(binding.control) || sliderActive))
        {
            continue;
        }

        if (binding.type == Scene::FieldType::Float)
        {
            const double value = toInspectorUnits(std::get<float>(*current), binding.hint);
            if (std::abs(ctx.numericValue(binding.control) - value) > 0.000001)
            {
                ctx.setNumericValue(binding.control, value);
            }
            if (ctx.isValid(binding.slider))
            {
                const float clamped = std::clamp(static_cast<float>(value), binding.sliderMin, binding.sliderMax);
                if (std::abs(ctx.sliderValue(binding.slider) - clamped) > 0.000001f)
                {
                    ctx.setSliderValue(binding.slider, clamped);
                }
            }
        }
        else if (binding.type == Scene::FieldType::Int)
        {
            const double value = std::get<int>(*current);
            if (std::abs(ctx.numericValue(binding.control) - value) > 0.000001)
            {
                ctx.setNumericValue(binding.control, value);
            }
        }
        else if (binding.type == Scene::FieldType::Vec3 || binding.type == Scene::FieldType::Color)
        {
            const double value =
                toInspectorUnits(getVectorAxis(std::get<glm::vec3>(*current), binding.axis), binding.hint);
            if (std::abs(ctx.numericValue(binding.control) - value) > 0.000001)
            {
                ctx.setNumericValue(binding.control, value);
            }
        }
        else if (binding.type == Scene::FieldType::Bool)
        {
            const bool value = std::get<bool>(*current);
            if (ctx.isChecked(binding.control) != value)
            {
                ctx.setChecked(binding.control, value);
            }
        }
        else if (binding.type == Scene::FieldType::String)
        {
            const std::string &value = std::get<std::string>(*current);
            if (ctx.text(binding.control) != value)
            {
                ctx.setText(binding.control, value);
            }
        }
        else if (binding.type == Scene::FieldType::Enum || binding.type == Scene::FieldType::AssetRef ||
                 binding.type == Scene::FieldType::EntityRef)
        {
            const int index = findChoiceIndex(binding.options, *current);
            if (ctx.comboBoxSelectedIndex(binding.control) != index)
            {
                ctx.setComboBoxSelectedIndex(binding.control, index);
            }
        }
    }

    auto valuesMatch = [](const Scene::FieldValue &a, const Scene::FieldValue &b) -> bool {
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
    };

    for (const ResetBinding &reset : resetBindings)
    {
        if (!ctx.isValid(reset.button))
            continue;
        const auto current = registry.getField(*entity, reset.component, reset.field);
        const bool show = !playing && current && !valuesMatch(*current, reset.defaultValue);
        ctx.setVisible(reset.button, show);
        ctx.setEnabled(reset.button, !playing);
    }
}
} // namespace Cthulhu::Editor
