#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assetEditor.hpp"
#include "editorDialog.hpp"
#include "editorUi.hpp"

namespace Cthulhu
{
class Engine;
}

namespace Cthulhu::Assets
{
class AssetRegistry;
}

namespace Cthulhu::Core
{
class Window;
}

namespace Cthulhu::Scribe
{
class Session;
}

namespace Cthulhu::Editor
{
class AssetEditorWindow
{
  public:
    [[nodiscard]] bool openAsset(const Core::Window &parent,
                                 const std::filesystem::path &resources,
                                 Engine &engine,
                                 Assets::AssetId id,
                                 EditorThemeId theme,
                                 std::string &error);
    void applyTheme(EditorThemeId theme);
    void syncWithRegistry(const Assets::AssetRegistry &registry);
    void frame(Engine &engine, Scribe::Session &session);
    void close();

    [[nodiscard]] bool hasUnsavedAsset(Assets::AssetId id) const noexcept;
    [[nodiscard]] Assets::AssetId takeBrowseRequest();

    [[nodiscard]] bool deferQuit();
    [[nodiscard]] bool waitingForQuit() const noexcept
    {
        return quitDeferred;
    }

  private:
    struct Tab
    {
        Assets::AssetId id{};
        std::unique_ptr<AssetEditor> editor;
        octogui::NodeHandle tabRoot{};
        octogui::NodeHandle tabButton{};
        octogui::NodeHandle tabIcon{};
        octogui::NodeHandle tabLabel{};
        octogui::NodeHandle tabClose{};
        octogui::NodeHandle tabCloseIcon{};
        octogui::NodeHandle page{};
        bool missing = false;
        bool lastDirty = false;
    };

    bool ensureWindow(const Core::Window &parent, const std::filesystem::path &resources, EditorThemeId theme);
    void buildChrome();
    void applyWindowTheme();
    void styleTabs();
    void selectTab(std::size_t index);
    void removeTab(std::size_t index);
    bool saveTab(std::size_t index, Engine &engine, Scribe::Session &session, std::string &error);
    void showNotice(std::string_view text, bool isError = false);
    void updateWindowTitle();
    void updateToolbar(Engine &engine, Scribe::Session &session, bool canEdit);
    [[nodiscard]] std::optional<std::size_t> findTab(Assets::AssetId id) const noexcept;
    [[nodiscard]] bool anyDirty() const noexcept;

    Core::Window *window = nullptr;
    std::optional<EditorUi> ui;

    octogui::NodeHandle contentRoot{}, tabBar{}, toolbar{}, toolbarSeparator{};
    octogui::NodeHandle saveButton{}, saveIcon{}, revertButton{}, browseButton{}, browseIcon{}, pathLabel{};
    octogui::NodeHandle noticeBar{}, noticeLabel{}, bodyHost{};
    EditorDialog dialog;

    std::vector<Tab> tabs;
    std::size_t activeTab = 0;

    std::optional<std::size_t> closingTabIndex;
    bool closingWindow = false;
    bool closeWindowPending = false;
    bool quitDeferred = false;

    Assets::AssetId browseRequest{};
    std::string noticeText;
    bool noticeIsError = false;
    std::string lastWindowTitle;
};
} // namespace Cthulhu::Editor