#pragma once

#include <array>
#include <memory>
#include <string>
#include <string_view>

#include "assetEditor.hpp"
#include "editorPanels.hpp"
#include "weaponDefinition.hpp"

namespace Cthulhu::Editor
{
class WeaponAssetEditor final : public AssetEditor
{
  public:
    WeaponAssetEditor(Assets::AssetId id, std::string_view resourcePath);

    [[nodiscard]] Assets::AssetId assetId() const noexcept override
    {
        return id;
    }

    [[nodiscard]] Assets::AssetType assetType() const noexcept override
    {
        return Assets::AssetType::Weapon;
    }

    [[nodiscard]] std::string_view assetPath() const noexcept override
    {
        return path;
    }

    [[nodiscard]] std::string_view title() const noexcept override
    {
        return titleText;
    }

    bool load(Engine &engine, std::string &error) override;
    void build(octogui::Context &ctx, octogui::NodeHandle parent) override;
    void applyTheme(octogui::Context &ctx, const EditorThemeSpec &spec) override;
    void update(octogui::Context &ctx, Engine &engine, Scribe::Session &session, bool canEdit) override;

    [[nodiscard]] bool isDirty() const noexcept override
    {
        return draft != saved;
    }

    bool save(octogui::Context &ctx, Engine &engine, Scribe::Session &session, std::string &error) override;
    bool revert(octogui::Context &ctx, Engine &engine, std::string &error) override;
    void onAssetMoved(std::string_view newPath) override;

  private:
    void setPath(std::string_view newPath);
    void syncInputsFromDraft(octogui::Context &ctx);
    void syncDraftFromInputs(const octogui::Context &ctx);
    void refreshDerivedStats(octogui::Context &ctx);
    void syncResetButtons(octogui::Context &ctx, bool canEdit);

    Assets::AssetId id{};
    std::string path;
    std::string titleText;

    Assets::WeaponDefinition saved{};
    Assets::WeaponDefinition draft{};

    octogui::NodeHandle detailsScroll{};
    ComponentSection combatSection{};
    ComponentSection ammoSection{};
    octogui::NodeHandle fireRateInput{}, maxRangeInput{}, damageInput{};
    octogui::NodeHandle magazineSizeInput{}, startingReserveInput{}, reloadTimeInput{};
    std::array<octogui::NodeHandle, 6> fieldLabels{};
    std::array<IconButton, 6> resetButtons{};

    octogui::NodeHandle statsCard{}, statsHeading{}, statsSeparator{};
    std::array<octogui::NodeHandle, 5> statNameLabels{};
    std::array<octogui::NodeHandle, 5> statValueLabels{};
};

[[nodiscard]] std::unique_ptr<AssetEditor> createWeaponAssetEditor(Assets::AssetId id, std::string_view resourcePath);
} // namespace Cthulhu::Editor