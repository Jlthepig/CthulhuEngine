#include "editorShell.hpp"

#include <GLFW/glfw3.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "engine.hpp"
#include "input.hpp"
#include "session.hpp"
#include "window.hpp"

namespace Cthulhu::Editor
{
bool EditorShell::handleExit(Context &ctx, Engine &engine, Scribe::Session &session)
{
    const auto finish = [&]() {
        if (!closingAllScenes)
            return true;

        const auto result = closeAllSceneTabs(ctx, engine, session);
        closingAllScenes = false;
        exitDialog.hide(ctx);
        contentBrowserUI.reportError(ctx, result.error);
        return false;
    };

    if (exitDialog.isOpen(ctx))
    {
        const auto choice = exitDialog.pollChoice(ctx);
        ctx.clearEvents();
        if (closingTab)
        {
            handleSceneTabClose(ctx, engine, session, choice);
            return false;
        }
        switch (choice)
        {
            case DialogChoice::None:
                return false;
            case DialogChoice::Cancel:
                closingAllScenes = false;
                exitDialog.hide(ctx);
                if (resumePlayOnCancel && engine.isPlaying())
                    engine.setSimulationState(SimulationState::Running);
                Core::Input::resetMouseTracking();
                return false;
            case DialogChoice::Secondary:
                return finish();
            case DialogChoice::Primary:
                if (engine.isPlaying())
                {
                    if (!engine.stop())
                    {
                        exitDialog.setError(ctx, "Could not return to the edit scene.");
                        return false;
                    }

                    restoreSceneView(engine);
                }

                if (const auto saved = saveSceneTabs(ctx, engine, session);
                    saved.status != Scribe::Result::Status::Applied)
                {
                    exitDialog.setError(ctx, saved.error);
                    return false;
                }
                return finish();
        }
    }

    ctx.closeContextMenu();
    ctx.clearFocus();
    clearAssetDrag(engine);
    assetFeedback.clear();
    contentBrowserUI.clearFolderDropHighlight(ctx);

    const auto generation = engine.getSceneGeneration();
    viewportPanelUI.updateMarquee(ctx, sceneNode, false, generation);
    if (!viewportPanelUI.finishGizmoDrag(session, false))
    {
        closingAllScenes = false;
        contentBrowserUI.reportError(ctx, "Could not finish the transform preview. Try closing again.");
        ctx.clearEvents();
        return false;
    }

    uiEvents.clear();
    UIEvent event;
    while (ctx.pollEvent(event))
    {
        if (event.type != UIEventType::ValueChanged || !ctx.isValid(event.target))
            continue;

        const auto type = ctx.tree().type(event.target);
        if (type == NodeType::TextInput || type == NodeType::NumericInput)
            uiEvents.push_back(event);
    }

    inspectorUI.update(ctx,
                       engine,
                       session,
                       engine.getActiveScene(),
                       hierarchyPanelUI.selectedEntity(),
                       uiEvents,
                       generation,
                       false);
    session.endMerge();

    std::string dirtyNames;
    std::size_t dirtyCount = 0;
    const auto addDirty = [&](std::string_view name) {
        if (dirtyCount++ != 0)
            dirtyNames += ", ";
        dirtyNames += name.empty() ? "Untitled" : name;
    };

    if (const auto name = engine.unsavedEditSceneName())
        addDirty(*name);
    for (const auto &tab : sceneTabs)
    {
        if (tab.document && tab.document->snapshot.dirty)
            addDirty(tab.document->snapshot.name);
    }
    if (dirtyCount == 0)
        return finish();

    resumePlayOnCancel = engine.isPlaying() && engine.getSimulationState() == SimulationState::Running;
    if (resumePlayOnCancel)
        engine.setSimulationState(SimulationState::Paused);

    glfwSetInputMode(engine.getWindow()->getWindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    Core::Input::resetMouseTracking();
    exitDialog.show(ctx,
                    closingAllScenes ? "Save changes before closing all scenes?" : "Save changes before exiting?",
                    dirtyNames,
                    dirtyCount == 1 ? "Save" : "Save All",
                    "Discard Changes",
                    "Cancel",
                    ButtonRole::Primary,
                    ButtonRole::Destructive);
    return false;
}
} // namespace Cthulhu::Editor
