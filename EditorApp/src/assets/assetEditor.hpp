#pragma once

#include <string>
#include <string_view>

#include "OctoGui/Context.h"
#include "assetId.hpp"
#include "assetType.hpp"
#include "editorTheme.hpp"

namespace Cthulhu
{
class Engine;
}

namespace Cthulhu::Scribe
{
class Session;
}

namespace Cthulhu::Editor
{

class EditorUi;
class AssetEditor
{
  public:
    virtual ~AssetEditor() = default;

    [[nodiscard]] virtual Assets::AssetId assetId() const noexcept = 0;
    [[nodiscard]] virtual Assets::AssetType assetType() const noexcept = 0;
    [[nodiscard]] virtual std::string_view assetPath() const noexcept = 0;
    [[nodiscard]] virtual std::string_view title() const noexcept = 0;

    virtual bool load(Engine &engine, std::string &error) = 0;
    virtual void build(octogui::Context &ctx, octogui::NodeHandle parent) = 0;
    virtual void applyTheme(octogui::Context &ctx, const EditorThemeSpec &spec) = 0;
    virtual void update(octogui::Context &ctx, Engine &engine, Scribe::Session &session, bool canEdit) = 0;

    [[nodiscard]] virtual bool isDirty() const noexcept = 0;
    virtual bool save(octogui::Context &ctx, Engine &engine, Scribe::Session &session, std::string &error) = 0;
    virtual bool revert(octogui::Context &ctx, Engine &engine, std::string &error) = 0;

    virtual void onAssetMoved(std::string_view newPath) = 0;
    virtual void renderViewport(const EditorUi &, Engine &, int, int) {}

    // Hook for future per-asset Undo/Redo << set aside for steps beyond 4.12 >> 
    [[nodiscard]] virtual bool canUndo() const noexcept
    {
        return false;
    }

    [[nodiscard]] virtual bool canRedo() const noexcept
    {
        return false;
    }

    virtual void undo(octogui::Context &)
    {}

    virtual void redo(octogui::Context &)
    {}
};
} // namespace Cthulhu::Editor