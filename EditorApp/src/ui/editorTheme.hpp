#pragma once

#include <array>
#include <string_view>

#include "OctoGui/Style.h"
#include "editorAppearance.hpp"

namespace Cthulhu::Editor
{
struct EditorThemeTextures
{
    octogui::TextureHandle grain{};
};

struct EditorThemeSpec
{
    EditorThemeId id = EditorThemeId::Classic;
    std::string_view displayName;
    std::string_view badgeText;
    std::string_view assetFolder;

    octogui::Theme base{};

    octogui::Color panelBgSecondary{};
    octogui::Color wellBg{};
    octogui::Color wellBorder{};
    octogui::Color wellText{};
    octogui::Color panelTitleText{};
    octogui::Color ornamentPrimary{};
    octogui::Color ornamentSecondary{};
    octogui::Color accentDeep{};
    octogui::Color treeSelectionAccent{};
    octogui::Color liveColor{};
    octogui::Color warningColor{};
    octogui::Color dangerColor{};
    octogui::Color axisX{};
    octogui::Color axisY{};
    octogui::Color axisZ{};

    octogui::LinearGradient panelGradient{};
    octogui::LinearGradient topBarGradient{};
    octogui::LinearGradient headerGradient{};
    octogui::LinearGradient buttonNormalGradient{};
    octogui::LinearGradient buttonHoverGradient{};
    octogui::LinearGradient buttonActiveGradient{};
    octogui::LinearGradient primaryGradient{};
    octogui::LinearGradient primaryHoverGradient{};
    octogui::LinearGradient primaryActiveGradient{};

    octogui::BevelStyle panelBevel{};
    octogui::BevelStyle controlBevel{};
    octogui::BevelStyle wellBevel{};
    octogui::CornerRivetsStyle panelRivets{};

    octogui::ShadowStyle panelShadow{};
    octogui::ShadowStyle topBarShadow{};
    octogui::ShadowStyle controlShadow{};
    octogui::ShadowStyle activeGlowShadow{};

    octogui::CornerStyle cornerStyle = octogui::CornerStyle::Rounded;
    octogui::CheckboxShape checkboxShape = octogui::CheckboxShape::Square;
    float pressedOffsetY = 1.0f;
    float seamGap = 4.0f;
    float cornerOrnamentSize = 0.0f;
    bool cornersTopRightOnly = false;
    bool componentHeaderLeftAccent = false;
    bool activeToolBottomLed = false;

    std::string_view hierarchyPrefix;
    std::string_view inspectorPrefix;
    std::string_view browserPrefix;

    std::string_view bodyFontFile;
    octogui::u32 bodyFontSize = 14;
    std::string_view headingFontFile;
    octogui::u32 headingFontSize = 14;
    std::string_view monoFontFile;
    octogui::u32 monoFontSize = 13;

    bool hasGrain = false;
    bool hasCorners = false;
    bool hasStatusSigil = false;
    bool hasTopBarRelief = false;
    bool hasInspectorRelief = false;
};

[[nodiscard]] const EditorThemeSpec &editorThemeSpec(EditorThemeId id) noexcept;
[[nodiscard]] const std::array<EditorThemeId, EditorThemeCount> &allEditorThemes() noexcept;
[[nodiscard]] octogui::Theme cthulhuTheme() noexcept;

inline constexpr octogui::Color DangerColor = octogui::Color::fromRGBA8(232, 98, 98);
inline constexpr octogui::Color LiveColor = octogui::Color::fromRGBA8(121, 253, 0);
inline constexpr octogui::Color WarningColor = octogui::Color::fromRGBA8(230, 193, 80);

inline constexpr octogui::ShadowStyle PanelShadow{octogui::Color::black().withAlpha(0.85f),
                                                  octogui::Vec2{0.0f, 2.0f},
                                                  6.0f,
                                                  0.0f};
inline constexpr octogui::ShadowStyle TopBarShadow{octogui::Color::black().withAlpha(0.80f),
                                                   octogui::Vec2{0.0f, 2.0f},
                                                   10.0f,
                                                   0.0f};
} // namespace Cthulhu::Editor
