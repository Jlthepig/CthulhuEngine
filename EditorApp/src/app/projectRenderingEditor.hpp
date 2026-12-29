#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "OctoGui/Context.h"
#include "editorTheme.hpp"
#include "editorPanels.hpp"
#include "projectRendering.hpp"

namespace Cthulhu::Scribe
{
class Session;
}

namespace Cthulhu::Editor
{
class ProjectRenderingEditor
{
  public:
    void build(octogui::Context &ctx, octogui::NodeHandle page, const Project::ProjectRenderingSettings &settings);
    void applyTheme(octogui::Context &ctx, const EditorThemeSpec &spec);
    void update(octogui::Context &ctx, octogui::NodeHandle activated, bool canEdit);
    void setEditable(octogui::Context &ctx, bool canEdit);
    void appendControls(std::vector<octogui::NodeHandle> &controls) const;

    [[nodiscard]] bool dirty() const noexcept
    {
        return draft != saved;
    }

    [[nodiscard]] std::string apply(octogui::Context &ctx, Scribe::Session &session);
    void revert(octogui::Context &ctx);
    void showNotice(octogui::Context &ctx, std::string_view text, bool isError = false) const;

  private:
    using Handle = octogui::NodeHandle;
    using Context = octogui::Context;

    void syncControls(Context &ctx);
    void syncResetButtons(Context &ctx, bool canEdit);

    Project::ProjectRenderingSettings saved{};
    Project::ProjectRenderingSettings draft{};

    Handle pipelineCombo{};
    Handle smaaCheckbox{};
    Handle msaaModeCombo{};
    Handle dirShadowResCombo{};
    Handle dirShadowCascadesCombo{};
    Handle localShadowResCombo{};
    Handle aoTechniqueCombo{};
    Handle ssaoQualityCombo{};
    Handle ssrQualityCombo{};
    std::array<Handle, 3> clearColorInputs{};
    std::array<IconButton, 10> resetButtons{};
    Handle revertButton{};
    Handle noticeLabel{};

    std::vector<Handle> staticMutedLabels;
    const EditorThemeSpec *themeSpec = &editorThemeSpec(EditorThemeId::Dark);
};
} // namespace Cthulhu::Editor