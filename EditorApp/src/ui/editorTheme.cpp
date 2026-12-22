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

EditorThemeSpec makeDark() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Dark;
    s.displayName = "Dark";
    s.badgeText = "";
    s.assetFolder = "";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(13, 17, 24);
    t.surface = Color::fromRGBA8(20, 24, 33);
    t.surfaceRaised = Color::fromRGBA8(28, 33, 44);
    t.surfaceHovered = Color::fromRGBA8(36, 42, 56);
    t.surfaceActive = Color::fromRGBA8(17, 21, 29);
    t.surfaceDisabled = Color::fromRGBA8(18, 22, 30);
    t.border = Color::white().withAlpha(0.10f);
    t.borderStrong = Color::white().withAlpha(0.18f);
    t.borderDisabled = Color::white().withAlpha(0.05f);
    t.accent = Color::fromRGBA8(139, 123, 232);
    t.accentHovered = Color::fromRGBA8(160, 146, 242);
    t.accentActive = Color::fromRGBA8(116, 99, 214);
    t.accentText = Color::white();
    t.focus = Color::fromRGBA8(167, 139, 250);
    t.text = Color::fromRGBA8(241, 241, 243);
    t.textMuted = Color::fromRGBA8(154, 154, 163);
    t.textDisabled = Color::fromRGBA8(94, 98, 112);
    t.panelRadius = 0.0f;
    t.controlRadius = 6.0f;
    t.smallRadius = 4.0f;
    t.borderWidth = 1.0f;
    t.elevationLow = ShadowStyle{};
    t.elevationMedium = ShadowStyle{Color::black().withAlpha(0.42f), Vec2{0.0f, 4.0f}, 14.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::black().withAlpha(0.56f), Vec2{0.0f, 8.0f}, 26.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(18, 22, 31);
    s.wellBg = Color::fromRGBA8(15, 19, 26);
    s.wellBorder = Color::white().withAlpha(0.11f);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(230, 232, 238);
    s.ornamentPrimary = t.textMuted;
    s.ornamentSecondary = t.focus;
    s.accentDeep = Color::fromRGBA8(105, 86, 201);
    s.treeSelectionAccent = t.focus;
    s.liveColor = Color::fromRGBA8(74, 222, 128);
    s.warningColor = Color::fromRGBA8(245, 189, 78);
    s.dangerColor = Color::fromRGBA8(240, 96, 96);
    s.axisX = Color::fromRGBA8(240, 96, 96);
    s.axisY = Color::fromRGBA8(102, 214, 132);
    s.axisZ = Color::fromRGBA8(96, 165, 250);

    s.panelGradient = vgrad(Color::fromRGBA8(24, 29, 40), Color::fromRGBA8(19, 23, 32));
    s.topBarGradient = vgrad(Color::fromRGBA8(22, 27, 37), Color::fromRGBA8(17, 21, 29));
    s.headerGradient = vgrad(Color::fromRGBA8(25, 30, 42), Color::fromRGBA8(20, 24, 34));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(33, 39, 52), Color::fromRGBA8(27, 32, 43));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(42, 49, 66), Color::fromRGBA8(34, 40, 54));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(21, 25, 34), Color::fromRGBA8(26, 31, 42));
    s.primaryGradient = vgrad(Color::fromRGBA8(154, 138, 245), Color::fromRGBA8(123, 104, 223));
    s.primaryHoverGradient = vgrad(Color::fromRGBA8(169, 155, 248), Color::fromRGBA8(138, 120, 235));
    s.primaryActiveGradient = vgrad(Color::fromRGBA8(116, 99, 214), Color::fromRGBA8(98, 80, 196));

    s.panelBevel = BevelStyle{Color::white().withAlpha(0.08f), Color::transparent(), Color::white().withAlpha(0.03f)};
    s.controlBevel = BevelStyle{Color::white().withAlpha(0.09f), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::black().withAlpha(0.35f), Color::white().withAlpha(0.05f), Color::transparent()};

    s.panelShadow = ShadowStyle{Color::black().withAlpha(0.36f), Vec2{0.0f, 2.0f}, 10.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::black().withAlpha(0.38f), Vec2{0.0f, 2.0f}, 10.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::black().withAlpha(0.28f), Vec2{0.0f, 1.0f}, 3.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.focus.withAlpha(0.26f), Vec2{0.0f, 0.0f}, 8.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 2.0f;

    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SpaceGrotesk-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    return s;
}

EditorThemeSpec makeLight() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Light;
    s.displayName = "Light";
    s.badgeText = "";
    s.assetFolder = "";

    Theme &t = s.base;
    t = octogui::lightTheme();
    t.background = Color::fromRGBA8(206, 211, 221);
    t.surface = Color::fromRGBA8(220, 224, 232);
    t.surfaceRaised = Color::fromRGBA8(231, 234, 240);
    t.surfaceHovered = Color::fromRGBA8(238, 240, 245);
    t.surfaceActive = Color::fromRGBA8(198, 204, 216);
    t.surfaceDisabled = Color::fromRGBA8(213, 218, 227);
    t.border = Color::fromRGBA8(22, 28, 42).withAlpha(0.11f);
    t.borderStrong = Color::fromRGBA8(22, 28, 42).withAlpha(0.20f);
    t.borderDisabled = Color::fromRGBA8(22, 28, 42).withAlpha(0.06f);
    t.accent = Color::fromRGBA8(101, 84, 219);
    t.accentHovered = Color::fromRGBA8(116, 100, 232);
    t.accentActive = Color::fromRGBA8(84, 67, 201);
    t.accentText = Color::white();
    t.focus = Color::fromRGBA8(112, 96, 228);
    t.text = Color::fromRGBA8(26, 31, 44);
    t.textMuted = Color::fromRGBA8(82, 90, 108);
    t.textDisabled = Color::fromRGBA8(136, 143, 158);
    t.panelRadius = 0.0f;
    t.controlRadius = 6.0f;
    t.smallRadius = 4.0f;
    t.borderWidth = 1.0f;
    t.elevationLow = ShadowStyle{};
    t.elevationMedium = ShadowStyle{Color::fromRGBA8(15, 23, 42).withAlpha(0.10f), Vec2{0.0f, 3.0f}, 12.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::fromRGBA8(15, 23, 42).withAlpha(0.16f), Vec2{0.0f, 8.0f}, 24.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(212, 217, 226);
    s.wellBg = Color::fromRGBA8(233, 236, 242);
    s.wellBorder = Color::fromRGBA8(22, 28, 42).withAlpha(0.14f);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(32, 38, 52);
    s.ornamentPrimary = Color::fromRGBA8(92, 101, 120);
    s.ornamentSecondary = t.accent;
    s.accentDeep = Color::fromRGBA8(80, 62, 194);
    s.treeSelectionAccent = t.accent;
    s.liveColor = Color::fromRGBA8(22, 148, 72);
    s.warningColor = Color::fromRGBA8(184, 124, 10);
    s.dangerColor = Color::fromRGBA8(204, 44, 44);
    s.axisX = Color::fromRGBA8(204, 54, 54);
    s.axisY = Color::fromRGBA8(34, 144, 76);
    s.axisZ = Color::fromRGBA8(37, 112, 208);

    s.panelGradient = vgrad(Color::fromRGBA8(224, 228, 236), Color::fromRGBA8(216, 220, 229));
    s.topBarGradient = vgrad(Color::fromRGBA8(226, 230, 238), Color::fromRGBA8(216, 221, 230));
    s.headerGradient = vgrad(Color::fromRGBA8(218, 222, 231), Color::fromRGBA8(210, 215, 225));
    s.buttonNormalGradient = vgrad(Color::fromRGBA8(235, 238, 244), Color::fromRGBA8(225, 229, 237));
    s.buttonHoverGradient = vgrad(Color::fromRGBA8(242, 244, 248), Color::fromRGBA8(232, 236, 242));
    s.buttonActiveGradient = vgrad(Color::fromRGBA8(204, 209, 220), Color::fromRGBA8(214, 219, 228));
    s.primaryGradient = vgrad(Color::fromRGBA8(116, 100, 232), Color::fromRGBA8(88, 71, 206));
    s.primaryHoverGradient = vgrad(Color::fromRGBA8(128, 112, 240), Color::fromRGBA8(100, 83, 218));
    s.primaryActiveGradient = vgrad(Color::fromRGBA8(84, 67, 201), Color::fromRGBA8(70, 54, 180));

    s.panelBevel = BevelStyle{Color::white().withAlpha(0.45f), Color::transparent(), Color::white().withAlpha(0.20f)};
    s.controlBevel = BevelStyle{Color::white().withAlpha(0.55f), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::fromRGBA8(15, 23, 42).withAlpha(0.06f), Color::white().withAlpha(0.45f), Color::transparent()};

    s.panelShadow = ShadowStyle{Color::fromRGBA8(15, 23, 42).withAlpha(0.08f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::fromRGBA8(15, 23, 42).withAlpha(0.10f), Vec2{0.0f, 2.0f}, 8.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::fromRGBA8(15, 23, 42).withAlpha(0.08f), Vec2{0.0f, 1.0f}, 2.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{t.accent.withAlpha(0.18f), Vec2{0.0f, 0.0f}, 7.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 2.0f;

    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SpaceGrotesk-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    return s;
}

EditorThemeSpec makeKraken() noexcept
{
    EditorThemeSpec s{};
    s.id = EditorThemeId::Kraken;
    s.displayName = "Kraken";
    s.badgeText = "";
    s.assetFolder = "";

    Theme &t = s.base;
    t = octogui::darkTheme();
    t.background = Color::fromRGBA8(14, 6, 26);
    t.surface = Color::fromRGBA8(32, 16, 58).withAlpha(0.86f);
    t.surfaceRaised = Color::fromRGBA8(49, 25, 86).withAlpha(0.88f);
    t.surfaceHovered = Color::fromRGBA8(64, 34, 110).withAlpha(0.92f);
    t.surfaceActive = Color::fromRGBA8(24, 12, 44).withAlpha(0.94f);
    t.surfaceDisabled = Color::fromRGBA8(25, 13, 45).withAlpha(0.75f);
    t.border = Color::fromRGBA8(233, 213, 255).withAlpha(0.20f);
    t.borderStrong = Color::fromRGBA8(233, 213, 255).withAlpha(0.34f);
    t.borderDisabled = Color::fromRGBA8(233, 213, 255).withAlpha(0.08f);
    t.accent = Color::fromRGBA8(147, 83, 245);
    t.accentHovered = Color::fromRGBA8(169, 114, 255);
    t.accentActive = Color::fromRGBA8(122, 60, 224);
    t.accentText = Color::white();
    t.focus = Color::fromRGBA8(192, 132, 252);
    t.text = Color::fromRGBA8(247, 243, 255);
    t.textMuted = Color::fromRGBA8(196, 179, 223);
    t.textDisabled = Color::fromRGBA8(120, 101, 153);
    t.panelRadius = 0.0f;
    t.controlRadius = 7.0f;
    t.smallRadius = 5.0f;
    t.borderWidth = 1.0f;
    t.elevationLow = ShadowStyle{};
    t.elevationMedium = ShadowStyle{Color::fromRGBA8(8, 2, 18).withAlpha(0.54f), Vec2{0.0f, 5.0f}, 16.0f, 0.0f};
    t.elevationHigh = ShadowStyle{Color::fromRGBA8(8, 2, 18).withAlpha(0.68f), Vec2{0.0f, 10.0f}, 28.0f, 0.0f};

    s.panelBgSecondary = Color::fromRGBA8(24, 11, 46).withAlpha(0.86f);
    s.wellBg = Color::fromRGBA8(16, 7, 30).withAlpha(0.72f);
    s.wellBorder = Color::fromRGBA8(233, 213, 255).withAlpha(0.20f);
    s.wellText = t.text;
    s.panelTitleText = Color::fromRGBA8(247, 243, 255);
    s.ornamentPrimary = Color::fromRGBA8(216, 180, 254);
    s.ornamentSecondary = t.focus;
    s.accentDeep = Color::fromRGBA8(102, 44, 198);
    s.treeSelectionAccent = t.focus;
    s.liveColor = Color::fromRGBA8(74, 232, 168);
    s.warningColor = Color::fromRGBA8(248, 196, 86);
    s.dangerColor = Color::fromRGBA8(248, 104, 128);
    s.axisX = Color::fromRGBA8(248, 104, 128);
    s.axisY = Color::fromRGBA8(96, 224, 156);
    s.axisZ = Color::fromRGBA8(116, 178, 255);

    s.panelGradient = LinearGradient{Color::fromRGBA8(26, 11, 51).withAlpha(0.86f),
                                     Color::fromRGBA8(70, 27, 124).withAlpha(0.80f),
                                     Vec2{0.85f, 0.55f},
                                     true};
    s.topBarGradient = LinearGradient{Color::fromRGBA8(20, 9, 38),
                                      Color::fromRGBA8(52, 20, 92),
                                      Vec2{1.0f, 0.15f},
                                      true};
    s.headerGradient = LinearGradient{Color::fromRGBA8(30, 14, 56).withAlpha(0.88f),
                                      Color::fromRGBA8(56, 24, 98).withAlpha(0.84f),
                                      Vec2{1.0f, 0.25f},
                                      true};
    s.buttonNormalGradient =
        vgrad(Color::fromRGBA8(64, 34, 112).withAlpha(0.82f), Color::fromRGBA8(42, 20, 76).withAlpha(0.88f));
    s.buttonHoverGradient =
        vgrad(Color::fromRGBA8(82, 45, 138).withAlpha(0.88f), Color::fromRGBA8(55, 28, 98).withAlpha(0.92f));
    s.buttonActiveGradient =
        vgrad(Color::fromRGBA8(32, 15, 58).withAlpha(0.92f), Color::fromRGBA8(46, 22, 82).withAlpha(0.92f));
    s.primaryGradient =
        LinearGradient{Color::fromRGBA8(152, 86, 250), Color::fromRGBA8(116, 52, 218), Vec2{0.7f, 1.0f}, true};
    s.primaryHoverGradient =
        LinearGradient{Color::fromRGBA8(172, 110, 255), Color::fromRGBA8(134, 68, 236), Vec2{0.7f, 1.0f}, true};
    s.primaryActiveGradient =
        LinearGradient{Color::fromRGBA8(118, 56, 214), Color::fromRGBA8(92, 38, 182), Vec2{0.7f, 1.0f}, true};

    s.panelBevel = BevelStyle{Color::fromRGBA8(245, 232, 255).withAlpha(0.22f),
                              Color::transparent(),
                              Color::fromRGBA8(216, 180, 254).withAlpha(0.08f)};
    s.controlBevel =
        BevelStyle{Color::fromRGBA8(245, 232, 255).withAlpha(0.24f), Color::transparent(), Color::transparent()};
    s.wellBevel = BevelStyle{Color::fromRGBA8(8, 2, 18).withAlpha(0.45f),
                             Color::fromRGBA8(233, 213, 255).withAlpha(0.10f),
                             Color::transparent()};

    s.panelShadow = ShadowStyle{Color::fromRGBA8(8, 2, 18).withAlpha(0.48f), Vec2{0.0f, 4.0f}, 14.0f, 0.0f};
    s.topBarShadow = ShadowStyle{Color::fromRGBA8(8, 2, 18).withAlpha(0.50f), Vec2{0.0f, 2.0f}, 12.0f, 0.0f};
    s.controlShadow = ShadowStyle{Color::fromRGBA8(8, 2, 18).withAlpha(0.36f), Vec2{0.0f, 1.0f}, 4.0f, 0.0f};
    s.activeGlowShadow = ShadowStyle{Color::fromRGBA8(168, 85, 247).withAlpha(0.42f), Vec2{0.0f, 0.0f}, 12.0f, 0.0f};

    s.pressedOffsetY = 1.0f;
    s.seamGap = 2.0f;

    s.bodyFontFile = "Inter-Medium.ttf";
    s.bodyFontSize = 14;
    s.headingFontFile = "SpaceGrotesk-SemiBold.ttf";
    s.headingFontSize = 14;
    s.monoFontFile = "JetBrainsMono-Medium.ttf";
    s.monoFontSize = 13;
    return s;
}
} // namespace

octogui::Theme cthulhuTheme() noexcept
{
    return makeDark().base;
}

const EditorThemeSpec &editorThemeSpec(EditorThemeId id) noexcept
{
    static const std::array<EditorThemeSpec, EditorThemeCount> specs{makeDark(), makeLight(), makeKraken()};
    const auto index = static_cast<std::size_t>(id);
    return specs[index < EditorThemeCount ? index : 0];
}

const std::array<EditorThemeId, EditorThemeCount> &allEditorThemes() noexcept
{
    static constexpr std::array<EditorThemeId, EditorThemeCount> ids{EditorThemeId::Dark,
                                                                     EditorThemeId::Light,
                                                                     EditorThemeId::Kraken};
    return ids;
}
} // namespace Cthulhu::Editor
