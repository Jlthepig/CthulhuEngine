#pragma once

#include <string_view>

#include "OctoGui/Context.h"
#include "editorTheme.hpp"

namespace Cthulhu::Editor
{
struct IconButton
{
    octogui::NodeHandle button{};
    octogui::NodeHandle icon{};
};

struct TitledPanel
{
    octogui::NodeHandle panel{};
    octogui::NodeHandle header{};
    octogui::NodeHandle headerIcon{};
    octogui::NodeHandle heading{};
    octogui::NodeHandle headerSeparator{};
    octogui::NodeHandle body{};
    IconButton action{};
};

struct ComponentSection
{
    octogui::NodeHandle card{};
    octogui::NodeHandle header{};
    octogui::NodeHandle toggleButton{};
    octogui::NodeHandle chevronIcon{};
    octogui::NodeHandle componentIcon{};
    octogui::NodeHandle titleLabel{};
    octogui::NodeHandle removeButton{};
    octogui::NodeHandle removeIcon{};
    octogui::NodeHandle body{};
    bool collapsed = false;
};

void stylePanelFrame(octogui::Context &ctx,
                     octogui::NodeHandle panel,
                     const EditorThemeSpec &spec,
                     const EditorThemeTextures &textures);

TitledPanel createTitledPanel(octogui::Context &ctx,
                              octogui::NodeHandle pane,
                              std::string_view icon,
                              std::string_view title,
                              bool withAction = false);

void styleTitledPanel(octogui::Context &ctx,
                      const TitledPanel &titled,
                      const EditorThemeSpec &spec,
                      const EditorThemeTextures &textures,
                      std::string_view prefix,
                      std::string_view baseTitle);

ComponentSection createComponentSection(octogui::Context &ctx,
                                        octogui::NodeHandle parent,
                                        std::string_view icon,
                                        std::string_view title,
                                        bool removable,
                                        const EditorThemeSpec &spec);

void styleComponentSection(octogui::Context &ctx, const ComponentSection &section, const EditorThemeSpec &spec);

void styleGhostButton(octogui::Context &ctx,
                      octogui::NodeHandle button,
                      const EditorThemeSpec &spec = editorThemeSpec(EditorThemeId::Dark));

IconButton createResetButton(octogui::Context &ctx,
                             octogui::NodeHandle parent,
                             const EditorThemeSpec &spec = editorThemeSpec(EditorThemeId::Dark),
                             bool alignTop = false);

void styleResetButton(octogui::Context &ctx,
                      const IconButton &reset,
                      const EditorThemeSpec &spec = editorThemeSpec(EditorThemeId::Dark));

enum class ButtonRole
{
    Neutral, // standard raised button
    Primary, // the main action << accent fill
    Destructive, // removes or discards something << red tint
    Ghost, // cancel / dismiss << no fill until hovered
};

void styleButtonRole(octogui::Context &ctx,
                     octogui::NodeHandle button,
                     ButtonRole role,
                     const EditorThemeSpec &spec = editorThemeSpec(EditorThemeId::Dark));

void styleInputField(octogui::Context &ctx, octogui::NodeHandle node, const EditorThemeSpec &spec, bool danger = false);

void styleCheckboxControl(octogui::Context &ctx, octogui::NodeHandle node, const EditorThemeSpec &spec);

void styleSplitter(octogui::Context &ctx,
                   octogui::NodeHandle split,
                   const EditorThemeSpec &spec = editorThemeSpec(EditorThemeId::Dark));
} // namespace Cthulhu::Editor
