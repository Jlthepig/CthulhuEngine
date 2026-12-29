#include "projectRenderingEditor.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "editorMetrics.hpp"
#include "editorPanels.hpp"
#include "session.hpp"

namespace Cthulhu::Editor
{
using namespace octogui;
using namespace Project;

namespace
{
NodeHandle makeRow(Context &ctx, NodeHandle parent)
{
    const auto node = ctx.createContainer(parent);
    auto layout = ctx.layoutStyle(node);
    layout.mode = LayoutMode::Horizontal;
    layout.verticalAlignment = Alignment::Center;
    layout.preferredSize = Vec2{0.0f, ControlHeight};
    layout.padding = Padding{SpaceM, 0.0f};
    layout.gap = SpaceM;
    return node;
}

NodeHandle makeMutedLabel(Context &ctx, NodeHandle parent, std::string_view text)
{
    const auto label = ctx.createLabel(parent, text);
    ctx.style(label).all.text = ctx.theme().textMuted;
    ctx.layoutStyle(label).clip = true;
    return label;
}

void configureComboLayout(Context &ctx, NodeHandle combo)
{
    auto layout = ctx.layoutStyle(combo);
    layout.minSize = Vec2{180.0f, ControlHeight};
    layout.preferredSize = Vec2{220.0f, ControlHeight};
    layout.maxSize = Vec2{260.0f, ControlHeight};
}

i32 resolutionToIndex(uint32_t resolution)
{
    for (std::size_t i = 0; i < shadowResolutionOptions.size(); ++i)
    {
        if (shadowResolutionOptions[i] == resolution)
            return static_cast<i32>(i);
    }
    return 2; // 1024 fallback
}

i32 cascadesToIndex(uint32_t cascades)
{
    for (std::size_t i = 0; i < shadowCascadeOptions.size(); ++i)
    {
        if (shadowCascadeOptions[i] == cascades)
            return static_cast<i32>(i);
    }
    return 3; // 4 cascades fallback
}
} // namespace

void ProjectRenderingEditor::build(Context &ctx, NodeHandle page, const ProjectRenderingSettings &settings)
{
    staticMutedLabels.clear();
    saved = draft = settings;

    const auto addLabeledRow = [&](NodeHandle parent, std::string_view labelText) {
        const auto row = makeRow(ctx, parent);
        const auto label = makeMutedLabel(ctx, row, labelText);
        ctx.layoutStyle(label).preferredSize = Vec2{168.0f, 0.0f};
        staticMutedLabels.push_back(label);
        return row;
    };

    const auto toolbar = makeRow(ctx, page);
    const auto summary = makeMutedLabel(ctx, toolbar, "Project-wide Kraken defaults and quality settings.");
    ctx.layoutStyle(summary).preferredSize = Vec2{};
    staticMutedLabels.push_back(summary);

    revertButton = ctx.createButton(toolbar, "Revert Changes");
    ctx.layoutStyle(revertButton).preferredSize = Vec2{136.0f, DialogButtonHeight};
    styleButtonRole(ctx, revertButton, ButtonRole::Ghost);

    noticeLabel = ctx.createLabel(page, "");
    ctx.layoutStyle(noticeLabel).preferredSize = Vec2{0.0f, RowHeight};
    ctx.layoutStyle(noticeLabel).clip = true;
    ctx.setVisible(noticeLabel, false);

    // Pipeline
    const auto pipelineSection = ctx.createCollapsibleSection(page, "Pipeline", true);
    const auto pipelineBody = ctx.collapsibleSectionContent(pipelineSection);

    const auto pipelineRow = addLabeledRow(pipelineBody, "Active Pipeline");
    pipelineCombo = ctx.createComboBox(pipelineRow, {"Kraken (Forward+)"}, 0);
    configureComboLayout(ctx, pipelineCombo);
    resetButtons[0] = createResetButton(ctx, pipelineRow, *themeSpec);

    // Anti-Aliasing
    const auto aaSection = ctx.createCollapsibleSection(page, "Anti-Aliasing", true);
    const auto aaBody = ctx.collapsibleSectionContent(aaSection);

    const auto smaaRow = addLabeledRow(aaBody, "SMAA");
    smaaCheckbox = ctx.createCheckbox(smaaRow, "", draft.smaaEnabled);
    auto smaaLayout = ctx.layoutStyle(smaaCheckbox);
    smaaLayout.minSize = Vec2{24.0f, ControlHeight};
    smaaLayout.preferredSize = Vec2{24.0f, ControlHeight};
    smaaLayout.verticalAlignment = Alignment::Center;
    resetButtons[1] = createResetButton(ctx, smaaRow, *themeSpec);

    const auto msaaRow = addLabeledRow(aaBody, "MSAA");
    msaaModeCombo = ctx.createComboBox(msaaRow, {"Off", "2x", "4x", "8x", "16x"}, 0);
    configureComboLayout(ctx, msaaModeCombo);
    resetButtons[2] = createResetButton(ctx, msaaRow, *themeSpec);

    // Shadows
    const auto shadowSection = ctx.createCollapsibleSection(page, "Shadows", true);
    const auto shadowBody = ctx.collapsibleSectionContent(shadowSection);

    const std::vector<std::string> resLabels{"256", "512", "1024", "2048", "4096"};
    const std::vector<std::string> cascadeLabels{"1", "2", "3", "4"};

    const auto dirResRow = addLabeledRow(shadowBody, "Directional Resolution");
    dirShadowResCombo = ctx.createComboBox(dirResRow, resLabels, 3);
    configureComboLayout(ctx, dirShadowResCombo);
    resetButtons[3] = createResetButton(ctx, dirResRow, *themeSpec);

    const auto cascadeRow = addLabeledRow(shadowBody, "Directional Cascades");
    dirShadowCascadesCombo = ctx.createComboBox(cascadeRow, cascadeLabels, 3);
    configureComboLayout(ctx, dirShadowCascadesCombo);
    resetButtons[4] = createResetButton(ctx, cascadeRow, *themeSpec);

    const auto localResRow = addLabeledRow(shadowBody, "Local Shadow Resolution");
    localShadowResCombo = ctx.createComboBox(localResRow, resLabels, 2);
    configureComboLayout(ctx, localShadowResCombo);
    resetButtons[5] = createResetButton(ctx, localResRow, *themeSpec);

    // Screen-Space Effects
    const auto effectsSection = ctx.createCollapsibleSection(page, "Screen-Space Effects", true);
    const auto effectsBody = ctx.collapsibleSectionContent(effectsSection);

    const std::vector<std::string> aoTechniqueLabels{"SSAO", "CORTAO"};
    const auto aoTechRow = addLabeledRow(effectsBody, "AO Technique");
    aoTechniqueCombo = ctx.createComboBox(aoTechRow, aoTechniqueLabels, 0);
    configureComboLayout(ctx, aoTechniqueCombo);
    resetButtons[6] = createResetButton(ctx, aoTechRow, *themeSpec);

    const std::vector<std::string> qualityLabels{"Off", "Low", "Medium", "High"};
    const auto ssaoRow = addLabeledRow(effectsBody, "SSAO Quality");
    ssaoQualityCombo = ctx.createComboBox(ssaoRow, qualityLabels, 2);
    configureComboLayout(ctx, ssaoQualityCombo);
    resetButtons[7] = createResetButton(ctx, ssaoRow, *themeSpec);

    const auto ssrRow = addLabeledRow(effectsBody, "SSR Quality");
    ssrQualityCombo = ctx.createComboBox(ssrRow, qualityLabels, 2);
    configureComboLayout(ctx, ssrQualityCombo);
    resetButtons[8] = createResetButton(ctx, ssrRow, *themeSpec);

    // Default Fallback Environment
    const auto fallbackSection = ctx.createCollapsibleSection(page, "Fallback Environment", true);
    const auto fallbackBody = ctx.collapsibleSectionContent(fallbackSection);

    const auto clearRow = addLabeledRow(fallbackBody, "Default Clear Color");
    constexpr std::array<std::string_view, 3> channelLabels{"R", "G", "B"};
    for (std::size_t i = 0; i < clearColorInputs.size(); ++i)
    {
        const auto chLabel = makeMutedLabel(ctx, clearRow, channelLabels[i]);
        ctx.layoutStyle(chLabel).preferredSize = Vec2{14.0f, 0.0f};
        staticMutedLabels.push_back(chLabel);

        clearColorInputs[i] = ctx.createNumericInput(clearRow, draft.clearColor[i]);
        ctx.layoutStyle(clearColorInputs[i]).preferredSize = Vec2{76.0f, ControlHeight};
        ctx.setNumericRange(clearColorInputs[i], 0.0, 1.0);
        ctx.setNumericStep(clearColorInputs[i], 0.02);
    }
    resetButtons[9] = createResetButton(ctx, clearRow, *themeSpec);

    syncControls(ctx);
    applyTheme(ctx, *themeSpec);
}

void ProjectRenderingEditor::applyTheme(Context &ctx, const EditorThemeSpec &spec)
{
    themeSpec = &spec;
    if (!ctx.isValid(pipelineCombo))
        return;

    styleButtonRole(ctx, revertButton, ButtonRole::Ghost, spec);
    for (const auto &reset : resetButtons)
        styleResetButton(ctx, reset, spec);
    for (const Handle label : staticMutedLabels)
        ctx.style(label).all.text = spec.base.textMuted;

    styleCheckboxControl(ctx, smaaCheckbox, spec);

    for (const Handle combo : {pipelineCombo,
                               msaaModeCombo,
                               dirShadowResCombo,
                               dirShadowCascadesCombo,
                               localShadowResCombo,
                               ssaoQualityCombo,
                               ssrQualityCombo,
                               aoTechniqueCombo})
    {
        styleInputField(ctx, combo, spec);
    }

    for (const Handle input : clearColorInputs)
    {
        styleInputField(ctx, input, spec);
        ctx.setFontSlot(input, FontSlot::Monospace);
    }

    ctx.style(noticeLabel).all.text = spec.base.textMuted;
}

void ProjectRenderingEditor::syncControls(Context &ctx)
{
    ctx.setComboBoxSelectedIndex(pipelineCombo, static_cast<i32>(draft.pipeline));
    ctx.setChecked(smaaCheckbox, draft.smaaEnabled);
    ctx.setComboBoxSelectedIndex(msaaModeCombo, static_cast<i32>(draft.msaaMode));
    ctx.setComboBoxSelectedIndex(dirShadowResCombo, resolutionToIndex(draft.directionalShadowResolution));
    ctx.setComboBoxSelectedIndex(dirShadowCascadesCombo, cascadesToIndex(draft.directionalShadowCascades));
    ctx.setComboBoxSelectedIndex(localShadowResCombo, resolutionToIndex(draft.localShadowResolution));
    ctx.setComboBoxSelectedIndex(ssaoQualityCombo, static_cast<i32>(draft.ssaoQuality));
    ctx.setComboBoxSelectedIndex(ssrQualityCombo, static_cast<i32>(draft.ssrQuality));
    ctx.setComboBoxSelectedIndex(aoTechniqueCombo, static_cast<i32>(draft.aoTechnique));

    for (std::size_t i = 0; i < clearColorInputs.size(); ++i)
    {
        if (std::abs(static_cast<float>(ctx.numericValue(clearColorInputs[i])) - draft.clearColor[i]) > 1e-5f)
            ctx.setNumericValue(clearColorInputs[i], draft.clearColor[i]);
    }
}

void ProjectRenderingEditor::syncResetButtons(Context &ctx, bool canEdit)
{
    const ProjectRenderingSettings defaults{};
    const bool colorDiff =
        std::abs(draft.clearColor[0] - defaults.clearColor[0]) > 1e-4f ||
        std::abs(draft.clearColor[1] - defaults.clearColor[1]) > 1e-4f ||
        std::abs(draft.clearColor[2] - defaults.clearColor[2]) > 1e-4f;
    const std::array<bool, 10> modified{
        draft.pipeline != defaults.pipeline,
        draft.smaaEnabled != defaults.smaaEnabled,
        draft.msaaMode != defaults.msaaMode,
        draft.directionalShadowResolution != defaults.directionalShadowResolution,
        draft.directionalShadowCascades != defaults.directionalShadowCascades,
        draft.localShadowResolution != defaults.localShadowResolution,
        draft.aoTechnique != defaults.aoTechnique,
        draft.ssaoQuality != defaults.ssaoQuality,
        draft.ssrQuality != defaults.ssrQuality,
        colorDiff,
    };

    for (std::size_t i = 0; i < resetButtons.size(); ++i)
    {
        if (!ctx.isValid(resetButtons[i].button))
            continue;
        ctx.setVisible(resetButtons[i].button, canEdit && modified[i]);
        ctx.setEnabled(resetButtons[i].button, canEdit);
    }
}

void ProjectRenderingEditor::setEditable(Context &ctx, bool canEdit)
{
    if (!ctx.isValid(pipelineCombo))
        return;

    for (const Handle control : {pipelineCombo,
                                 smaaCheckbox,
                                 msaaModeCombo,
                                 dirShadowResCombo,
                                 dirShadowCascadesCombo,
                                 localShadowResCombo,
                                 ssaoQualityCombo,
                                 ssrQualityCombo,
                                 aoTechniqueCombo})
    {
        ctx.setEnabled(control, canEdit);
    }

    for (const Handle input : clearColorInputs)
        ctx.setEnabled(input, canEdit);

    ctx.setEnabled(revertButton, canEdit && dirty());
    syncResetButtons(ctx, canEdit);
}

void ProjectRenderingEditor::appendControls(std::vector<NodeHandle> &controls) const
{
    controls.insert(controls.end(), {revertButton});
    for (const auto &reset : resetButtons)
        controls.push_back(reset.button);
    controls.insert(controls.end(),
                    {pipelineCombo,
                     smaaCheckbox,
                     msaaModeCombo,
                     dirShadowResCombo,
                     dirShadowCascadesCombo,
                     localShadowResCombo,
                     ssaoQualityCombo,
                     aoTechniqueCombo,
                     ssrQualityCombo,
                     clearColorInputs[0],
                     clearColorInputs[1],
                     clearColorInputs[2]});
}

void ProjectRenderingEditor::update(Context &ctx, NodeHandle activated, bool canEdit)
{
    if (!canEdit)
        return;

    const bool revertChosen =
        ctx.isEnabled(revertButton) && (ctx.isClicked(revertButton) || activated == revertButton);
    if (revertChosen)
    {
        revert(ctx);
        return;
    }

    const ProjectRenderingSettings defaults{};
    for (std::size_t i = 0; i < resetButtons.size(); ++i)
    {
        if (!ctx.isEnabled(resetButtons[i].button))
            continue;
        if (!ctx.isClicked(resetButtons[i].button) && activated != resetButtons[i].button)
            continue;

        switch (i)
        {
            case 0: draft.pipeline = defaults.pipeline; break;
            case 1: draft.smaaEnabled = defaults.smaaEnabled; break;
            case 2: draft.msaaMode = defaults.msaaMode; break;
            case 3: draft.directionalShadowResolution = defaults.directionalShadowResolution; break;
            case 4: draft.directionalShadowCascades = defaults.directionalShadowCascades; break;
            case 5: draft.localShadowResolution = defaults.localShadowResolution; break;
            case 6: draft.aoTechnique = defaults.aoTechnique; break;
            case 7: draft.ssaoQuality = defaults.ssaoQuality; break;
            case 8: draft.ssrQuality = defaults.ssrQuality; break;
            case 9: draft.clearColor = defaults.clearColor; break;
        }
        syncControls(ctx);
        syncResetButtons(ctx, canEdit);
        showNotice(ctx, {}, false);
        ctx.setEnabled(revertButton, dirty());
        return;
    }

    ProjectRenderingSettings updated = draft;

    const i32 pipelineIdx = ctx.comboBoxSelectedIndex(pipelineCombo);
    if (pipelineIdx == 0)
        updated.pipeline = RenderPipelineType::KrakenForwardPlus;

    updated.smaaEnabled = ctx.isChecked(smaaCheckbox);

    const i32 msaaIdx = ctx.comboBoxSelectedIndex(msaaModeCombo);
    if (msaaIdx >= 0 && msaaIdx <= static_cast<i32>(MsaaMode::MSAA16x))
        updated.msaaMode = static_cast<MsaaMode>(msaaIdx);

    const i32 dirResIdx = ctx.comboBoxSelectedIndex(dirShadowResCombo);
    if (dirResIdx >= 0 && static_cast<std::size_t>(dirResIdx) < shadowResolutionOptions.size())
        updated.directionalShadowResolution = shadowResolutionOptions[static_cast<std::size_t>(dirResIdx)];

    const i32 cascadeIdx = ctx.comboBoxSelectedIndex(dirShadowCascadesCombo);
    if (cascadeIdx >= 0 && static_cast<std::size_t>(cascadeIdx) < shadowCascadeOptions.size())
        updated.directionalShadowCascades = shadowCascadeOptions[static_cast<std::size_t>(cascadeIdx)];

    const i32 localResIdx = ctx.comboBoxSelectedIndex(localShadowResCombo);
    if (localResIdx >= 0 && static_cast<std::size_t>(localResIdx) < shadowResolutionOptions.size())
        updated.localShadowResolution = shadowResolutionOptions[static_cast<std::size_t>(localResIdx)];

    const i32 aoTechIdx = ctx.comboBoxSelectedIndex(aoTechniqueCombo);
    if (aoTechIdx >= 0 && aoTechIdx <= static_cast<i32>(AmbientOcclusionTechnique::CORTAO))
        updated.aoTechnique = static_cast<AmbientOcclusionTechnique>(aoTechIdx);

    const i32 ssaoIdx = ctx.comboBoxSelectedIndex(ssaoQualityCombo);
    if (ssaoIdx >= 0 && ssaoIdx <= static_cast<i32>(EffectQuality::High))
        updated.ssaoQuality = static_cast<EffectQuality>(ssaoIdx);

    const i32 ssrIdx = ctx.comboBoxSelectedIndex(ssrQualityCombo);
    if (ssrIdx >= 0 && ssrIdx <= static_cast<i32>(EffectQuality::High))
        updated.ssrQuality = static_cast<EffectQuality>(ssrIdx);

    for (std::size_t i = 0; i < clearColorInputs.size(); ++i)
    {
        const float raw = static_cast<float>(ctx.numericValue(clearColorInputs[i]));
        const float clamped = std::clamp(raw, 0.0f, 1.0f);
        if (std::abs(clamped - updated.clearColor[i]) > 1e-5f)
            updated.clearColor[i] = clamped;
    }

    if (updated != draft)
    {
        draft = updated;
        showNotice(ctx, {}, false);
    }

    ctx.setEnabled(revertButton, dirty());
    syncResetButtons(ctx, canEdit);
}

std::string ProjectRenderingEditor::apply(Context &ctx, Scribe::Session &session)
{
    const auto result = session.setProjectRendering(draft);
    if (!result.ok())
    {
        showNotice(ctx, result.error, true);
        return result.error;
    }

    saved = draft;
    syncControls(ctx);
    ctx.setEnabled(revertButton, false);
    syncResetButtons(ctx, true);
    showNotice(ctx, "Saved rendering settings.", false);
    return {};
}

void ProjectRenderingEditor::revert(Context &ctx)
{
    draft = saved;
    syncControls(ctx);
    ctx.setEnabled(revertButton, false);
    syncResetButtons(ctx, true);
    showNotice(ctx, "Reverted unsaved rendering changes.", false);
}

void ProjectRenderingEditor::showNotice(Context &ctx, std::string_view text, bool isError) const
{
    ctx.setText(noticeLabel, text);
    ctx.setTooltip(noticeLabel, text);
    ctx.style(noticeLabel).all.text = isError ? themeSpec->dangerColor : themeSpec->base.textMuted;
    ctx.setVisible(noticeLabel, !text.empty());
}
} // namespace Cthulhu::Editor