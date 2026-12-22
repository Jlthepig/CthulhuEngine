#include "Systems/InteractionSystem.h"
#include "Systems/EventSystem.h"
#include "Systems/WidgetSystem.h"

namespace octogui {

const InteractionState &InteractionSystem::state() const noexcept {
  return interaction;
}

void InteractionSystem::suspend(Tree& tree, WidgetSystem& widgets, EventSystem& events, Vec2 mousePosition) {
    const InteractionState previous = interaction;

    if (tree.isValid(previous.active)) {
        const NodeType type = tree.type(previous.active);
        if (type == NodeType::TreeView) {
            widgets.cancelTreeViewPress(tree, previous.active);
        } else if (type == NodeType::NodeGraph) {
            widgets.cancelNodeGraphInteraction(tree, previous.active);
        } else if (type == NodeType::TextInput ||
                   type == NodeType::NumericInput) {
            widgets.endTextInputSelection(tree, previous.active);
            if (type == NodeType::NumericInput) {
                widgets.endNumericInputDrag(tree, previous.active);
            }
        }
    }

    if (tree.isValid(previous.hovered)) {
        if (tree.type(previous.hovered) == NodeType::TreeView) {
            widgets.clearTreeViewHover(tree, previous.hovered);
        } else if (tree.type(previous.hovered) == NodeType::NodeGraph) {
            widgets.clearNodeGraphHover(tree, previous.hovered);
        }
        events.pushPointer(UIEventType::PointerLeave, previous.hovered, mousePosition);
    }

    if (tree.isValid(panningGraph)) {
        widgets.cancelNodeGraphInteraction(tree, panningGraph);
        panningGraph = {};
    }

    resetTransientState();
    interaction.hovered = {};
    interaction.active = {};
    interaction.scrollbarHovered = {};
    interaction.scrollbarActive = {};
    interaction.splitterHovered = {};
    interaction.splitterActive = {};
    scrollbarGrabOffsetY = 0.0f;
    splitterGrabOffset = 0.0f;

    markInteractionChanges(tree, previous);
}

void InteractionSystem::resetTransientState() noexcept {
  interaction.pointerHit = {};
  interaction.pressed = NodeHandle{};
  interaction.released = NodeHandle{};
  interaction.clicked = NodeHandle{};
}

void InteractionSystem::validateTrackedNodes(Tree& tree, WidgetSystem& widgets, EventSystem& events) {
  if (!tree.isValid(interaction.active) ||
      !tree.isVisibleBranch(interaction.active) ||
      !isEnabledBranch(tree, interaction.active) ||
      !hasFlag(tree.flags(interaction.active), NodeFlags::Interactive)) {
    interaction.active = NodeHandle{};
  }

  if (!tree.isValid(interaction.focused) ||
      !tree.isVisibleBranch(interaction.focused) ||
      !isEnabledBranch(tree, interaction.focused)) {
    clearFocus(tree, widgets, events);
  }

  if (!tree.isValid(interaction.splitterActive) ||
      !tree.isVisibleBranch(interaction.splitterActive) ||
      !isEnabledBranch(tree, interaction.splitterActive) ||
      tree.type(interaction.splitterActive) != NodeType::SplitContainer) {
    interaction.splitterActive = NodeHandle{};
    splitterGrabOffset = 0.0f;
  }

  if (!tree.isValid(interaction.scrollbarActive) ||
      !tree.isVisibleBranch(interaction.scrollbarActive) ||
      !isEnabledBranch(tree, interaction.scrollbarActive)) {
    interaction.scrollbarActive = NodeHandle{};
  } else {
    const LayoutStyle* style =
        tree.layoutStyle(interaction.scrollbarActive);

    if (!style || !style->scrollY ||
        tree.maxScrollOffsetY(interaction.scrollbarActive) <= 0.0f) {
      interaction.scrollbarActive = NodeHandle{};
    }
  }
}

void InteractionSystem::markInteractionChanges(Tree& tree, const InteractionState& previous) {
  markStateChangeDirty(tree, previous.hovered, interaction.hovered);

  markStateChangeDirty(tree, previous.active,interaction.active);

  markStateChangeDirty(tree, previous.scrollbarHovered, interaction.scrollbarHovered);

  markStateChangeDirty(tree, previous.scrollbarActive, interaction.scrollbarActive);

  markStateChangeDirty(tree, previous.splitterHovered, interaction.splitterHovered);

  markStateChangeDirty(tree, previous.splitterActive, interaction.splitterActive);
}

void InteractionSystem::update(Tree& tree, NodeHandle root, const InputState& input, WidgetSystem& widgets, EventSystem& events, TextSystem& text) {
  const InteractionState previous = interaction;

  resetTransientState();

  if (!tree.isValid(root)) {
    interaction.hovered = NodeHandle{};
    interaction.active = NodeHandle{};
    interaction.scrollbarHovered = NodeHandle{};
    interaction.scrollbarActive = NodeHandle{};
    interaction.splitterHovered = NodeHandle{};
    interaction.splitterActive = NodeHandle{};

    clearFocus(tree, widgets, events);
    markInteractionChanges(tree, previous);

    return;
  }

  validateTrackedNodes(tree, widgets, events);

  updatePointerTargets(tree, root, input, widgets, events);

  if (tree.isValid(panningGraph) &&
      (!tree.isValid(panningGraph) ||
       tree.type(panningGraph) != NodeType::NodeGraph ||
       !tree.isVisibleBranch(panningGraph) ||
       !isEnabledBranch(tree, panningGraph))) {
    panningGraph = {};
  }
  NodeHandle panTarget = panningGraph;
  if (!tree.isValid(panTarget) && tree.isValid(interaction.hovered) &&
      tree.type(interaction.hovered) == NodeType::NodeGraph) {
    panTarget = interaction.hovered;
  }
  if (tree.isValid(panTarget)) {
    widgets.updateNodeGraphPan(tree, panTarget, input,
                               interaction.hovered == panTarget);
    const NodeGraphState* gs = tree.nodeGraphState(panTarget);
    panningGraph = (gs && gs->panning) ? panTarget : NodeHandle{};
  }

  handleLeftPress(tree, input, widgets, events, text);
  updateActivePointerDrag(tree, input, widgets, events, text);
  handleLeftRelease(tree, input, widgets, events, text);

  if (tree.isValid(interaction.active) &&
      !input.mouse.isDown(MouseButton::Left)) {
    interaction.active = NodeHandle{};
  }

  updateFocusedEditing(tree, input, widgets, events, text);

  markInteractionChanges(tree, previous);
}

void InteractionSystem::onNodeDestroyed(Tree &tree, EventSystem &events, NodeHandle handle) noexcept {
  if (!tree.isValid(handle)) {
    return;
  }

  if (panningGraph == handle) {
    panningGraph = {};
  }

  if (interaction.pointerHit == handle) {
    interaction.pointerHit = {};
  }

  if (interaction.hovered == handle) {
    interaction.hovered = NodeHandle{};
  }
  if (interaction.active == handle) {
    interaction.active = NodeHandle{};
  }

  if (interaction.focused == handle) {
    const NodeHandle previous =
        interaction.focused;

    interaction.focused =
        NodeHandle{};

    markStateChangeDirty(tree,previous,interaction.focused);
    
    events.push(UIEventType::FocusLost,previous);
  }

  if (interaction.pressed == handle) {
    interaction.pressed = NodeHandle{};
  }
  if (interaction.released == handle) {
    interaction.released = NodeHandle{};
  }
  if (interaction.clicked == handle) {
    interaction.clicked = NodeHandle{};
  }

  if (interaction.scrollbarHovered == handle) {
    interaction.scrollbarHovered = NodeHandle{};
  }

  if (interaction.scrollbarActive == handle) {
    interaction.scrollbarActive = NodeHandle{};
    scrollbarGrabOffsetY = 0.0f;
  }

  if (interaction.splitterHovered == handle) {
    interaction.splitterHovered = NodeHandle{};
  }

  if (interaction.splitterActive == handle) {
    interaction.splitterActive = NodeHandle{};
    splitterGrabOffset = 0.0f;
  }
}

} // namespace octogui
