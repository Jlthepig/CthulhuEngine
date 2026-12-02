#include "editorTheme.hpp"

namespace Cthulhu::Editor
{
namespace
{
using octogui::BevelStyle;
using octogui::CheckboxShape;
using octogui::Color;
using octogui::CornerStyle;
using octogui::LinearGradient;
using octogui::ShadowStyle;
using octogui::Theme;
using octogui::Vec2;

constexpr LinearGradient vgrad(Color top, Color bottom) noexcept
{
    return LinearGradient{top, bottom, Vec2{0.0f, 1.0f}, true};
}

EditorThemeSpec makeClassic() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Classic;
    s.displayName = "Classic Cthulhu";
    s.badgeText = "";
    s.assetFolder = "";
    s.base = cthulhuTheme();

    s.panelBgSecondary = Color::fromRGBA8(20, 23, 23);
    s.wellBg = s.base.surfaceRaised;
    s.wellBorder = s.base.border;
    s.wellText = s.base.text;
    s.panelTitleText = s.base.textMuted;
    s.ornamentPrimary = s.base.textMuted;
    s.ornamentSecondary = s.base.focus;
    s.accentDeep = s.base.accentActive;
    s.treeSelectionAccent = s.base.focus;
    s.liveColor = LiveColor;
    s.warningColor = WarningColor;
    s.dangerColor = DangerColor;
    s.axisX = Color::fromRGBA8(235, 96, 96);
    s.axisY = Color::fromRGBA8(120, 215, 100);
    s.axisZ = Color::fromRGBA8(96, 150, 245);

    s.topBarGradient = vgrad(s.base.surface, s.base.surface);
    s.headerGradient = vgrad(s.base.surface, s.base.surface);
    s.buttonNormalGradient = LinearGradient{};
    s.buttonHoverGradient = LinearGradient{};
    s.buttonActiveGradient = LinearGradient{};
    s.primaryGradient = vgrad(s.base.accent, s.base.accent);
    s.primaryHoverGradient = vgrad(s.base.accentHovered, s.base.accentHovered);
    s.primaryActiveGradient = vgrad(s.base.accentActive, s.base.accentActive);

    s.panelShadow = PanelShadow;
    s.topBarShadow = TopBarShadow;
    s.pressedOffsetY = 0.0f;
    s.seamGap = 2.0f;

    s.bodyFontFile = "Roboto-Medium.ttf";
    s.bodyFontSize = 15;
    s.headingFontFile = "Roboto-SemiBold.ttf";
    s.headingFontSize = 15;
    s.monoFontFile = "Roboto-Medium.ttf";
    s.monoFontSize = 15;
    return s;
}

EditorThemeSpec makeBathyscaphe() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Bathyscaphe;
    s.displayName = "Bathyscaphe";
    s.badgeText = "BATHYSCAPHE";
    s.assetFolder = "bathyscaphe";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(6, 12, 19);
    t.surface = Color::fromRGBA8(13, 24, 35);
    t.surfaceRaised = Color::fromRGBA8(22, 38, 54);
    t.surfaceHovered = Color::fromRGBA8(30, 51, 72);
    t.surfaceActive = Color::fromRGBA8(13, 24, 35);
    t.surfaceDisabled = Color::fromRGBA8(11, 20, 29);
    t.border = Color::fromRGBA8(31, 56, 78);
    t.borderStrong = Color::fromRGBA8(52, 92, 122);
    t.borderDisabled = Color::fromRGBA8(21, 38, 53);
    t.accent = Color::fromRGBA8(58, 212, 232);
    t.accentHovered = Color::fromRGBA8(98, 224, 240);
    t.accentActive = Color::fromRGBA8(27, 155, 179);
    t.accentText = Color::fromRGBA8(4, 19, 27);
    t.focus = t.accent;
    t.text = Color::fromRGBA8(220, 234, 242);
    t.textMuted = Color::fromRGBA8(127, 158, 179);
    t.textDisabled = Color::fromRGBA8(73, 98, 116);
    t.panelRadius = 3.0f;
    t.controlRadius = 2.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.55f), Vec2{0.0f, 4.0f}, 12.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.68f), Vec2{0.0f, 8.0f}, 24.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(10, 19, 28);
    s.wellBg = Color::fromRGBA8(7, 15, 23);
    s.wellBorder = Color::fromRGBA8(28, 51, 71);
    s.wellText = t.text;
    s.panelTitleText = t.text;
    s.ornamentPrimary = Color::fromRGBA8(168, 139, 87);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(20, 127, 150);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(69, 232, 195);
    s.warningColor = Color::fromRGBA8(229, 169, 76);
    s.dangerColor = Color::fromRGBA8(230, 103, 103);
    s.axisX = Color::fromRGBA8(229, 101, 101);
    s.axisY = Color::fromRGBA8(108, 208, 135);
    s.axisZ = Color::fromRGBA8(91, 163, 245);

    s.topBarGradient = vgrad(Color::fromRGBA8(19, 34, 50), Color::fromRGBA8(10, 20, 30));
    s.headerGradient = vgrad(Color::fromRGBA8(21, 37, 54), Color::fromRGBA8(14, 27, 40));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(27, 47, 67), Color::fromRGBA8(19, 35, 51));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(35, 59, 83), Color::fromRGBA8(25, 45, 65));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(13, 24, 35), Color::fromRGBA8(18, 33, 48));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(30, 152, 178));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(14, 104, 124));

    s.panelBevel = BevelStyle{Color::fromRGBA8(124, 218, 238).withAlpha(0.12f),
                              Color::transparent(),
                              s.ornamentPrimary.withAlpha(0.18f)};
    s.controlBevel =
        BevelStyle{Color::fromRGBA8(170, 230, 255).withAlpha(0.14f), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.65f),
                             Color::fromRGBA8(88, 165, 200).withAlpha(0.12f),
                             Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.55f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.55f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.40f), Vec2{0.0f, 1.0f}, 2.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.32f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 4.0f;
    s.cornerOrnamentSize = 14.0f;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "Cinzel-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    s.hasCorners = true;
    s.hasStatusSigil = true;
    s.hasTopBarRelief = true;
    return s;
}

EditorThemeSpec makeIronworks() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Ironworks;
    s.displayName = "Ironworks";
    s.badgeText = "IRONWORKS";
    s.assetFolder = "ironworks";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(12, 13, 15);
    t.surface = Color::fromRGBA8(26, 28, 31);
    t.surfaceRaised = Color::fromRGBA8(38, 41, 46);
    t.surfaceHovered = Color::fromRGBA8(51, 55, 62);
    t.surfaceActive = Color::fromRGBA8(23, 25, 28);
    t.surfaceDisabled = Color::fromRGBA8(22, 24, 27);
    t.border = Color::fromRGBA8(56, 60, 68);
    t.borderStrong = Color::fromRGBA8(88, 94, 105);
    t.borderDisabled = Color::fromRGBA8(40, 43, 49);
    t.accent = Color::fromRGBA8(240, 147, 43);
    t.accentHovered = Color::fromRGBA8(245, 169, 76);
    t.accentActive = Color::fromRGBA8(201, 115, 22);
    t.accentText = Color::fromRGBA8(18, 11, 3);
    t.focus = t.accent;
    t.text = Color::fromRGBA8(236, 238, 242);
    t.textMuted = Color::fromRGBA8(155, 161, 173);
    t.textDisabled = Color::fromRGBA8(91, 96, 107);
    t.panelRadius = 7.0f;
    t.controlRadius = 4.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.62f), Vec2{0.0f, 4.0f}, 12.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.75f), Vec2{0.0f, 8.0f}, 24.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(21, 23, 26);
    s.wellBg = Color::fromRGBA8(14, 15, 17);
    s.wellBorder = Color::fromRGBA8(50, 54, 61);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(242, 181, 107);
    s.ornamentPrimary = Color::fromRGBA8(99, 105, 117);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(184, 101, 16);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(245, 166, 35);
    s.warningColor = Color::fromRGBA8(245, 195, 68);
    s.dangerColor = Color::fromRGBA8(232, 83, 71);
    s.axisX = Color::fromRGBA8(232, 91, 91);
    s.axisY = Color::fromRGBA8(122, 200, 100);
    s.axisZ = Color::fromRGBA8(92, 155, 240);

    s.topBarGradient = vgrad(Color::fromRGBA8(37, 40, 45), Color::fromRGBA8(22, 24, 27));
    s.headerGradient = vgrad(Color::fromRGBA8(42, 45, 51), Color::fromRGBA8(28, 30, 34));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(47, 51, 57), Color::fromRGBA8(34, 37, 42));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(58, 63, 71), Color::fromRGBA8(42, 46, 52));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(23, 25, 28), Color::fromRGBA8(32, 35, 40));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(204, 118, 22));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(148, 78, 10));

    s.panelBevel = BevelStyle{Color::white().withAlpha(0.10f), Color::black().withAlpha(0.75f), Color::transparent()};
    s.controlBevel = BevelStyle{Color::white().withAlpha(0.14f), Color::black().withAlpha(0.65f), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.80f), Color::white().withAlpha(0.08f), Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.65f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.65f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.45f), Vec2{0.0f, 2.0f}, 3.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.36f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.cornerStyle = CornerStyle::Chamfer;
    s.pressedOffsetY = 1.0f;
    s.seamGap = 4.0f;
    s.cornerOrnamentSize = 17.0f;
    s.hierarchyPrefix = "01 // ";
    s.inspectorPrefix = "02 // ";
    s.browserPrefix = "03 // ";
    s.bodyFontFile = "Barlow-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "BarlowCondensed-Bold.ttf";
    s.headingFontSize = 16;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = false;
    s.hasCorners = true;
    s.hasStatusSigil = true;
    s.hasTopBarRelief = true;
    return s;
}

EditorThemeSpec makeGrimoire() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Grimoire;
    s.displayName = "Grimoire";
    s.badgeText = "GRIMOIRE";
    s.assetFolder = "grimoire";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(7, 13, 12);
    t.surface = Color::fromRGBA8(14, 25, 23);
    t.surfaceRaised = Color::fromRGBA8(23, 39, 36);
    t.surfaceHovered = Color::fromRGBA8(31, 54, 49);
    t.surfaceActive = Color::fromRGBA8(11, 22, 20);
    t.surfaceDisabled = Color::fromRGBA8(12, 21, 19);
    t.border = Color::fromRGBA8(34, 62, 55);
    t.borderStrong = Color::fromRGBA8(55, 98, 87);
    t.borderDisabled = Color::fromRGBA8(24, 44, 39);
    t.accent = Color::fromRGBA8(46, 229, 165);
    t.accentHovered = Color::fromRGBA8(86, 237, 186);
    t.accentActive = Color::fromRGBA8(27, 184, 132);
    t.accentText = Color::fromRGBA8(4, 23, 16);
    t.focus = t.accent;
    t.text = Color::fromRGBA8(226, 236, 231);
    t.textMuted = Color::fromRGBA8(132, 166, 155);
    t.textDisabled = Color::fromRGBA8(76, 104, 95);
    t.panelRadius = 5.0f;
    t.controlRadius = 3.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.60f), Vec2{0.0f, 4.0f}, 14.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.72f), Vec2{0.0f, 8.0f}, 26.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(10, 19, 17);
    s.wellBg = Color::fromRGBA8(6, 13, 11);
    s.wellBorder = Color::fromRGBA8(32, 58, 52);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(215, 194, 145);
    s.ornamentPrimary = Color::fromRGBA8(184, 154, 91);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(21, 140, 100);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(60, 242, 176);
    s.warningColor = Color::fromRGBA8(223, 181, 91);
    s.dangerColor = Color::fromRGBA8(220, 91, 91);
    s.axisX = Color::fromRGBA8(224, 98, 98);
    s.axisY = Color::fromRGBA8(108, 209, 122);
    s.axisZ = Color::fromRGBA8(90, 157, 240);

    s.topBarGradient = vgrad(Color::fromRGBA8(20, 37, 33), Color::fromRGBA8(10, 20, 18));
    s.headerGradient = vgrad(Color::fromRGBA8(22, 40, 36), Color::fromRGBA8(14, 27, 24));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(26, 47, 42), Color::fromRGBA8(18, 33, 30));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(33, 60, 54), Color::fromRGBA8(23, 43, 39));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(11, 22, 20), Color::fromRGBA8(17, 31, 28));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(28, 164, 118));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(15, 110, 78));

    s.panelBevel =
        BevelStyle{s.ornamentPrimary.withAlpha(0.24f), Color::transparent(), s.ornamentPrimary.withAlpha(0.16f)};
    s.controlBevel =
        BevelStyle{Color::fromRGBA8(152, 240, 208).withAlpha(0.12f), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.72f), s.ornamentPrimary.withAlpha(0.16f), Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.65f), Vec2{0.0f, 4.0f}, 12.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.62f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.45f), Vec2{0.0f, 1.0f}, 3.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.32f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.checkboxShape = CheckboxShape::Diamond;
    s.pressedOffsetY = 1.0f;
    s.seamGap = 5.0f;
    s.cornerOrnamentSize = 20.0f;
    s.componentHeaderLeftAccent = true;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "Cinzel-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    s.hasCorners = true;
    s.hasStatusSigil = true;
    s.hasTopBarRelief = true;
    s.hasInspectorRelief = true;
    return s;
}

EditorThemeSpec makeAtelier() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Atelier;
    s.displayName = "Atelier";
    s.badgeText = "ATELIER";
    s.assetFolder = "atelier";

    Theme &t = s.base;
    t = octogui::lightTheme();
    t.background = Color::fromRGBA8(212, 204, 192);
    t.surface = Color::fromRGBA8(239, 235, 226);
    t.surfaceRaised = Color::fromRGBA8(249, 247, 242);
    t.surfaceHovered = Color::fromRGBA8(255, 255, 255);
    t.surfaceActive = Color::fromRGBA8(226, 219, 208);
    t.surfaceDisabled = Color::fromRGBA8(234, 228, 218);
    t.border = Color::fromRGBA8(181, 170, 153);
    t.borderStrong = Color::fromRGBA8(156, 144, 126);
    t.borderDisabled = Color::fromRGBA8(206, 197, 183);
    t.accent = Color::fromRGBA8(198, 73, 46);
    t.accentHovered = Color::fromRGBA8(216, 91, 64);
    t.accentActive = Color::fromRGBA8(143, 47, 26);
    t.accentText = Color::fromRGBA8(250, 247, 242);
    t.focus = t.accent;
    t.text = Color::fromRGBA8(30, 27, 24);
    t.textMuted = Color::fromRGBA8(95, 87, 77);
    t.textDisabled = Color::fromRGBA8(153, 143, 130);
    t.panelRadius = 2.0f;
    t.controlRadius = 2.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::fromRGBA8(55, 45, 30).withAlpha(0.18f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::fromRGBA8(55, 45, 30).withAlpha(0.24f), Vec2{0.0f, 6.0f}, 20.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(231, 225, 214);
    s.wellBg = Color::fromRGBA8(227, 221, 210);
    s.wellBorder = Color::fromRGBA8(189, 179, 162);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(61, 54, 46);
    s.ornamentPrimary = Color::fromRGBA8(140, 127, 108);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(158, 52, 29);
    s.treeSelectionAccent = Color::fromRGBA8(36, 88, 138);
    s.liveColor = Color::fromRGBA8(36, 120, 88);
    s.warningColor = Color::fromRGBA8(173, 109, 18);
    s.dangerColor = Color::fromRGBA8(184, 50, 39);
    s.axisX = Color::fromRGBA8(198, 59, 50);
    s.axisY = Color::fromRGBA8(46, 125, 68);
    s.axisZ = Color::fromRGBA8(36, 88, 138);

    s.topBarGradient = vgrad(Color::fromRGBA8(247, 244, 237), Color::fromRGBA8(233, 227, 216));
    s.headerGradient = vgrad(Color::fromRGBA8(245, 242, 234), Color::fromRGBA8(231, 225, 214));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(252, 251, 247), Color::fromRGBA8(241, 237, 228));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(255, 255, 255), Color::fromRGBA8(246, 243, 236));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(226, 219, 208), Color::fromRGBA8(234, 228, 218));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(176, 62, 36));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(128, 40, 20));

    s.panelBevel = BevelStyle{Color::white().withAlpha(0.85f), Color::transparent(), Color::white().withAlpha(0.55f)};
    s.controlBevel = BevelStyle{Color::white(), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::fromRGBA8(55, 45, 30).withAlpha(0.22f),
                             Color::white().withAlpha(0.75f),
                             Color::transparent()};

    s.panelShadow = ShadowStyle{Color::fromRGBA8(60, 48, 32).withAlpha(0.14f), Vec2{0.0f, 1.0f}, 3.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::fromRGBA8(60, 48, 32).withAlpha(0.16f), Vec2{0.0f, 2.0f}, 6.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::fromRGBA8(184, 174, 158), Vec2{0.0f, 2.0f}, 0.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.22f), Vec2{0.0f, 0.0f}, 6.0f, 0.0f};

    s.pressedOffsetY = 1.5f;
    s.seamGap = 5.0f;
    s.cornerOrnamentSize = 11.0f;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SourceSerif4-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    s.hasCorners = true;
    s.hasStatusSigil = true;
    return s;
}

EditorThemeSpec makeMonolith() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Monolith;
    s.displayName = "Monolith";
    s.badgeText = "MONOLITH";
    s.assetFolder = "monolith";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(20, 22, 25);
    t.surface = Color::fromRGBA8(38, 41, 48);
    t.surfaceRaised = Color::fromRGBA8(49, 53, 61);
    t.surfaceHovered = Color::fromRGBA8(61, 66, 78);
    t.surfaceActive = Color::fromRGBA8(33, 36, 43);
    t.surfaceDisabled = Color::fromRGBA8(34, 37, 43);
    t.border = Color::fromRGBA8(61, 66, 78);
    t.borderStrong = Color::fromRGBA8(88, 95, 112);
    t.borderDisabled = Color::fromRGBA8(47, 51, 61);
    t.accent = Color::fromRGBA8(255, 87, 34);
    t.accentHovered = Color::fromRGBA8(255, 115, 71);
    t.accentActive = Color::fromRGBA8(214, 66, 21);
    t.accentText = Color::white();
    t.focus = t.accent;
    t.text = Color::fromRGBA8(239, 242, 247);
    t.textMuted = Color::fromRGBA8(164, 172, 188);
    t.textDisabled = Color::fromRGBA8(101, 108, 122);
    t.panelRadius = 4.0f;
    t.controlRadius = 3.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.45f), Vec2{0.0f, 4.0f}, 12.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.58f), Vec2{0.0f, 8.0f}, 24.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(33, 36, 42);
    s.wellBg = Color::fromRGBA8(10, 11, 13);
    s.wellBorder = Color::fromRGBA8(23, 25, 30);
    s.wellText = Color::fromRGBA8(232, 242, 255);
    s.panelTitleText = t.text;
    s.ornamentPrimary = Color::fromRGBA8(109, 117, 136);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(201, 61, 18);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(56, 217, 150);
    s.warningColor = Color::fromRGBA8(245, 184, 46);
    s.dangerColor = Color::fromRGBA8(240, 84, 84);
    s.axisX = Color::fromRGBA8(255, 90, 95);
    s.axisY = Color::fromRGBA8(72, 214, 132);
    s.axisZ = Color::fromRGBA8(77, 163, 255);

    s.topBarGradient = vgrad(Color::fromRGBA8(46, 50, 59), Color::fromRGBA8(35, 38, 45));
    s.headerGradient = vgrad(Color::fromRGBA8(50, 54, 64), Color::fromRGBA8(40, 43, 51));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(56, 61, 71), Color::fromRGBA8(45, 49, 58));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(67, 73, 86), Color::fromRGBA8(53, 58, 68));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(33, 36, 43), Color::fromRGBA8(39, 43, 51));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(224, 78, 30));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(168, 48, 12));

    s.panelBevel = BevelStyle{Color::white().withAlpha(0.13f), Color::black().withAlpha(0.45f), Color::transparent()};
    s.controlBevel = BevelStyle{Color::white().withAlpha(0.15f), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.90f), Color::white().withAlpha(0.08f), Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.38f), Vec2{0.0f, 2.0f}, 6.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.42f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.42f), Vec2{0.0f, 1.0f}, 2.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.38f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 3.0f;
    s.cornerOrnamentSize = 32.0f;
    s.cornersTopRightOnly = true;
    s.activeToolBottomLed = true;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SpaceGrotesk-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    s.hasCorners = true;
    s.hasStatusSigil = true;
    return s;
}
} // namespace

octogui::Theme cthulhuTheme() noexcept
{
    octogui::Theme theme = octogui::darkTheme();

    theme.accent = Color::fromRGBA8(20, 128, 111);
    theme.accentHovered = Color::fromRGBA8(26, 142, 123);
    theme.accentActive = Color::fromRGBA8(16, 110, 95);
    theme.accentText = Color::white();
    theme.focus = Color::fromRGBA8(48, 184, 160);

    theme.background = Color::fromRGBA8(14, 16, 16);
    theme.surface = Color::fromRGBA8(23, 26, 26);
    theme.surfaceRaised = Color::fromRGBA8(31, 36, 36);
    theme.surfaceHovered = Color::fromRGBA8(41, 47, 47);
    theme.surfaceActive = Color::fromRGBA8(26, 30, 30);
    theme.surfaceDisabled = Color::fromRGBA8(25, 28, 28);

    theme.border = Color::fromRGBA8(46, 53, 53);
    theme.borderStrong = Color::fromRGBA8(70, 79, 78);
    theme.borderDisabled = Color::fromRGBA8(36, 41, 41);

    theme.text = Color::fromRGBA8(228, 234, 232);
    theme.textMuted = Color::fromRGBA8(148, 160, 157);
    theme.textDisabled = Color::fromRGBA8(92, 102, 100);

    theme.panelRadius = 4.0f;
    theme.controlRadius = 3.0f;
    theme.smallRadius = 2.0f;

    theme.elevationLow = ShadowStyle{};
    theme.elevationMedium = ShadowStyle{Color::black().withAlpha(0.40f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    theme.elevationHigh = ShadowStyle{Color::black().withAlpha(0.50f), Vec2{0.0f, 8.0f}, 28.0f, 0.0f};

    return theme;
}

const EditorThemeSpec &editorThemeSpec(EditorThemeId id) noexcept
{
    static const std::array<EditorThemeSpec, EditorThemeCount> specs{makeClassic(),
                                                                     makeBathyscaphe(),
                                                                     makeIronworks(),
                                                                     makeGrimoire(),
                                                                     makeAtelier(),
                                                                     makeMonolith()};
    const auto index = static_cast<std::size_t>(id);
    return specs[index < EditorThemeCount ? index : 0];
}

const std::array<EditorThemeId, EditorThemeCount> &allEditorThemes() noexcept
{
    static constexpr std::array<EditorThemeId, EditorThemeCount> ids{EditorThemeId::Classic,
                                                                     EditorThemeId::Bathyscaphe,
                                                                     EditorThemeId::Ironworks,
                                                                     EditorThemeId::Grimoire,
                                                                     EditorThemeId::Atelier,
                                                                     EditorThemeId::Monolith};
    return ids;
}
} // namespace Cthulhu::Editor
