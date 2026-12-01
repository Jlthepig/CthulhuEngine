#pragma once

namespace Cthulhu::Editor
{
// Shared editor sizes. 
// use these to have consistent sizing across the editor UI.

inline constexpr float SpaceXs = 2.0f;
inline constexpr float SpaceS = 4.0f;
inline constexpr float SpaceM = 8.0f;
inline constexpr float SpaceL = 12.0f;
inline constexpr float SpaceXl = 16.0f;

inline constexpr float RowHeight = 24.0f;              // single-line labels, breadcrumbs, list rows
inline constexpr float ControlHeight = 26.0f;          // buttons, text and number inputs, dropdowns
inline constexpr float ComponentHeaderHeight = 28.0f;  // Inspector component section headers
inline constexpr float SceneTabHeight = 29.0f;         // scene tab strip
inline constexpr float PanelHeaderHeight = 30.0f;      // panel titles, settings sections
inline constexpr float ToolbarHeight = 34.0f;          // panel and viewport toolbars
inline constexpr float DialogButtonHeight = 29.0f;     // dialog and settings action buttons
inline constexpr float StatusBarHeight = 24.0f;
inline constexpr float TopBarHeight = 38.0f;

inline constexpr float IconSize = 15.0f;
inline constexpr float SmallIconSize = 12.0f;
inline constexpr float IconButtonSize = 24.0f;
inline constexpr float ToolButtonWidth = 28.0f;
inline constexpr float LogoSize = 24.0f;
inline constexpr float AxisChipWidth = 16.0f;

inline constexpr float TreeRowHeight = 24.0f;
} // namespace Cthulhu::Editor