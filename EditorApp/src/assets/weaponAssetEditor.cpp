#include "weaponAssetEditor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "editorMetrics.hpp"
#include "engine.hpp"
#include "project.hpp"
#include "session.hpp"

using namespace octogui;

namespace Cthulhu::Editor
{
namespace
{
std::string formatNumber(const char *fmt, double value)
{
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), fmt, value);
    return std::string(buffer);
}

NodeHandle addFieldRow(Context &ctx, NodeHandle parent, std::string_view labelText, NodeHandle &labelOut)
{
    const NodeHandle row = ctx.createContainer(parent);
    auto layout = ctx.layoutStyle(row);
    layout.mode = LayoutMode::Horizontal;
    layout.verticalAlignment = Alignment::Center;
    layout.minSize = Vec2{0.0f, ControlHeight};
    layout.preferredSize = Vec2{0.0f, ControlHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    layout.gap = SpaceM;

    labelOut = ctx.createLabel(row, labelText);
    auto labelLayout = ctx.layoutStyle(labelOut);
    labelLayout.minSize = Vec2{148.0f, ControlHeight};
    labelLayout.preferredSize = Vec2{148.0f, ControlHeight};
    labelLayout.maxSize = Vec2{148.0f, ControlHeight};
    ctx.setTextAlign(labelOut, TextAlign::Start, TextAlign::Center);
    return row;
}

NodeHandle addNumericField(Context &ctx,
                           NodeHandle parent,
                           std::string_view labelText,
                           double initialValue,
                           NumericInputType type,
                           double minValue,
                           double maxValue,
                           double step,
                           const EditorThemeSpec &spec,
                           NodeHandle &labelOut,
                           IconButton &resetOut)
{
    const NodeHandle row = addFieldRow(ctx, parent, labelText, labelOut);
    const NodeHandle input = ctx.createNumericInput(row, initialValue, type);
    ctx.setFontSlot(input, FontSlot::Monospace);
    ctx.setNumericRange(input, minValue, maxValue);
    ctx.setNumericStep(input, step);
    styleInputField(ctx, input, spec);

    auto layout = ctx.layoutStyle(input);
    layout.minSize = Vec2{110.0f, ControlHeight};
    layout.preferredSize = Vec2{0.0f, ControlHeight};
    layout.maxSize = Vec2{InfiniteLayoutSize, ControlHeight};
    resetOut = createResetButton(ctx, row, spec);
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

WeaponAssetEditor::WeaponAssetEditor(Assets::AssetId id, std::string_view resourcePath) : id(id)
{
    setPath(resourcePath);
}

void WeaponAssetEditor::setPath(std::string_view newPath)
{
    path.assign(newPath);
    const std::size_t slash = newPath.find_last_of('/');
    titleText.assign(slash == std::string_view::npos ? newPath : newPath.substr(slash + 1));
    if (titleText.empty())
        titleText = "Weapon";
}

bool WeaponAssetEditor::load(Engine &engine, std::string &error)
{
    const auto *project = engine.getProject();
    if (!project)
    {
        error = "No active project.";
        return false;
    }

    const auto *record = engine.getAssetManager().getRegistry().findById(id);
    if (!record || record->type != Assets::AssetType::Weapon)
    {
        error = "Weapon asset record not found.";
        return false;
    }
    if (record->missing)
    {
        error = "Weapon definition file is missing.";
        return false;
    }

    setPath(record->path);
    const auto filePath = project->resolveResourcePath(record->path);
    if (!filePath)
    {
        error = "Weapon definition path is outside the project.";
        return false;
    }

    const auto loaded = Assets::loadWeaponDefinitionFile(*filePath);
    if (!loaded)
    {
        error = "Failed to load weapon definition from disk.";
        return false;
    }

    saved = *loaded;
    draft = *loaded;
    return true;
}

void WeaponAssetEditor::build(Context &ctx, NodeHandle parent)
{
    const auto &spec = editorThemeSpec(EditorThemeId::Dark);

    auto parentLayout = ctx.layoutStyle(parent);
    parentLayout.mode = LayoutMode::Horizontal;
    parentLayout.verticalAlignment = Alignment::Stretch;
    parentLayout.padding = Padding{SpaceL};
    parentLayout.gap = SpaceL;

    detailsScroll = ctx.createContainer(parent);
    auto detailsLayout = ctx.layoutStyle(detailsScroll);
    detailsLayout.mode = LayoutMode::Vertical;
    detailsLayout.horizontalAlignment = Alignment::Stretch;
    detailsLayout.scrollY = true;
    detailsLayout.gap = SpaceM;
    detailsLayout.minSize = Vec2{280.0f, 0.0f};
    detailsLayout.preferredSize = Vec2{0.0f, 0.0f};
    detailsLayout.maxSize = Vec2{InfiniteLayoutSize, InfiniteLayoutSize};

    combatSection = createComponentSection(ctx, detailsScroll, "weapon", "Combat", false, spec);
    fireRateInput = addNumericField(ctx,
                                    combatSection.body,
                                    "Fire Rate (shots/s)",
                                    draft.fireRate,
                                    NumericInputType::Float,
                                    0.01,
                                    1000.0,
                                    0.5,
                                    spec,
                                    fieldLabels[0],
                                    resetButtons[0]);
    maxRangeInput = addNumericField(ctx,
                                    combatSection.body,
                                    "Max Range (m)",
                                    draft.maxRange,
                                    NumericInputType::Float,
                                    0.1,
                                    10000.0,
                                    5.0,
                                    spec,
                                    fieldLabels[1],
                                    resetButtons[1]);
    damageInput = addNumericField(ctx,
                                  combatSection.body,
                                  "Damage",
                                  draft.damage,
                                  NumericInputType::Float,
                                  0.0,
                                  100000.0,
                                  1.0,
                                  spec,
                                  fieldLabels[2],
                                  resetButtons[2]);

    ammoSection = createComponentSection(ctx, detailsScroll, "sliders", "Ammunition", false, spec);
    magazineSizeInput = addNumericField(ctx,
                                        ammoSection.body,
                                        "Magazine Size",
                                        draft.magazineSize,
                                        NumericInputType::Integer,
                                        1.0,
                                        10000.0,
                                        1.0,
                                        spec,
                                        fieldLabels[3],
                                        resetButtons[3]);
    startingReserveInput = addNumericField(ctx,
                                           ammoSection.body,
                                           "Starting Reserve",
                                           draft.startingReserve,
                                           NumericInputType::Integer,
                                           0.0,
                                           100000.0,
                                           5.0,
                                           spec,
                                           fieldLabels[4],
                                           resetButtons[4]);
    reloadTimeInput = addNumericField(ctx,
                                      ammoSection.body,
                                      "Reload Time (s)",
                                      draft.reloadTime,
                                      NumericInputType::Float,
                                      0.0,
                                      60.0,
                                      0.1,
                                      spec,
                                      fieldLabels[5],
                                      resetButtons[5]);

    // Right column: compact live Derived Stats summary card
    const NodeHandle statsColumn = ctx.createContainer(parent);
    auto colLayout = ctx.layoutStyle(statsColumn);
    colLayout.mode = LayoutMode::Vertical;
    colLayout.horizontalAlignment = Alignment::Stretch;
    colLayout.verticalAlignment = Alignment::Start;
    colLayout.minSize = Vec2{264.0f, 0.0f};
    colLayout.preferredSize = Vec2{276.0f, 0.0f};
    colLayout.maxSize = Vec2{276.0f, InfiniteLayoutSize};

    statsCard = ctx.createPanel(statsColumn);
    auto cardLayout = ctx.layoutStyle(statsCard);
    cardLayout.mode = LayoutMode::Vertical;
    cardLayout.horizontalAlignment = Alignment::Stretch;
    cardLayout.verticalAlignment = Alignment::Start;
    cardLayout.fitContentY = true;
    cardLayout.padding = Padding{SpaceL};
    cardLayout.gap = SpaceM;

    statsHeading = ctx.createLabel(statsCard, "Derived Stats");
    ctx.setFontSlot(statsHeading, FontSlot::Secondary);
    ctx.layoutStyle(statsHeading).preferredSize = Vec2{0.0f, RowHeight};

    statsSeparator = ctx.createSeparator(statsCard);
    ctx.setSeparatorOrientation(statsSeparator, SeparatorOrientation::Horizontal);

    constexpr std::array<std::string_view, 5> statTitles{
        "Burst DPS",
        "Shot Interval",
        "Mag Dump Time",
        "Sustained DPS",
        "Total Starting Ammo",
    };

    for (std::size_t i = 0; i < statTitles.size(); ++i)
    {
        const NodeHandle row = ctx.createContainer(statsCard);
        auto rowLayout = ctx.layoutStyle(row);
        rowLayout.mode = LayoutMode::Horizontal;
        rowLayout.verticalAlignment = Alignment::Center;
        rowLayout.minSize = Vec2{0.0f, RowHeight};
        rowLayout.preferredSize = Vec2{0.0f, RowHeight};
        rowLayout.maxSize = Vec2{InfiniteLayoutSize, RowHeight};
        rowLayout.gap = SpaceS;

        statNameLabels[i] = ctx.createLabel(row, statTitles[i]);
        ctx.layoutStyle(statNameLabels[i]).preferredSize = Vec2{0.0f, RowHeight};
        ctx.setTextAlign(statNameLabels[i], TextAlign::Start, TextAlign::Center);

        const NodeHandle spacer = ctx.createContainer(row);
        auto spacerLayout = ctx.layoutStyle(spacer);
        spacerLayout.minSize = Vec2{0.0f, 0.0f};
        spacerLayout.preferredSize = Vec2{0.0f, 0.0f};
        spacerLayout.maxSize = Vec2{InfiniteLayoutSize, RowHeight};

        statValueLabels[i] = ctx.createLabel(row, "-");
        ctx.setFontSlot(statValueLabels[i], FontSlot::Monospace);
        auto valLayout = ctx.layoutStyle(statValueLabels[i]);
        valLayout.minSize = Vec2{92.0f, RowHeight};
        valLayout.preferredSize = Vec2{92.0f, RowHeight};
        valLayout.maxSize = Vec2{92.0f, RowHeight};
        ctx.setTextAlign(statValueLabels[i], TextAlign::End, TextAlign::Center);
    }

    refreshDerivedStats(ctx);
}

void WeaponAssetEditor::applyTheme(Context &ctx, const EditorThemeSpec &spec)
{
    styleComponentSection(ctx, combatSection, spec);
    styleComponentSection(ctx, ammoSection, spec);
    for (const auto &reset : resetButtons)
        styleResetButton(ctx, reset, spec);

    for (NodeHandle label : fieldLabels)
        ctx.style(label).all.text = spec.base.textMuted;

    for (NodeHandle input :
         {fireRateInput, maxRangeInput, damageInput, magazineSizeInput, startingReserveInput, reloadTimeInput})
        styleInputField(ctx, input, spec);

    auto cardStyle = ctx.style(statsCard);
    cardStyle.all.background = spec.panelBgSecondary;
    cardStyle.all.border = spec.base.border;
    cardStyle.borderWidth = 1.0f;
    cardStyle.cornerRadius = spec.base.panelRadius;
    cardStyle.shadow = ShadowStyle{};

    ctx.style(statsHeading).all.text = spec.panelTitleText;
    ctx.style(statsSeparator).all.background = spec.base.border;
    ctx.style(statsSeparator).all.border = spec.base.border;

    for (NodeHandle name : statNameLabels)
        ctx.style(name).all.text = spec.base.textMuted;
    for (NodeHandle val : statValueLabels)
        ctx.style(val).all.text = spec.base.text;
}

void WeaponAssetEditor::syncResetButtons(Context &ctx, bool canEdit)
{
    const Assets::WeaponDefinition defaults{};
    const std::array<bool, 6> modified{
        std::fabs(draft.fireRate - defaults.fireRate) > 1e-4f,
        std::fabs(draft.maxRange - defaults.maxRange) > 1e-4f,
        std::fabs(draft.damage - defaults.damage) > 1e-4f,
        draft.magazineSize != defaults.magazineSize,
        draft.startingReserve != defaults.startingReserve,
        std::fabs(draft.reloadTime - defaults.reloadTime) > 1e-4f,
    };

    for (std::size_t i = 0; i < resetButtons.size(); ++i)
    {
        if (!ctx.isValid(resetButtons[i].button))
            continue;
        ctx.setVisible(resetButtons[i].button, canEdit && modified[i]);
        ctx.setEnabled(resetButtons[i].button, canEdit);
    }
}

void WeaponAssetEditor::update(Context &ctx, Engine &, Scribe::Session &, bool canEdit)
{
    updateSectionToggle(ctx, combatSection);
    updateSectionToggle(ctx, ammoSection);

    for (NodeHandle input :
         {fireRateInput, maxRangeInput, damageInput, magazineSizeInput, startingReserveInput, reloadTimeInput})
        ctx.setEnabled(input, canEdit);

    syncResetButtons(ctx, canEdit);
    if (!canEdit)
        return;

    const Assets::WeaponDefinition defaults{};
    for (std::size_t i = 0; i < resetButtons.size(); ++i)
    {
        if (!ctx.isEnabled(resetButtons[i].button))
            continue;
        if (!ctx.isClicked(resetButtons[i].button))
            continue;

        switch (i)
        {
            case 0: draft.fireRate = defaults.fireRate; break;
            case 1: draft.maxRange = defaults.maxRange; break;
            case 2: draft.damage = defaults.damage; break;
            case 3: draft.magazineSize = defaults.magazineSize; break;
            case 4: draft.startingReserve = defaults.startingReserve; break;
            case 5: draft.reloadTime = defaults.reloadTime; break;
        }
        syncInputsFromDraft(ctx);
        refreshDerivedStats(ctx);
        syncResetButtons(ctx, canEdit);
        return;
    }

    const Assets::WeaponDefinition previous = draft;
    syncDraftFromInputs(ctx);
    if (draft != previous)
        refreshDerivedStats(ctx);
    syncResetButtons(ctx, canEdit);
}

bool WeaponAssetEditor::save(Context &ctx, Engine &, Scribe::Session &session, std::string &error)
{
    syncDraftFromInputs(ctx);
    refreshDerivedStats(ctx);
    syncResetButtons(ctx, true);

    if (!Assets::isValidWeaponDefinition(draft))
    {
        error = "One or more weapon values are out of range.";
        return false;
    }

    const auto result = session.saveWeaponDefinition(id, draft);
    if (!result.ok())
    {
        error = result.error.empty() ? "Failed to save weapon definition." : result.error;
        return false;
    }

    saved = draft;
    return true;
}

bool WeaponAssetEditor::revert(Context &ctx, Engine &engine, std::string &error)
{
    if (!load(engine, error))
        return false;

    syncInputsFromDraft(ctx);
    refreshDerivedStats(ctx);
    syncResetButtons(ctx, true);
    return true;
}

void WeaponAssetEditor::onAssetMoved(std::string_view newPath)
{
    setPath(newPath);
}

void WeaponAssetEditor::syncInputsFromDraft(Context &ctx)
{
    ctx.setNumericValue(fireRateInput, draft.fireRate);
    ctx.setNumericValue(maxRangeInput, draft.maxRange);
    ctx.setNumericValue(damageInput, draft.damage);
    ctx.setNumericValue(magazineSizeInput, draft.magazineSize);
    ctx.setNumericValue(startingReserveInput, draft.startingReserve);
    ctx.setNumericValue(reloadTimeInput, draft.reloadTime);
}

void WeaponAssetEditor::syncDraftFromInputs(const Context &ctx)
{
    const auto readFloat = [&](NodeHandle input, float fallback) {
        const double value = ctx.numericValue(input);
        return std::isfinite(value) ? static_cast<float>(value) : fallback;
    };
    const auto readInt = [&](NodeHandle input, int fallback) {
        const double value = ctx.numericValue(input);
        return std::isfinite(value) ? static_cast<int>(std::llround(value)) : fallback;
    };

    draft.fireRate = readFloat(fireRateInput, draft.fireRate);
    draft.maxRange = readFloat(maxRangeInput, draft.maxRange);
    draft.damage = readFloat(damageInput, draft.damage);
    draft.magazineSize = readInt(magazineSizeInput, draft.magazineSize);
    draft.startingReserve = readInt(startingReserveInput, draft.startingReserve);
    draft.reloadTime = readFloat(reloadTimeInput, draft.reloadTime);
}

void WeaponAssetEditor::refreshDerivedStats(Context &ctx)
{
    const double rate = draft.fireRate > 0.0f ? static_cast<double>(draft.fireRate) : 0.0;
    const double dmg = draft.damage >= 0.0f ? static_cast<double>(draft.damage) : 0.0;
    const double mag = draft.magazineSize >= 1 ? static_cast<double>(draft.magazineSize) : 0.0;
    const double reload = draft.reloadTime >= 0.0f ? static_cast<double>(draft.reloadTime) : 0.0;

    const double burstDps = dmg * rate;
    const double shotMs = rate > 0.0 ? 1000.0 / rate : 0.0;
    const double magDump = rate > 0.0 ? mag / rate : 0.0;
    const double cycle = magDump + reload;
    const double sustainedDps = cycle > 0.0 ? (mag * dmg) / cycle : 0.0;
    const int totalAmmo = std::max(0, draft.magazineSize) + std::max(0, draft.startingReserve);

    ctx.setText(statValueLabels[0], formatNumber("%.1f /s", burstDps));
    ctx.setText(statValueLabels[1], formatNumber("%.1f ms", shotMs));
    ctx.setText(statValueLabels[2], formatNumber("%.2f s", magDump));
    ctx.setText(statValueLabels[3], formatNumber("%.1f /s", sustainedDps));
    ctx.setText(statValueLabels[4], std::to_string(totalAmmo));
}

std::unique_ptr<AssetEditor> createWeaponAssetEditor(Assets::AssetId id, std::string_view resourcePath)
{
    return std::make_unique<WeaponAssetEditor>(id, resourcePath);
}
} // namespace Cthulhu::Editor