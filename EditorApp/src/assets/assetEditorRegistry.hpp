#pragma once

#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "OctoGui/Color.h"
#include "assetId.hpp"
#include "assetType.hpp"
#include "command.hpp"

namespace Cthulhu::Scribe
{
class Session;
}

namespace Cthulhu::Editor
{
class AssetEditor;

struct AssetTypeDescriptor
{
    using CreateAssetFn = Scribe::AssetResult (*)(Scribe::Session &session, std::string_view resourcePath);
    using CreateEditorFn = std::unique_ptr<AssetEditor> (*)(Assets::AssetId id, std::string_view resourcePath);

    Assets::AssetType type = Assets::AssetType::Unknown;
    std::string_view displayName;
    std::string_view pluralName;
    std::string_view extension;
    std::string_view defaultBaseName;
    std::string_view icon;
    octogui::Color accentColor{};
    CreateAssetFn createAsset = nullptr;
    CreateEditorFn createEditor = nullptr;

    [[nodiscard]] bool canCreate() const noexcept
    {
        return createAsset != nullptr;
    }

    [[nodiscard]] bool canEdit() const noexcept
    {
        return createEditor != nullptr;
    }
};

class AssetEditorRegistry
{
  public:
    AssetEditorRegistry();

    void registerType(AssetTypeDescriptor descriptor);
    void setEditorFactory(Assets::AssetType type, AssetTypeDescriptor::CreateEditorFn factory);

    [[nodiscard]] const AssetTypeDescriptor *find(Assets::AssetType type) const noexcept;
    [[nodiscard]] std::span<const AssetTypeDescriptor> all() const noexcept
    {
        return descriptors;
    }

    [[nodiscard]] bool canCreate(Assets::AssetType type) const noexcept;
    [[nodiscard]] bool canEdit(Assets::AssetType type) const noexcept;

    [[nodiscard]] std::unique_ptr<AssetEditor> createEditor(Assets::AssetType type,
                                                            Assets::AssetId id,
                                                            std::string_view resourcePath) const;

  private:
    std::vector<AssetTypeDescriptor> descriptors;
};

[[nodiscard]] AssetEditorRegistry &assetEditorRegistry();
} // namespace Cthulhu::Editor