#include "assetEditorRegistry.hpp"
#include "assetEditor.hpp"
#include "weaponAssetEditor.hpp"
#include "materialAssetEditor.hpp"
#include "session.hpp"

namespace Cthulhu::Editor
{
namespace
{
Scribe::AssetResult createWeaponAsset(Scribe::Session &session, std::string_view resourcePath)
{
    return session.createWeaponDefinition(resourcePath);
}

Scribe::AssetResult createMaterialAsset(Scribe::Session &session, std::string_view resourcePath)
{
    return session.createMaterialAsset(resourcePath);
}
} // namespace

AssetEditorRegistry::AssetEditorRegistry()
{
    registerType({
        .type = Assets::AssetType::Model,
        .displayName = "Model",
        .pluralName = "Models",
        .extension = ".glb",
        .defaultBaseName = "NewModel",
        .icon = "box",
        .accentColor = octogui::Color::fromRGBA8(232, 160, 72),
    });

    registerType({
        .type = Assets::AssetType::Audio,
        .displayName = "Audio",
        .pluralName = "Audio",
        .extension = ".wav",
        .defaultBaseName = "NewAudio",
        .icon = "audio",
        .accentColor = octogui::Color::fromRGBA8(222, 110, 180),
    });

    registerType({
        .type = Assets::AssetType::Scene,
        .displayName = "Scene",
        .pluralName = "Scenes",
        .extension = ".scene",
        .defaultBaseName = "NewScene",
        .icon = "file-code",
        .accentColor = octogui::Color::fromRGBA8(160, 132, 238),
    });

    registerType({
        .type = Assets::AssetType::Weapon,
        .displayName = "Weapon Definition",
        .pluralName = "Weapons",
        .extension = ".weapon",
        .defaultBaseName = "NewWeapon",
        .icon = "weapon",
        .accentColor = octogui::Color::fromRGBA8(96, 198, 178),
        .createAsset = &createWeaponAsset,
        .createEditor = &createWeaponAssetEditor
    });

    registerType({
        .type = Assets::AssetType::Texture,
        .displayName = "Texture",
        .pluralName = "Textures",
        .extension = ".hdr",
        .defaultBaseName = "NewTexture",
        .icon = "eye",
        .accentColor = octogui::Color::fromRGBA8(110, 178, 245),
    });

    registerType({
        .type = Assets::AssetType::Material,
        .displayName = "Material",
        .pluralName = "Materials",
        .extension = ".material",
        .defaultBaseName = "NewMaterial",
        .icon = "mesh",
        .accentColor = octogui::Color::fromRGBA8(235, 108, 128),
        .createAsset = &createMaterialAsset,
        .createEditor = &createMaterialAssetEditor,
    });
}

void AssetEditorRegistry::registerType(AssetTypeDescriptor descriptor)
{
    for (auto &existing : descriptors)
    {
        if (existing.type == descriptor.type)
        {
            existing = descriptor;
            return;
        }
    }
    descriptors.push_back(descriptor);
}

void AssetEditorRegistry::setEditorFactory(Assets::AssetType type, AssetTypeDescriptor::CreateEditorFn factory)
{
    for (auto &descriptor : descriptors)
    {
        if (descriptor.type == type)
        {
            descriptor.createEditor = factory;
            return;
        }
    }
}

const AssetTypeDescriptor *AssetEditorRegistry::find(Assets::AssetType type) const noexcept
{
    for (const auto &descriptor : descriptors)
    {
        if (descriptor.type == type)
            return &descriptor;
    }
    return nullptr;
}

bool AssetEditorRegistry::canCreate(Assets::AssetType type) const noexcept
{
    const auto *descriptor = find(type);
    return descriptor && descriptor->canCreate();
}

bool AssetEditorRegistry::canEdit(Assets::AssetType type) const noexcept
{
    const auto *descriptor = find(type);
    return descriptor && descriptor->canEdit();
}

std::unique_ptr<AssetEditor> AssetEditorRegistry::createEditor(Assets::AssetType type,
                                                               Assets::AssetId id,
                                                               std::string_view resourcePath) const
{
    const auto *descriptor = find(type);
    if (!descriptor || !descriptor->createEditor)
        return nullptr;
    return descriptor->createEditor(id, resourcePath);
}

AssetEditorRegistry &assetEditorRegistry()
{
    static AssetEditorRegistry registry;
    return registry;
}
} // namespace Cthulhu::Editor