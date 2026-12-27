#include "editorPanels.hpp"
#include "editorMetrics.hpp"

#include <string>

using namespace octogui;

namespace Cthulhu::Editor
{
void stylePanelFrame(Context &ctx, NodeHandle panel, const EditorThemeSpec &spec, const EditorThemeTextures &textures)
{
    auto style = ctx.style(panel);
    style.all.background = spec.base.surface;
    style.all.gradient = spec.panelGradient;
    style.all.border = spec.base.border;
    style.borderWidth = spec.base.borderWidth;
    style.cornerRadius = spec.base.panelRadius;
    style.cornerStyle = spec.cornerStyle;
    style.bevel = spec.panelBevel;
    style.cornerRivets = spec.panelRivets;
    style.shadow = spec.panelShadow;
    if (spec.hasGrain && textures.grain.isValid())
        style.surfaceTexture = SurfaceTextureStyle{textures.grain, Vec2{128.0f, 128.0f}, Color::white()};
    else
        style.surfaceTexture = SurfaceTextureStyle{};
}

TitledPanel createTitledPanel(Context &ctx,
                              NodeHandle pane,
                              std::string_view icon,
                              std::string_view title,
                              bool withAction)
{
    TitledPanel out{};
    out.panel = ctx.createPanel(pane);

    auto panelLayout = ctx.layoutStyle(out.panel);
    panelLayout.mode = LayoutMode::Vertical;
    panelLayout.horizontalAlignment = Alignment::Stretch;
    panelLayout.verticalAlignment = Alignment::Stretch;
    panelLayout.gap = 0.0f;
    panelLayout.padding = Padding{};
    panelLayout.clip = true;

    out.header = ctx.createContainer(out.panel);
    auto headerLayout = ctx.layoutStyle(out.header);
    headerLayout.mode = LayoutMode::Horizontal;
    headerLayout.gap = SpaceS;
    headerLayout.padding = Padding{SpaceM, 0.0f};
    headerLayout.verticalAlignment = Alignment::Center;
    headerLayout.minSize = Vec2{0.0f, PanelHeaderHeight};
    headerLayout.preferredSize = Vec2{0.0f, PanelHeaderHeight};
    headerLayout.maxSize = Vec2{InfiniteLayoutSize, PanelHeaderHeight};

    out.headerIcon = ctx.createIcon(out.header, icon);
    ctx.setIconSize(out.headerIcon, IconSize);

    out.heading = ctx.createLabel(out.header, title);
    ctx.setFontSlot(out.heading, FontSlot::Secondary);
    {
        auto headingLayout = ctx.layoutStyle(out.heading);
        headingLayout.minSize = Vec2{0.0f, RowHeight};
        headingLayout.preferredSize = Vec2{0.0f, RowHeight};
    }

    if (withAction)
    {
        (void)ctx.createContainer(out.header);

        out.action.button = ctx.createButton(out.header, "");
        auto actionLayout = ctx.layoutStyle(out.action.button);
        actionLayout.mode = LayoutMode::Horizontal;
        actionLayout.horizontalAlignment = Alignment::Center;
        actionLayout.verticalAlignment = Alignment::Center;
        actionLayout.padding = Padding{};
        actionLayout.minSize = Vec2{IconButtonSize, IconButtonSize};
        actionLayout.preferredSize = Vec2{IconButtonSize, IconButtonSize};
        actionLayout.maxSize = Vec2{IconButtonSize, IconButtonSize};

        out.action.icon = ctx.createIcon(out.action.button, "plus");
        ctx.setIconSize(out.action.icon, IconSize);
    }

    out.headerSeparator = ctx.createSeparator(out.panel);
    ctx.setSeparatorOrientation(out.headerSeparator, SeparatorOrientation::Horizontal);

    out.body = ctx.createContainer(out.panel);
    auto bodyLayout = ctx.layoutStyle(out.body);
    bodyLayout.mode = LayoutMode::Vertical;
    bodyLayout.horizontalAlignment = Alignment::Stretch;
    bodyLayout.verticalAlignment = Alignment::Stretch;
    bodyLayout.padding = Padding{SpaceM};
    bodyLayout.gap = SpaceS;
    bodyLayout.clip = true;

    styleTitledPanel(ctx, out, editorThemeSpec(EditorThemeId::Dark), {}, {}, title);
    return out;
}

void styleTitledPanel(Context &ctx,
                      const TitledPanel &titled,
                      const EditorThemeSpec &spec,
                      const EditorThemeTextures &textures,
                      std::string_view prefix,
                      std::string_view baseTitle)
{
    if (!ctx.isValid(titled.panel))
        return;

    stylePanelFrame(ctx, titled.panel, spec, textures);

    auto headerStyle = ctx.style(titled.header);
    headerStyle.all.background = spec.panelBgSecondary;
    headerStyle.all.gradient = spec.headerGradient;
    headerStyle.borderWidth = 0.0f;
    headerStyle.cornerRadius = 0.0f;
    headerStyle.shadow = ShadowStyle{};
    headerStyle.bevel = BevelStyle{spec.panelBevel.topEdge, Color::transparent(), Color::transparent()};

    ctx.setIconColor(titled.headerIcon, spec.ornamentPrimary);

    std::string fullTitle;
    if (!prefix.empty())
        fullTitle.append(prefix);
    fullTitle.append(baseTitle);
    if (ctx.text(titled.heading) != fullTitle)
        ctx.setText(titled.heading, fullTitle);
    ctx.style(titled.heading).all.text = spec.panelTitleText;

    if (ctx.isValid(titled.headerSeparator))
    {
        auto sepStyle = ctx.style(titled.headerSeparator);
        const Color sepColor = spec.base.border.withAlpha(spec.base.border.a * 0.70f);
        sepStyle.borderWidth = 1.0f;
        sepStyle.all.indicator = sepColor;
        sepStyle.all.background = Color::transparent();
        sepStyle.all.border = Color::transparent();
    }

    if (ctx.isValid(titled.action.button))
    {
        styleGhostButton(ctx, titled.action.button, spec);
        ctx.setIconColor(titled.action.icon, spec.panelTitleText);
    }

    if (ctx.isValid(titled.body))
    {
        auto bodyStyle = ctx.style(titled.body);
        bodyStyle.all.background = Color::transparent();
        bodyStyle.all.gradient = LinearGradient{};
        bodyStyle.all.border = Color::transparent();
        bodyStyle.borderWidth = 0.0f;
        bodyStyle.bevel = BevelStyle{};
        bodyStyle.surfaceTexture = SurfaceTextureStyle{};
        bodyStyle.shadow = ShadowStyle{};
    }
}

ComponentSection createComponentSection(Context &ctx,
                                        NodeHandle parent,
                                        std::string_view icon,
                                        std::string_view title,
                                        bool removable,
                                        const EditorThemeSpec &spec)
{
    ComponentSection out{};
    out.card = ctx.createPanel(parent);
    auto cardLayout = ctx.layoutStyle(out.card);
    cardLayout.mode = LayoutMode::Vertical;
    cardLayout.horizontalAlignment = Alignment::Stretch;
    cardLayout.verticalAlignment = Alignment::Start;
    cardLayout.fitContentY = true;
    cardLayout.padding = Padding{};
    cardLayout.gap = 0.0f;
    cardLayout.clip = true;

    out.header = ctx.createContainer(out.card);
    auto headerLayout = ctx.layoutStyle(out.header);
    headerLayout.mode = LayoutMode::Horizontal;
    headerLayout.horizontalAlignment = Alignment::Stretch;
    headerLayout.verticalAlignment = Alignment::Center;
    headerLayout.padding = Padding{SpaceS, 0.0f};
    headerLayout.gap = SpaceXs;
    headerLayout.minSize = Vec2{0.0f, ComponentHeaderHeight};
    headerLayout.preferredSize = Vec2{0.0f, ComponentHeaderHeight};
    headerLayout.maxSize = Vec2{InfiniteLayoutSize, ComponentHeaderHeight};

    out.toggleButton = ctx.createButton(out.header, "");
    auto toggleLayout = ctx.layoutStyle(out.toggleButton);
    toggleLayout.mode = LayoutMode::Horizontal;
    toggleLayout.horizontalAlignment = Alignment::Start;
    toggleLayout.verticalAlignment = Alignment::Center;
    toggleLayout.padding = Padding{SpaceXs, 0.0f};
    toggleLayout.gap = SpaceS;
    toggleLayout.minSize = Vec2{0.0f, ComponentHeaderHeight};
    toggleLayout.preferredSize = Vec2{0.0f, ComponentHeaderHeight};
    toggleLayout.maxSize = Vec2{InfiniteLayoutSize, ComponentHeaderHeight};

    out.chevronIcon = ctx.createIcon(out.toggleButton, "chevron-down");
    ctx.setIconSize(out.chevronIcon, SmallIconSize);

    out.componentIcon = ctx.createIcon(out.toggleButton, icon);
    ctx.setIconSize(out.componentIcon, IconSize);

    out.titleLabel = ctx.createLabel(out.toggleButton, title);
    ctx.setFontSlot(out.titleLabel, FontSlot::Secondary);
    ctx.setTextAlign(out.titleLabel, TextAlign::Start, TextAlign::Center);

    if (removable)
    {
        out.removeButton = ctx.createButton(out.header, "");
        auto removeLayout = ctx.layoutStyle(out.removeButton);
        removeLayout.mode = LayoutMode::Horizontal;
        removeLayout.horizontalAlignment = Alignment::Center;
        removeLayout.verticalAlignment = Alignment::Center;
        removeLayout.padding = Padding{};
        removeLayout.minSize = Vec2{IconButtonSize, IconButtonSize};
        removeLayout.preferredSize = Vec2{IconButtonSize, IconButtonSize};
        removeLayout.maxSize = Vec2{IconButtonSize, IconButtonSize};
        ctx.setTooltip(out.removeButton, "Remove component");

        out.removeIcon = ctx.createIcon(out.removeButton, "trash");
        ctx.setIconSize(out.removeIcon, IconSize);
    }

    out.body = ctx.createContainer(out.card);
    auto bodyLayout = ctx.layoutStyle(out.body);
    bodyLayout.mode = LayoutMode::Vertical;
    bodyLayout.horizontalAlignment = Alignment::Stretch;
    bodyLayout.verticalAlignment = Alignment::Start;
    bodyLayout.fitContentY = true;
    bodyLayout.padding = Padding{SpaceM, SpaceS, SpaceM, SpaceM};
    bodyLayout.gap = SpaceS;

    styleComponentSection(ctx, out, spec);
    return out;
}

void styleComponentSection(Context &ctx, const ComponentSection &section, const EditorThemeSpec &spec)
{
    if (!ctx.isValid(section.card))
        return;

    auto cardStyle = ctx.style(section.card);
    cardStyle.all.background = spec.panelBgSecondary;
    cardStyle.all.gradient = LinearGradient{};
    cardStyle.all.border = spec.base.border;
    cardStyle.borderWidth = 1.0f;
    cardStyle.cornerRadius = spec.base.smallRadius;
    cardStyle.cornerStyle = spec.cornerStyle;
    cardStyle.bevel = spec.panelBevel;
    cardStyle.shadow = ShadowStyle{};

    auto headerStyle = ctx.style(section.header);
    headerStyle.all.background = spec.base.surfaceRaised;
    headerStyle.all.gradient = spec.headerGradient;
    headerStyle.borderWidth = 0.0f;
    headerStyle.cornerRadius = 0.0f;
    headerStyle.shadow = ShadowStyle{};
    headerStyle.bevel = BevelStyle{spec.panelBevel.topEdge, spec.base.border, Color::transparent()};
    if (spec.componentHeaderLeftAccent)
    {
        headerStyle.accentEdge = AccentEdgeStyle{spec.base.focus, 2.0f, 3.0f, AccentEdgeSide::Left};
    }
    else
    {
        headerStyle.accentEdge = AccentEdgeStyle{};
    }

    auto toggleStyle = ctx.style(section.toggleButton);
    toggleStyle.all.background = Color::transparent();
    toggleStyle.all.gradient = LinearGradient{};
    toggleStyle.borderWidth = 0.0f;
    toggleStyle.cornerRadius = 0.0f;
    toggleStyle.pressedOffsetY = 0.0f;
    toggleStyle.bevel = BevelStyle{};
    toggleStyle.shadow = ShadowStyle{};
    toggleStyle.focusRing = FocusRingStyle{};
    toggleStyle.hovered.background = spec.base.surfaceHovered.withAlpha(0.55f);
    toggleStyle.active.background = spec.base.surfaceActive.withAlpha(0.75f);

    ctx.setIconColor(section.chevronIcon, spec.base.textMuted);
    ctx.setIconColor(section.componentIcon, spec.ornamentPrimary);
    ctx.style(section.titleLabel).all.text = spec.panelTitleText;

    if (ctx.isValid(section.removeButton))
    {
        styleGhostButton(ctx, section.removeButton, spec);
        ctx.style(section.removeButton).hovered.background = spec.dangerColor.withAlpha(0.22f);
        ctx.style(section.removeButton).active.background = spec.dangerColor.withAlpha(0.34f);
        ctx.setIconColor(section.removeIcon, spec.base.textMuted);
    }
}

void styleGhostButton(Context &ctx, NodeHandle button, const EditorThemeSpec &spec)
{
    auto style = ctx.style(button);
    style.all.background = Color::transparent();
    style.all.gradient = LinearGradient{};
    style.all.border = Color::transparent();
    style.borderWidth = 0.0f;
    style.cornerRadius = spec.base.smallRadius;
    style.cornerStyle = spec.cornerStyle;
    style.bevel = BevelStyle{};
    style.shadow = ShadowStyle{};
    style.pressedOffsetY = 0.0f;
    style.hovered.background = spec.base.surfaceHovered;
    style.active.background = spec.base.surfaceActive;
    style.focused.border = spec.base.focus;
    style.all.text = spec.base.text;
    style.disabled.text = spec.base.textDisabled;
}

IconButton createResetButton(Context &ctx,
                             NodeHandle parent,
                             const EditorThemeSpec &spec,
                             bool alignTop)
{
    IconButton result;
    result.button = ctx.createButton(parent, "");
    ctx.setTooltip(result.button, "Reset to default");

    auto layout = ctx.layoutStyle(result.button);
    layout.mode = LayoutMode::Horizontal;
    layout.padding = Padding{};
    layout.horizontalAlignment = Alignment::Center;
    layout.verticalAlignment = alignTop ? Alignment::Start : Alignment::Center;
    layout.minSize = Vec2{20.0f, ControlHeight};
    layout.preferredSize = Vec2{20.0f, ControlHeight};
    layout.maxSize = Vec2{20.0f, ControlHeight};

    result.icon = ctx.createIcon(result.button, "refresh");
    ctx.setIconSize(result.icon, SmallIconSize);
    styleResetButton(ctx, result, spec);
    return result;
}

void styleResetButton(Context &ctx, const IconButton &reset, const EditorThemeSpec &spec)
{
    if (!ctx.isValid(reset.button))
        return;
    styleGhostButton(ctx, reset.button, spec);
    ctx.style(reset.button).focusRing = FocusRingStyle{};
    ctx.setIconColor(reset.icon, spec.base.textMuted);
}

void styleButtonRole(Context &ctx, NodeHandle button, ButtonRole role, const EditorThemeSpec &spec)
{
    const Theme &theme = spec.base;
    auto style = ctx.style(button);
    style.cornerStyle = spec.cornerStyle;

    switch (role)
    {
        case ButtonRole::Neutral:
            style.borderWidth = theme.borderWidth;
            style.cornerRadius = theme.controlRadius;
            style.pressedOffsetY = spec.pressedOffsetY;
            style.bevel = spec.controlBevel;
            style.shadow = spec.controlShadow;
            style.normal.background = theme.surfaceRaised;
            style.normal.gradient = spec.buttonNormalGradient;
            style.normal.border = theme.border;
            style.normal.text = theme.text;
            style.focused.background = theme.surfaceRaised;
            style.focused.gradient = spec.buttonNormalGradient;
            style.focused.border = theme.focus;
            style.focused.text = theme.text;
            style.hovered.background = theme.surfaceHovered;
            style.hovered.gradient = spec.buttonHoverGradient;
            style.hovered.border = theme.borderStrong;
            style.hovered.text = theme.text;
            style.active.background = theme.surfaceActive;
            style.active.gradient = spec.buttonActiveGradient;
            style.active.border = theme.focus;
            style.active.text = theme.text;
            style.disabled.background = theme.surfaceDisabled;
            style.disabled.gradient = LinearGradient{};
            style.disabled.border = theme.borderDisabled;
            style.disabled.text = theme.textDisabled;
            break;

        case ButtonRole::Primary:
            style.borderWidth = 1.0f;
            style.cornerRadius = theme.controlRadius;
            style.pressedOffsetY = spec.pressedOffsetY;
            style.bevel = spec.controlBevel;
            style.shadow = spec.controlShadow;
            style.normal.background = theme.accent;
            style.normal.gradient = spec.primaryGradient;
            style.normal.border = spec.accentDeep;
            style.normal.text = theme.accentText;
            style.focused.background = theme.accent;
            style.focused.gradient = spec.primaryGradient;
            style.focused.border = theme.focus;
            style.focused.text = theme.accentText;
            style.hovered.background = theme.accentHovered;
            style.hovered.gradient = spec.primaryHoverGradient;
            style.hovered.border = theme.focus;
            style.hovered.text = theme.accentText;
            style.active.background = theme.accentActive;
            style.active.gradient = spec.primaryActiveGradient;
            style.active.border = spec.accentDeep;
            style.active.text = theme.accentText;
            style.disabled.background = theme.surfaceDisabled;
            style.disabled.gradient = LinearGradient{};
            style.disabled.border = theme.borderDisabled;
            style.disabled.text = theme.textDisabled;
            break;

        case ButtonRole::Destructive:
            style.borderWidth = 1.0f;
            style.cornerRadius = theme.controlRadius;
            style.pressedOffsetY = spec.pressedOffsetY;
            style.bevel = BevelStyle{};
            style.shadow = ShadowStyle{};
            style.all.gradient = LinearGradient{};
            style.normal.background = spec.dangerColor.withAlpha(0.16f);
            style.normal.border = spec.dangerColor.withAlpha(0.55f);
            style.normal.text = spec.dangerColor;
            style.focused.background = spec.dangerColor.withAlpha(0.16f);
            style.focused.border = spec.dangerColor;
            style.focused.text = spec.dangerColor;
            style.hovered.background = spec.dangerColor.withAlpha(0.26f);
            style.hovered.border = spec.dangerColor;
            style.hovered.text = spec.dangerColor;
            style.active.background = spec.dangerColor.withAlpha(0.36f);
            style.active.border = spec.dangerColor;
            style.active.text = spec.dangerColor;
            style.disabled.background = theme.surfaceDisabled;
            style.disabled.border = theme.borderDisabled;
            style.disabled.text = theme.textDisabled;
            break;

        case ButtonRole::Ghost:
            styleGhostButton(ctx, button, spec);
            style.normal.text = theme.textMuted;
            style.focused.text = theme.text;
            style.hovered.text = theme.text;
            style.active.text = theme.text;
            break;
    }
}

void styleInputField(Context &ctx, NodeHandle node, const EditorThemeSpec &spec, bool danger)
{
    auto style = ctx.style(node);
    const Color bg = danger ? spec.dangerColor.withAlpha(0.14f) : spec.wellBg;
    const Color border = danger ? spec.dangerColor : spec.wellBorder;
    const Color focusBorder = danger ? spec.dangerColor : spec.base.focus;

    const NodeType type = ctx.tree().type(node);
    if (type == NodeType::NumericInput)
        ctx.layoutStyle(node).padding = Padding{5.0f, 2.0f};
    else if (type == NodeType::TextInput || type == NodeType::ComboBox)
        ctx.layoutStyle(node).padding = Padding{8.0f, 2.0f};

    style.borderWidth = 1.0f;
    style.cornerRadius = spec.base.controlRadius;
    style.cornerStyle = spec.cornerStyle;
    style.bevel = spec.wellBevel;
    style.shadow = ShadowStyle{};
    style.all.gradient = LinearGradient{};
    style.normal.background = bg;
    style.normal.border = border;
    style.normal.text = spec.wellText;
    style.hovered.background = bg;
    style.hovered.border = danger ? spec.dangerColor : spec.base.borderStrong;
    style.hovered.text = spec.wellText;
    style.active.background = bg;
    style.active.border = focusBorder;
    style.active.text = spec.wellText;
    style.focused.background = bg;
    style.focused.border = focusBorder;
    style.focused.text = spec.wellText;
    style.disabled.background = spec.base.surfaceDisabled;
    style.disabled.border = spec.base.borderDisabled;
    style.disabled.text = spec.base.textDisabled;
}

void styleCheckboxControl(Context &ctx, NodeHandle node, const EditorThemeSpec &spec)
{
    auto style = ctx.style(node);
    style.checkboxShape = spec.checkboxShape;
    style.cornerStyle = spec.cornerStyle;
    style.cornerRadius = spec.base.smallRadius;
    style.borderWidth = 1.0f;
    style.bevel = spec.wellBevel;
    style.normal.background = spec.wellBg;
    style.normal.border = spec.wellBorder;
    style.normal.text = spec.base.text;
    style.normal.indicator = spec.base.accent;
    style.hovered.background = spec.base.surfaceHovered;
    style.hovered.border = spec.base.focus;
    style.hovered.text = spec.base.text;
    style.hovered.indicator = spec.base.accentHovered;
    style.active.background = spec.base.surfaceActive;
    style.active.border = spec.base.focus;
    style.active.text = spec.base.text;
    style.active.indicator = spec.base.accentActive;
    style.focused.background = spec.wellBg;
    style.focused.border = spec.base.focus;
    style.focused.text = spec.base.text;
    style.focused.indicator = spec.base.accent;
    style.disabled.background = spec.base.surfaceDisabled;
    style.disabled.border = spec.base.borderDisabled;
    style.disabled.text = spec.base.textDisabled;
    style.disabled.indicator = spec.base.textDisabled;
}

void styleSplitter(Context &ctx, NodeHandle split, const EditorThemeSpec &spec)
{
    ctx.setSplitDividerLineWidth(split, 0.0f);
    auto style = ctx.style(split);
    style.normal.indicator = spec.base.border;
    style.hovered.indicator = spec.base.focus;
    style.active.indicator = spec.base.focus;
}
} // namespace Cthulhu::Editor
