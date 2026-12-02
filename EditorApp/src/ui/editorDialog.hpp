#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "OctoGui/Context.h"
#include "editorPanels.hpp"

namespace Cthulhu::Editor
{
enum class DialogChoice
{
    None,
    Primary,
    Secondary,
    Cancel
};

class EditorDialog
{
  public:
    void build(octogui::Context &ctx,
               octogui::NodeHandle root,
               octogui::NodeHandle editorContent,
               float width = 680.0f);
    void applyTheme(octogui::Context &ctx, const EditorThemeSpec &spec);
    void show(octogui::Context &ctx,
              std::string_view title,
              std::string_view message,
              std::string_view primary,
              std::string_view secondary,
              std::string_view cancel = "Cancel",
              ButtonRole primaryRole = ButtonRole::Primary,
              ButtonRole secondaryRole = ButtonRole::Neutral);
    void setDetails(octogui::Context &ctx, std::span<const std::string> lines);
    void setNotice(octogui::Context &ctx, std::string_view message);
    void setPrimaryEnabled(octogui::Context &ctx, bool enabled);
    void hide(octogui::Context &ctx);
    void setError(octogui::Context &ctx, std::string_view message);
    void setChoices(octogui::Context &ctx,
                    std::size_t index,
                    std::string_view label,
                    const std::vector<std::string> &items);

    [[nodiscard]] octogui::i32 selectedChoice(const octogui::Context &ctx, std::size_t index) const;

    [[nodiscard]] bool isOpen(const octogui::Context &ctx) const noexcept
    {
        return ctx.isVisible(backdrop);
    }

    [[nodiscard]] DialogChoice pollChoice(octogui::Context &ctx) const;

  private:
    octogui::NodeHandle content{}, backdrop{}, card{}, titleLabel{}, messageLabel{}, errorLabel{};
    std::array<octogui::NodeHandle, 3> buttons{};
    std::array<ButtonRole, 3> buttonRoles{ButtonRole::Primary, ButtonRole::Neutral, ButtonRole::Ghost};
    octogui::NodeHandle details{}, noticeLabel{}, previousFocus{};
    std::vector<octogui::NodeHandle> detailRows;
    std::array<octogui::NodeHandle, 2> choiceRows{}, choiceLabels{}, choices{};
    const EditorThemeSpec *themeSpec = &editorThemeSpec(EditorThemeId::Classic);
};
} // namespace Cthulhu::Editor
