#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace Cthulhu::Editor
{
enum class EditorThemeId : std::uint8_t
{
    Classic = 0,
    Bathyscaphe,
    Ironworks,
    Grimoire,
    Atelier,
    Monolith,
    Copperplate,
    Obsidian,
    Blueprint,
    Kintsugi,
    Count
};

inline constexpr std::size_t EditorThemeCount = static_cast<std::size_t>(EditorThemeId::Count);

[[nodiscard]] std::string_view editorThemeKey(EditorThemeId id) noexcept;
[[nodiscard]] std::optional<EditorThemeId> editorThemeFromKey(std::string_view key) noexcept;

[[nodiscard]] EditorThemeId loadEditorAppearance();
void saveEditorAppearance(EditorThemeId id);
} // namespace Cthulhu::Editor
