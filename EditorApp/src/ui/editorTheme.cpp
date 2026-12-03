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

EditorThemeSpec makeCopperplate() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Copperplate;
    s.displayName = "Copperplate";
    s.badgeText = "COPPERPLATE";
    s.assetFolder = "copperplate";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(18, 13, 10);
    t.surface = Color::fromRGBA8(28, 21, 17);
    t.surfaceRaised = Color::fromRGBA8(40, 30, 24);
    t.surfaceHovered = Color::fromRGBA8(52, 39, 31);
    t.surfaceActive = Color::fromRGBA8(24, 18, 14);
    t.surfaceDisabled = Color::fromRGBA8(24, 19, 16);
    t.border = Color::fromRGBA8(66, 49, 38);
    t.borderStrong = Color::fromRGBA8(104, 76, 56);
    t.borderDisabled = Color::fromRGBA8(46, 35, 28);
    t.accent = Color::fromRGBA8(212, 132, 74);
    t.accentHovered = Color::fromRGBA8(228, 152, 94);
    t.accentActive = Color::fromRGBA8(180, 106, 54);
    t.accentText = Color::fromRGBA8(20, 12, 7);
    t.focus = Color::fromRGBA8(232, 158, 98);
    t.text = Color::fromRGBA8(240, 231, 218);
    t.textMuted = Color::fromRGBA8(168, 148, 130);
    t.textDisabled = Color::fromRGBA8(106, 90, 78);
    t.panelRadius = 4.0f;
    t.controlRadius = 3.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.58f), Vec2{0.0f, 4.0f}, 14.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.72f), Vec2{0.0f, 8.0f}, 26.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(22, 16, 13);
    s.wellBg = Color::fromRGBA8(15, 11, 9);
    s.wellBorder = Color::fromRGBA8(68, 50, 39);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(234, 206, 170);
    s.ornamentPrimary = Color::fromRGBA8(206, 142, 84);
    s.ornamentSecondary = Color::fromRGBA8(84, 178, 162);
    s.accentDeep = Color::fromRGBA8(152, 86, 42);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(82, 196, 174);
    s.warningColor = Color::fromRGBA8(236, 188, 88);
    s.dangerColor = Color::fromRGBA8(224, 96, 86);
    s.axisX = Color::fromRGBA8(226, 96, 88);
    s.axisY = Color::fromRGBA8(116, 198, 128);
    s.axisZ = Color::fromRGBA8(98, 162, 224);

    s.topBarGradient = vgrad(Color::fromRGBA8(36, 27, 21), Color::fromRGBA8(22, 16, 13));
    s.headerGradient = vgrad(Color::fromRGBA8(38, 28, 22), Color::fromRGBA8(25, 19, 15));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(46, 35, 28), Color::fromRGBA8(33, 25, 20));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(58, 44, 35), Color::fromRGBA8(42, 32, 25));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(22, 16, 13), Color::fromRGBA8(30, 22, 18));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(176, 102, 52));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(124, 68, 32));

    s.panelBevel =
        BevelStyle{s.ornamentPrimary.withAlpha(0.24f), Color::transparent(), s.ornamentPrimary.withAlpha(0.14f)};
    s.controlBevel =
        BevelStyle{Color::fromRGBA8(248, 216, 180).withAlpha(0.15f), Color::black().withAlpha(0.30f), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.72f), s.ornamentPrimary.withAlpha(0.18f), Color::transparent()};
    s.panelRivets = octogui::CornerRivetsStyle{
        2.4f,
        5.0f,
        Color::fromRGBA8(204, 134, 78),
        Color::fromRGBA8(92, 58, 36),
        Color::fromRGBA8(255, 232, 198).withAlpha(0.82f),
        Color::fromRGBA8(8, 5, 3).withAlpha(0.78f),
        Color::fromRGBA8(28, 16, 10).withAlpha(0.75f)};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.62f), Vec2{0.0f, 4.0f}, 12.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.58f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.45f), Vec2{0.0f, 1.0f}, 3.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.30f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 4.0f;
    s.componentHeaderLeftAccent = true;
    s.activeToolBottomLed = true;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SourceSerif4-SemiBold.ttf";
    s.headingFontSize = 15;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    return s;
}

EditorThemeSpec makeObsidian() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Obsidian;
    s.displayName = "Obsidian";
    s.badgeText = "OBSIDIAN";
    s.assetFolder = "obsidian";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(9, 8, 12);
    t.surface = Color::fromRGBA8(22, 20, 28);
    t.surfaceRaised = Color::fromRGBA8(31, 28, 39);
    t.surfaceHovered = Color::fromRGBA8(43, 39, 54);
    t.surfaceActive = Color::fromRGBA8(18, 16, 23);
    t.surfaceDisabled = Color::fromRGBA8(19, 17, 24);
    t.border = Color::fromRGBA8(46, 41, 58);
    t.borderStrong = Color::fromRGBA8(78, 70, 96);
    t.borderDisabled = Color::fromRGBA8(33, 30, 42);
    t.accent = Color::fromRGBA8(224, 49, 75);
    t.accentHovered = Color::fromRGBA8(242, 74, 98);
    t.accentActive = Color::fromRGBA8(182, 34, 58);
    t.accentText = Color::white();
    t.focus = Color::fromRGBA8(245, 76, 102);
    t.text = Color::fromRGBA8(236, 234, 242);
    t.textMuted = Color::fromRGBA8(154, 148, 168);
    t.textDisabled = Color::fromRGBA8(92, 87, 104);
    t.panelRadius = 3.0f;
    t.controlRadius = 2.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.60f), Vec2{0.0f, 4.0f}, 14.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.76f), Vec2{0.0f, 8.0f}, 26.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(17, 15, 22);
    s.wellBg = Color::fromRGBA8(6, 5, 8);
    s.wellBorder = Color::fromRGBA8(36, 32, 46);
    s.wellText = Color::fromRGBA8(240, 238, 248);
    s.panelTitleText = Color::fromRGBA8(232, 228, 240);
    s.ornamentPrimary = Color::fromRGBA8(196, 188, 212);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(154, 26, 48);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(72, 224, 158);
    s.warningColor = Color::fromRGBA8(242, 188, 72);
    s.dangerColor = Color::fromRGBA8(248, 86, 104);
    s.axisX = Color::fromRGBA8(240, 74, 92);
    s.axisY = Color::fromRGBA8(78, 214, 138);
    s.axisZ = Color::fromRGBA8(86, 158, 248);

    s.panelGradient = LinearGradient{
        t.surface,
        Color::fromRGBA8(58, 20, 35),
        Vec2{0.22f, 1.0f},
        true,
        0.62f,
        1.0f};
    s.topBarGradient = vgrad(Color::fromRGBA8(27, 24, 34), Color::fromRGBA8(15, 13, 19));
    s.headerGradient = vgrad(Color::fromRGBA8(29, 26, 37), Color::fromRGBA8(19, 17, 25));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(37, 33, 46), Color::fromRGBA8(26, 23, 33));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(49, 44, 62), Color::fromRGBA8(35, 31, 44));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(16, 14, 21), Color::fromRGBA8(23, 20, 29));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(184, 36, 60));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(122, 18, 36));

    s.panelBevel = BevelStyle{Color::fromRGBA8(228, 224, 245).withAlpha(0.13f),
                              Color::black().withAlpha(0.55f),
                              Color::fromRGBA8(210, 200, 230).withAlpha(0.06f)};
    s.controlBevel = BevelStyle{Color::white().withAlpha(0.14f), Color::black().withAlpha(0.35f), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.92f),
                             Color::fromRGBA8(220, 215, 240).withAlpha(0.09f),
                             Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.62f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.64f), Vec2{0.0f, 2.0f}, 10.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.48f), Vec2{0.0f, 1.0f}, 3.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.42f), Vec2{0.0f, 0.0f}, 9.0f, 0.0f};

    s.checkboxShape = CheckboxShape::Diamond;
    s.pressedOffsetY = 1.0f;
    s.seamGap = 3.0f;
    s.componentHeaderLeftAccent = true;
    s.activeToolBottomLed = true;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SpaceGrotesk-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    return s;
}

EditorThemeSpec makeBlueprint() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Blueprint;
    s.displayName = "Blueprint";
    s.badgeText = "BLUEPRINT";
    s.assetFolder = "blueprint";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(14, 28, 49);
    t.surface = Color::fromRGBA8(23, 45, 76);
    t.surfaceRaised = Color::fromRGBA8(31, 59, 98);
    t.surfaceHovered = Color::fromRGBA8(41, 75, 122);
    t.surfaceActive = Color::fromRGBA8(16, 33, 57);
    t.surfaceDisabled = Color::fromRGBA8(20, 39, 66);
    t.border = Color::fromRGBA8(68, 108, 160);
    t.borderStrong = Color::fromRGBA8(122, 166, 218);
    t.borderDisabled = Color::fromRGBA8(44, 72, 110);
    t.accent = Color::fromRGBA8(78, 198, 255);
    t.accentHovered = Color::fromRGBA8(118, 214, 255);
    t.accentActive = Color::fromRGBA8(48, 168, 226);
    t.accentText = Color::fromRGBA8(8, 20, 36);
    t.focus = Color::fromRGBA8(245, 204, 86);
    t.text = Color::fromRGBA8(235, 244, 255);
    t.textMuted = Color::fromRGBA8(158, 188, 224);
    t.textDisabled = Color::fromRGBA8(96, 126, 164);
    t.panelRadius = 0.0f;
    t.controlRadius = 0.0f;
    t.smallRadius = 0.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::fromRGBA8(6, 14, 28).withAlpha(0.55f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::fromRGBA8(6, 14, 28).withAlpha(0.68f), Vec2{0.0f, 6.0f}, 20.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(18, 36, 62);
    s.wellBg = Color::fromRGBA8(13, 27, 47);
    s.wellBorder = Color::fromRGBA8(58, 96, 146);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(235, 244, 255);
    s.ornamentPrimary = Color::fromRGBA8(245, 204, 86);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(36, 134, 192);
    s.treeSelectionAccent = t.focus;
    s.liveColor = Color::fromRGBA8(94, 232, 168);
    s.warningColor = Color::fromRGBA8(248, 204, 86);
    s.dangerColor = Color::fromRGBA8(255, 102, 108);
    s.axisX = Color::fromRGBA8(255, 102, 108);
    s.axisY = Color::fromRGBA8(98, 228, 146);
    s.axisZ = Color::fromRGBA8(94, 186, 255);

    s.panelGradient = LinearGradient{
        t.surface,
        Color::fromRGBA8(16, 32, 56),
        Vec2{0.0f, 1.0f},
        true,
        0.55f,
        1.0f};
    s.topBarGradient = vgrad(Color::fromRGBA8(26, 51, 86), Color::fromRGBA8(17, 35, 60));
    s.headerGradient = vgrad(Color::fromRGBA8(28, 55, 92), Color::fromRGBA8(19, 39, 67));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(35, 66, 108), Color::fromRGBA8(26, 51, 86));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(46, 84, 134), Color::fromRGBA8(34, 65, 106));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(16, 33, 57), Color::fromRGBA8(22, 43, 73));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(46, 156, 218));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(24, 104, 156));

    s.panelBevel = BevelStyle{Color::fromRGBA8(196, 224, 255).withAlpha(0.18f),
                              Color::fromRGBA8(6, 14, 28).withAlpha(0.42f),
                              Color::fromRGBA8(180, 214, 255).withAlpha(0.08f)};
    s.controlBevel = BevelStyle{Color::fromRGBA8(210, 232, 255).withAlpha(0.18f),
                                Color::fromRGBA8(6, 14, 28).withAlpha(0.32f),
                                Color::transparent()};
    s.wellBevel = BevelStyle{Color::fromRGBA8(6, 14, 28).withAlpha(0.65f),
                             Color::fromRGBA8(170, 208, 255).withAlpha(0.16f),
                             Color::transparent()};

    s.panelShadow = ShadowStyle{Color::fromRGBA8(6, 14, 28).withAlpha(0.45f), Vec2{0.0f, 2.0f}, 6.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::fromRGBA8(6, 14, 28).withAlpha(0.48f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::fromRGBA8(6, 14, 28).withAlpha(0.34f), Vec2{0.0f, 1.0f}, 2.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.focus.withAlpha(0.30f), Vec2{0.0f, 0.0f}, 7.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 3.0f;
    s.componentHeaderLeftAccent = true;
    s.activeToolBottomLed = true;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "JetBrainsMono-Medium.ttf";
    s.headingFontSize = 13;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
    return s;
}

EditorThemeSpec makeKintsugi() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Kintsugi;
    s.displayName = "Kintsugi";
    s.badgeText = "KINTSUGI";
    s.assetFolder = "kintsugi";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(8, 8, 7);
    t.surface = Color::fromRGBA8(19, 18, 16);
    t.surfaceRaised = Color::fromRGBA8(28, 26, 23);
    t.surfaceHovered = Color::fromRGBA8(39, 36, 31);
    t.surfaceActive = Color::fromRGBA8(15, 14, 12);
    t.surfaceDisabled = Color::fromRGBA8(16, 15, 14);
    t.border = Color::fromRGBA8(42, 39, 35);
    t.borderStrong = Color::fromRGBA8(66, 61, 54);
    t.borderDisabled = Color::fromRGBA8(30, 28, 25);
    t.accent = Color::fromRGBA8(226, 180, 82);
    t.accentHovered = Color::fromRGBA8(240, 198, 106);
    t.accentActive = Color::fromRGBA8(188, 144, 56);
    t.accentText = Color::fromRGBA8(14, 11, 6);
    t.focus = Color::fromRGBA8(242, 202, 108);
    t.text = Color::fromRGBA8(242, 237, 228);
    t.textMuted = Color::fromRGBA8(158, 150, 138);
    t.textDisabled = Color::fromRGBA8(96, 90, 82);
    t.panelRadius = 2.0f;
    t.controlRadius = 2.0f;
    t.smallRadius = 2.0f;
    t.borderWidth = 1.0f;
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.62f), Vec2{0.0f, 4.0f}, 14.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.76f), Vec2{0.0f, 8.0f}, 26.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(14, 13, 12);
    s.wellBg = Color::fromRGBA8(6, 6, 5);
    s.wellBorder = Color::fromRGBA8(35, 32, 29);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(242, 235, 220);
    s.ornamentPrimary = Color::fromRGBA8(226, 180, 82);
    s.ornamentSecondary = Color::fromRGBA8(217, 67, 54);
    s.accentDeep = Color::fromRGBA8(156, 116, 40);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(84, 214, 152);
    s.warningColor = Color::fromRGBA8(240, 194, 88);
    s.dangerColor = Color::fromRGBA8(217, 67, 54);
    s.axisX = Color::fromRGBA8(224, 82, 74);
    s.axisY = Color::fromRGBA8(98, 206, 134);
    s.axisZ = Color::fromRGBA8(94, 162, 236);

    s.panelGradient = LinearGradient{
        t.surface,
        Color::fromRGBA8(42, 32, 18),
        Vec2{0.18f, 1.0f},
        true,
        0.68f,
        1.0f};
    s.topBarGradient = vgrad(Color::fromRGBA8(22, 21, 18), Color::fromRGBA8(12, 11, 10));
    s.headerGradient = vgrad(Color::fromRGBA8(24, 22, 19), Color::fromRGBA8(15, 14, 12));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(33, 30, 26), Color::fromRGBA8(23, 21, 18));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(45, 41, 35), Color::fromRGBA8(32, 29, 25));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(14, 13, 11), Color::fromRGBA8(20, 18, 16));
    s.primaryGradient = vgrad(t.accent, s.accentDeep);
    s.primaryHoverGradient = vgrad(t.accentHovered, Color::fromRGBA8(184, 138, 52));
    s.primaryActiveGradient = vgrad(s.accentDeep, Color::fromRGBA8(126, 92, 28));

    s.panelBevel = BevelStyle{Color::fromRGBA8(232, 188, 92).withAlpha(0.30f),
                              Color::black().withAlpha(0.60f),
                              Color::transparent()};
    s.controlBevel = BevelStyle{Color::fromRGBA8(244, 212, 134).withAlpha(0.22f),
                                Color::black().withAlpha(0.38f),
                                Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.90f),
                             Color::fromRGBA8(232, 188, 92).withAlpha(0.20f),
                             Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.64f), Vec2{0.0f, 3.0f}, 10.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.66f), Vec2{0.0f, 2.0f}, 10.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.48f), Vec2{0.0f, 1.0f}, 3.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.34f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.checkboxShape = CheckboxShape::Diamond;
    s.pressedOffsetY = 1.0f;
    s.seamGap = 3.0f;
    s.componentHeaderLeftAccent = true;
    s.activeToolBottomLed = true;
    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SourceSerif4-SemiBold.ttf";
    s.headingFontSize = 15;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    s.hasGrain = true;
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
                                                                     makeMonolith(),
                                                                     makeCopperplate(),
                                                                     makeObsidian(),
                                                                     makeBlueprint(),
                                                                     makeKintsugi()};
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
                                                                     EditorThemeId::Monolith,
                                                                     EditorThemeId::Copperplate,
                                                                     EditorThemeId::Obsidian,
                                                                     EditorThemeId::Blueprint,
                                                                     EditorThemeId::Kintsugi};
    return ids;
}
} // namespace Cthulhu::Editor
