#include <algorithm>
#include <cmath>
#include <chrono>

#include "Internal/LayoutGeometry.h"
#include "Internal/NodeGraphInternal.h"
#include "Systems/StyleSystem.h"
#include "Systems/WidgetSystem.h"

namespace octogui {
namespace {

using namespace detail;

template <typename Slot>
void bumpGeneration(Slot& slot) noexcept {
  ++slot.generation;
  if (slot.generation == 0) {
    slot.generation = 1;
  }
}

void pushEvent(NodeGraphState& state, GraphEvent event) {
  state.pendingEvents.push_back(event);
}

void bringToFront(NodeGraphState& state, GraphNodeId id) {
  const auto it = std::find(state.drawOrder.begin(), state.drawOrder.end(), id);
  if (it != state.drawOrder.end()) {
    state.drawOrder.erase(it);
    state.drawOrder.push_back(id);
  }
}

void removeLinksForPin(NodeGraphState& state, GraphPinId pinId, bool emitEvents) {
  for (usize i = 0; i < state.links.size(); ++i) {
    GraphLinkSlot& link = state.links[i];
    if (!link.alive || (link.fromPin != pinId && link.toPin != pinId)) {
      continue;
    }
    const GraphLinkId linkId{static_cast<u32>(i), link.generation};
    const GraphPinId fromPin = link.fromPin;
    const GraphPinId toPin = link.toPin;

    link.alive = false;
    link.fromPin = {};
    link.toPin = {};
    bumpGeneration(link);
    state.freeLinks.push_back(static_cast<u32>(i));

    if (state.selectedLink == linkId) {
      state.selectedLink = {};
    }
    if (state.hoveredLink == linkId) {
      state.hoveredLink = {};
    }
    if (emitEvents) {
      GraphEvent ev{};
      ev.type = GraphEventType::LinkRemoved;
      ev.link = linkId;
      ev.fromPin = fromPin;
      ev.toPin = toPin;
      pushEvent(state, ev);
    }
  }
}

u64 nowMilliseconds() noexcept {
  using namespace std::chrono;
  return static_cast<u64>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

} // namespace

NodeHandle WidgetSystem::createNodeGraph(Tree& tree, StyleSystem& styles,
                                         NodeHandle parent) {
  NodeHandle handle =
      createNode(tree, styles, NodeType::NodeGraph, parent);

  tree.setInteractive(handle, true);
  tree.setFocusable(handle, true);

  LayoutStyle* layout = tree.layoutStyle(handle);
  if (layout) {
    layout->preferredSize = Vec2{600.0f, 420.0f};
    layout->minSize = Vec2{240.0f, 180.0f};
    layout->padding = Padding{1.0f};
    layout->clip = true;
  }

  return handle;
}

GraphNodeId WidgetSystem::addGraphNode(Tree& tree, NodeHandle graph,
                                       std::string_view title, Vec2 position,
                                       Color headerColor, u64 userValue) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return {};
  }

  u32 index = 0;
  if (!state->freeNodes.empty()) {
    index = state->freeNodes.back();
    state->freeNodes.pop_back();
  } else {
    index = static_cast<u32>(state->nodes.size());
    state->nodes.emplace_back();
  }

  GraphNodeSlot& slot = state->nodes[index];
  slot.title.assign(title);
  slot.position = position;
  slot.width = 180.0f;
  slot.headerColor = headerColor;
  slot.userValue = userValue;
  slot.deletable = true;
  slot.previewKind = GraphPreviewKind::None;
  slot.previewColor = Color::transparent();
  slot.previewTexture = {};
  slot.previewText.clear();
  slot.inputs.clear();
  slot.outputs.clear();
  slot.alive = true;
  slot.reroute = false;

  const GraphNodeId id{index, slot.generation};
  state->drawOrder.push_back(id);
  tree.markPaintDirty(graph);
  return id;
}

bool WidgetSystem::removeGraphNode(Tree& tree, NodeHandle graph,
                                   GraphNodeId nodeId) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return false;
  }
  GraphNodeSlot* slot = graphNode(*state, nodeId);
  if (!slot) {
    return false;
  }

  // Capture single upstream >>> downstream connections for auto-heal delete
  GraphPinId healFrom{};
  std::vector<GraphPinId> healTargets;
  if (!slot->inputs.empty() && !slot->outputs.empty()) {
    const GraphPinId primaryIn = slot->inputs[0];
    const GraphPinId primaryOut = slot->outputs[0];
    for (const GraphLinkSlot& link : state->links) {
      if (!link.alive) {
        continue;
      }
      if (link.toPin == primaryIn && !healFrom) {
        healFrom = link.fromPin;
      } else if (link.fromPin == primaryOut) {
        healTargets.push_back(link.toPin);
      }
    }
  }

  const auto destroyPins = [&](const std::vector<GraphPinId>& pinList) {
    for (GraphPinId pinId : pinList) {
      removeLinksForPin(*state, pinId, true);
      if (GraphPinSlot* pin = graphPin(*state, pinId)) {
        pin->alive = false;
        pin->label.clear();
        pin->node = {};
        bumpGeneration(*pin);
        state->freePins.push_back(pinId.index);
      }
      if (state->hoveredPin == pinId) {
        state->hoveredPin = {};
      }
      if (state->wireStartPin == pinId) {
        state->draggingWire = false;
        state->wireStartPin = {};
      }
    }
  };

  destroyPins(slot->inputs);
  destroyPins(slot->outputs);
  slot->inputs.clear();
  slot->outputs.clear();
  slot->title.clear();
  slot->previewText.clear();
  slot->alive = false;
  bumpGeneration(*slot);
  state->freeNodes.push_back(nodeId.index);

  state->drawOrder.erase(
      std::remove(state->drawOrder.begin(), state->drawOrder.end(), nodeId),
      state->drawOrder.end());

  if (state->selectedNode == nodeId) {
    state->selectedNode = {};
  }
  if (state->hoveredNode == nodeId) {
    state->hoveredNode = {};
  }
  if (state->draggedNode == nodeId) {
    state->draggingNode = false;
    state->draggedNode = {};
  }

  if (healFrom && !healTargets.empty()) {
    for (GraphPinId dstPin : healTargets) {
      const GraphLinkId healed = addGraphLink(tree, graph, healFrom, dstPin);
      if (healed) {
        if (const GraphLinkSlot* link = graphLink(*state, healed)) {
          GraphEvent ev{};
          ev.type = GraphEventType::LinkCreated;
          ev.link = healed;
          ev.fromPin = link->fromPin;
          ev.toPin = link->toPin;
          pushEvent(*state, ev);
        }
      }
    }
  }

  tree.markPaintDirty(graph);
  return true;
}

void WidgetSystem::clearNodeGraph(Tree& tree, NodeHandle graph) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }

  state->nodes.clear();
  state->freeNodes.clear();
  state->pins.clear();
  state->freePins.clear();
  state->links.clear();
  state->freeLinks.clear();
  state->drawOrder.clear();
  state->selectedNode = {};
  state->hoveredNode = {};
  state->hoveredPin = {};
  state->selectedLink = {};
  state->hoveredLink = {};
  state->spliceTargetLink = {};
  state->lastClickLink = {};
  state->draggingNode = false;
  state->draggedNode = {};
  state->draggingWire = false;
  state->wireStartPin = {};
  state->panning = false;
  state->pendingEvents.clear();

  tree.markPaintDirty(graph);
}

GraphPinId WidgetSystem::addGraphPin(Tree& tree, NodeHandle graph,
                                     GraphNodeId nodeId,
                                     GraphPinDirection direction,
                                     std::string_view label, Color color,
                                     u32 typeMask, u64 userValue) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return {};
  }
  GraphNodeSlot* node = graphNode(*state, nodeId);
  if (!node) {
    return {};
  }

  u32 index = 0;
  if (!state->freePins.empty()) {
    index = state->freePins.back();
    state->freePins.pop_back();
  } else {
    index = static_cast<u32>(state->pins.size());
    state->pins.emplace_back();
  }

  GraphPinSlot& pin = state->pins[index];
  pin.label.assign(label);
  pin.direction = direction;
  pin.color = color;
  pin.typeMask = typeMask;
  pin.node = nodeId;
  pin.userValue = userValue;
  pin.alive = true;

  const GraphPinId id{index, pin.generation};
  if (direction == GraphPinDirection::Input) {
    node->inputs.push_back(id);
  } else {
    node->outputs.push_back(id);
  }

  tree.markPaintDirty(graph);
  return id;
}

GraphLinkId WidgetSystem::addGraphLink(Tree& tree, NodeHandle graph,
                                       GraphPinId fromPin, GraphPinId toPin) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return {};
  }

  GraphPinId resolvedFrom{};
  GraphPinId resolvedTo{};
  if (!graphCanConnect(*state, fromPin, toPin, resolvedFrom, resolvedTo)) {
    return {};
  }

  // Input pins accept a single incoming wire so putting a new link would thus replace any existing one
  removeLinksForPin(*state, resolvedTo, true);

  u32 index = 0;
  if (!state->freeLinks.empty()) {
    index = state->freeLinks.back();
    state->freeLinks.pop_back();
  } else {
    index = static_cast<u32>(state->links.size());
    state->links.emplace_back();
  }

  GraphLinkSlot& link = state->links[index];
  link.fromPin = resolvedFrom;
  link.toPin = resolvedTo;
  link.alive = true;

  tree.markPaintDirty(graph);
  return GraphLinkId{index, link.generation};
}

bool WidgetSystem::removeGraphLink(Tree& tree, NodeHandle graph,
                                   GraphLinkId linkId) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return false;
  }
  GraphLinkSlot* link = graphLink(*state, linkId);
  if (!link) {
    return false;
  }

  link->alive = false;
  link->fromPin = {};
  link->toPin = {};
  bumpGeneration(*link);
  state->freeLinks.push_back(linkId.index);

  if (state->selectedLink == linkId) {
    state->selectedLink = {};
  }
  if (state->hoveredLink == linkId) {
    state->hoveredLink = {};
  }

  tree.markPaintDirty(graph);
  return true;
}

void WidgetSystem::setGraphNodeTitle(Tree& tree, NodeHandle graph,
                                     GraphNodeId nodeId,
                                     std::string_view title) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId);
      node && node->title != title) {
    node->title.assign(title);
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::setGraphNodePosition(Tree& tree, NodeHandle graph,
                                        GraphNodeId nodeId, Vec2 position) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId)) {
    node->position = position;
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::setGraphNodeWidth(Tree& tree, NodeHandle graph,
                                     GraphNodeId nodeId, f32 width) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId)) {
    node->width = std::max(100.0f, width);
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::setGraphNodeDeletable(Tree& tree, NodeHandle graph,
                                         GraphNodeId nodeId, bool deletable) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId)) {
    node->deletable = deletable;
  }
}

void WidgetSystem::setGraphNodePreviewColor(Tree& tree, NodeHandle graph,
                                            GraphNodeId nodeId, Color color) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId)) {
    node->previewKind = GraphPreviewKind::ColorSwatch;
    node->previewColor = color;
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::setGraphNodePreviewTexture(Tree& tree, NodeHandle graph,
                                              GraphNodeId nodeId,
                                              TextureHandle texture) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId)) {
    node->previewKind = GraphPreviewKind::Texture;
    node->previewTexture = texture;
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::setGraphNodePreviewText(Tree& tree, NodeHandle graph,
                                           GraphNodeId nodeId,
                                           std::string_view text) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (GraphNodeSlot* node = graphNode(*state, nodeId)) {
    node->previewKind = GraphPreviewKind::ValueText;
    node->previewText.assign(text);
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::setGraphView(Tree& tree, NodeHandle graph, Vec2 pan,
                                f32 zoom) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  state->pan = pan;
  state->zoom = std::clamp(zoom, GraphMinZoom, GraphMaxZoom);
  tree.markPaintDirty(graph);
}

void WidgetSystem::setGraphSelectedNode(Tree& tree, NodeHandle graph,
                                        GraphNodeId nodeId) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  state->selectedNode = graphNode(*state, nodeId) ? nodeId : GraphNodeId{};
  if (state->selectedNode) {
    state->selectedLink = {};
    bringToFront(*state, state->selectedNode);
  }
  tree.markPaintDirty(graph);
}

bool WidgetSystem::pollGraphEvent(Tree& tree, NodeHandle graph,
                                  GraphEvent& out) noexcept {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state || state->pendingEvents.empty()) {
    return false;
  }
  out = state->pendingEvents.front();
  state->pendingEvents.erase(state->pendingEvents.begin());
  return true;
}

// <<< Interaction >>>

void WidgetSystem::updateNodeGraphHover(Tree& tree, NodeHandle graph,
                                        Vec2 mousePosition) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  const Rect content = contentRect(tree, graph, visualRect(tree, graph));
  const GraphPinId prevPin = state->hoveredPin;
  const GraphNodeId prevNode = state->hoveredNode;
  const GraphLinkId prevLink = state->hoveredLink;

  state->hoveredPin = hitTestGraphPin(*state, content, mousePosition);
  state->hoveredNode = state->hoveredPin
                           ? GraphNodeId{}
                           : hitTestGraphNode(*state, content, mousePosition);
  state->hoveredLink = (state->hoveredPin || state->hoveredNode)
                           ? GraphLinkId{}
                           : hitTestGraphLink(*state, content, mousePosition);

  if (prevPin != state->hoveredPin || prevNode != state->hoveredNode ||
      prevLink != state->hoveredLink) {
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::clearNodeGraphHover(Tree& tree, NodeHandle graph) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  if (state->hoveredPin || state->hoveredNode || state->hoveredLink) {
    state->hoveredPin = {};
    state->hoveredNode = {};
    state->hoveredLink = {};
    tree.markPaintDirty(graph);
  }
}

bool WidgetSystem::zoomNodeGraph(Tree& tree, NodeHandle graph, f32 wheelDelta,
                                 Vec2 mousePosition) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state || wheelDelta == 0.0f) {
    return false;
  }

  const Rect content = contentRect(tree, graph, visualRect(tree, graph));
  const Vec2 graphUnderMouse = screenToGraph(*state, content, mousePosition);
  const f32 factor = wheelDelta > 0.0f ? 1.12f : (1.0f / 1.12f);
  const f32 newZoom = std::clamp(state->zoom * factor, GraphMinZoom, GraphMaxZoom);

  if (std::fabs(newZoom - state->zoom) < 0.0001f) {
    return true;
  }

  state->zoom = newZoom;
  state->pan = Vec2{mousePosition.x - content.x - graphUnderMouse.x * newZoom,
                    mousePosition.y - content.y - graphUnderMouse.y * newZoom};
  tree.markPaintDirty(graph);
  return true;
}

void WidgetSystem::beginNodeGraphLeftPress(Tree& tree, NodeHandle graph,
                                           Vec2 mousePosition,
                                           const ModifierKeys& modifiers) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }

  const Rect content = contentRect(tree, graph, visualRect(tree, graph));

  // 1. Pin hit << Alt+Click disconnects otherwise start wire drag >>
  if (const GraphPinId hitPin = hitTestGraphPin(*state, content, mousePosition)) {
    if (modifiers.alt) {
      removeLinksForPin(*state, hitPin, true);
      tree.markPaintDirty(graph);
      return;
    }

    const GraphPinSlot* pin = graphPin(*state, hitPin);
    if (!pin) {
      return;
    }

    state->draggingWire = true;
    state->wireEndScreen = mousePosition;
    state->wireStartPin = hitPin;

    // If dragging from an already-connected input pin, unplug and re-route from its source output
    if (pin->direction == GraphPinDirection::Input) {
      for (usize i = 0; i < state->links.size(); ++i) {
        if (state->links[i].alive && state->links[i].toPin == hitPin) {
          const GraphPinId sourceOut = state->links[i].fromPin;
          removeLinksForPin(*state, hitPin, true);
          state->wireStartPin = sourceOut;
          break;
        }
      }
    }

    tree.markPaintDirty(graph);
    return;
  }

  // 2. Node hit << select + start dragging node >>
  if (const GraphNodeId hitNode = hitTestGraphNode(*state, content, mousePosition)) {
    if (modifiers.alt) {
      if (const GraphNodeSlot* n = graphNode(*state, hitNode); n && n->reroute) {
        (void)removeGraphNode(tree, graph, hitNode);
        return;
      }
    }

    const GraphNodeId prevSelected = state->selectedNode;
    state->selectedNode = hitNode;
    state->selectedLink = {};
    bringToFront(*state, hitNode);

    if (prevSelected != hitNode) {
      GraphEvent ev{};
      ev.type = GraphEventType::NodeSelected;
      ev.node = hitNode;
      pushEvent(*state, ev);
    }

    if (const GraphNodeSlot* node = graphNode(*state, hitNode)) {
      const Vec2 mouseGraph = screenToGraph(*state, content, mousePosition);
      state->draggingNode = true;
      state->draggedNode = hitNode;
      state->nodeDragStartPos = node->position;
      state->nodeDragGrabOffset =
          Vec2{mouseGraph.x - node->position.x, mouseGraph.y - node->position.y};
    }

    tree.markPaintDirty(graph);
    return;
  }

  // 3. Link hit (select wire, or double-click to insert a reroute dot)
  if (const GraphLinkId hitLink = hitTestGraphLink(*state, content, mousePosition)) {
    const u64 nowMs = nowMilliseconds();
    const f32 clickDx = mousePosition.x - state->lastClickScreenPos.x;
    const f32 clickDy = mousePosition.y - state->lastClickScreenPos.y;
    const bool isDoubleClick =
        (hitLink == state->lastClickLink) &&
        (nowMs >= state->lastClickMs && (nowMs - state->lastClickMs) <= 380u) &&
        (clickDx * clickDx + clickDy * clickDy <= 64.0f);

    if (isDoubleClick) {
      state->lastClickLink = {};
      state->lastClickMs = 0;

      if (const GraphLinkSlot* link = graphLink(*state, hitLink)) {
        const GraphPinId fromPin = link->fromPin;
        const GraphPinId toPin = link->toPin;
        const GraphPinSlot* src = graphPin(*state, fromPin);
        const Color dotColor = src ? src->color : Color::white();
        const u32 typeMask = src ? src->typeMask : 1u;

        // Remove original wire
        (void)removeGraphLink(tree, graph, hitLink);
        GraphEvent remEv{};
        remEv.type = GraphEventType::LinkRemoved;
        remEv.link = hitLink;
        remEv.fromPin = fromPin;
        remEv.toPin = toPin;
        pushEvent(*state, remEv);

        // Create reroute dot centered at click position
        const Vec2 clickGraph = screenToGraph(*state, content, mousePosition);
        const Vec2 dotPos{clickGraph.x - 10.0f, clickGraph.y - 10.0f};
        const GraphNodeId dot = addGraphNode(tree, graph, "", dotPos, dotColor, 0);
        if (GraphNodeSlot* dotSlot = graphNode(*state, dot)) {
          dotSlot->reroute = true;
          dotSlot->width = 20.0f;
        }
        const GraphPinId dotIn = addGraphPin(tree, graph, dot, GraphPinDirection::Input, "", dotColor, typeMask);
        const GraphPinId dotOut = addGraphPin(tree, graph, dot, GraphPinDirection::Output, "", dotColor, typeMask);

        const GraphLinkId l1 = addGraphLink(tree, graph, fromPin, dotIn);
        const GraphLinkId l2 = addGraphLink(tree, graph, dotOut, toPin);
        if (l1) {
          GraphEvent ev{};
          ev.type = GraphEventType::LinkCreated;
          ev.link = l1;
          ev.fromPin = fromPin;
          ev.toPin = dotIn;
          pushEvent(*state, ev);
        }
        if (l2) {
          GraphEvent ev{};
          ev.type = GraphEventType::LinkCreated;
          ev.link = l2;
          ev.fromPin = dotOut;
          ev.toPin = toPin;
          pushEvent(*state, ev);
        }

        // Select and immediately allow dragging the new dot
        state->selectedNode = dot;
        state->selectedLink = {};
        state->draggingNode = true;
        state->draggedNode = dot;
        state->nodeDragStartPos = dotPos;
        state->nodeDragGrabOffset = Vec2{10.0f, 10.0f};
        tree.markPaintDirty(graph);
        return;
      }
    }

    state->lastClickLink = hitLink;
    state->lastClickScreenPos = mousePosition;
    state->lastClickMs = nowMs;

    const GraphNodeId prevSelected = state->selectedNode;
    state->selectedLink = hitLink;
    state->selectedNode = {};
    if (prevSelected) {
      GraphEvent ev{};
      ev.type = GraphEventType::NodeSelected;
      ev.node = {};
      pushEvent(*state, ev);
    }
    tree.markPaintDirty(graph);
    return;
  }

  // 4. Empty canvas click << clear selection >>
  const bool hadSelection = static_cast<bool>(state->selectedNode) ||
                            static_cast<bool>(state->selectedLink);
  const bool hadNode = static_cast<bool>(state->selectedNode);
  state->selectedNode = {};
  state->selectedLink = {};
  if (hadNode) {
    GraphEvent ev{};
    ev.type = GraphEventType::NodeSelected;
    ev.node = {};
    pushEvent(*state, ev);
  }
  if (hadSelection) {
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::updateNodeGraphLeftDrag(Tree& tree, NodeHandle graph,
                                           Vec2 mousePosition) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }

  const Rect content = contentRect(tree, graph, visualRect(tree, graph));

  if (state->draggingWire) {
    state->wireEndScreen = mousePosition;
    state->hoveredPin = hitTestGraphPin(*state, content, mousePosition);
    tree.markPaintDirty(graph);
    return;
  }

  if (state->draggingNode) {
    if (GraphNodeSlot* node = graphNode(*state, state->draggedNode)) {
      const Vec2 mouseGraph = screenToGraph(*state, content, mousePosition);
      node->position = Vec2{mouseGraph.x - state->nodeDragGrabOffset.x,
                            mouseGraph.y - state->nodeDragGrabOffset.y};
      state->spliceTargetLink = findSpliceTargetLink(*state, content, state->draggedNode);
      tree.markPaintDirty(graph);
    }
  }
}

void WidgetSystem::endNodeGraphLeftPress(Tree& tree, NodeHandle graph,
                                         Vec2 mousePosition) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }

  const Rect content = contentRect(tree, graph, visualRect(tree, graph));

  if (state->draggingWire) {
    const GraphPinId startPin = state->wireStartPin;
    const GraphPinId targetPin = hitTestGraphPin(*state, content, mousePosition);
    state->draggingWire = false;
    state->wireStartPin = {};

    if (targetPin) {
      const GraphLinkId created = addGraphLink(tree, graph, startPin, targetPin);
      if (created) {
        if (const GraphLinkSlot* link = graphLink(*state, created)) {
          GraphEvent ev{};
          ev.type = GraphEventType::LinkCreated;
          ev.link = created;
          ev.fromPin = link->fromPin;
          ev.toPin = link->toPin;
          pushEvent(*state, ev);
        }
      }
    }
    tree.markPaintDirty(graph);
    return;
  }

  if (state->draggingNode) {
    const GraphNodeId movedId = state->draggedNode;
    state->draggingNode = false;

    const GraphLinkId spliceLink = state->spliceTargetLink;
    state->spliceTargetLink = {};
    if (spliceLink) {
      GraphPinId inPin{};
      GraphPinId outPin{};
      if (graphFindSplicePins(*state, movedId, spliceLink, inPin, outPin)) {
        if (const GraphLinkSlot* link = graphLink(*state, spliceLink)) {
          const GraphPinId fromPin = link->fromPin;
          const GraphPinId toPin = link->toPin;
          (void)removeGraphLink(tree, graph, spliceLink);

          GraphEvent remEv{};
          remEv.type = GraphEventType::LinkRemoved;
          remEv.link = spliceLink;
          remEv.fromPin = fromPin;
          remEv.toPin = toPin;
          pushEvent(*state, remEv);

          const GraphLinkId l1 = addGraphLink(tree, graph, fromPin, inPin);
          const GraphLinkId l2 = addGraphLink(tree, graph, outPin, toPin);
          if (l1) {
            GraphEvent ev{};
            ev.type = GraphEventType::LinkCreated;
            ev.link = l1;
            ev.fromPin = fromPin;
            ev.toPin = inPin;
            pushEvent(*state, ev);
          }
          if (l2) {
            GraphEvent ev{};
            ev.type = GraphEventType::LinkCreated;
            ev.link = l2;
            ev.fromPin = outPin;
            ev.toPin = toPin;
            pushEvent(*state, ev);
          }
        }
      }
    }

    state->draggedNode = {};
    if (const GraphNodeSlot* node = graphNode(*state, movedId)) {
      if (std::fabs(node->position.x - state->nodeDragStartPos.x) > 0.01f ||
          std::fabs(node->position.y - state->nodeDragStartPos.y) > 0.01f) {
        GraphEvent ev{};
        ev.type = GraphEventType::NodeMoved;
        ev.node = movedId;
        ev.position = node->position;
        pushEvent(*state, ev);
      }
    }
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::updateNodeGraphPan(Tree& tree, NodeHandle graph,
                                      const InputState& input, bool isHovered) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }

  const Rect content = contentRect(tree, graph, visualRect(tree, graph));

  // Begin pan on MMB or RMB press while hovered
  if (!state->panning && isHovered) {
    if (input.mouse.pressed(MouseButton::Middle) ||
        input.mouse.pressed(MouseButton::Right)) {
      state->panning = true;
      state->panRightButton = input.mouse.pressed(MouseButton::Right);
      state->panMoved = false;
      state->panGrabMouse = input.mouse.position;
      state->panStartOffset = state->pan;
    }
  }

  if (!state->panning) {
    return;
  }

  const MouseButton btn =
      state->panRightButton ? MouseButton::Right : MouseButton::Middle;
  const Vec2 delta{input.mouse.position.x - state->panGrabMouse.x,
                   input.mouse.position.y - state->panGrabMouse.y};

  if (std::fabs(delta.x) > GraphPanClickThreshold ||
      std::fabs(delta.y) > GraphPanClickThreshold) {
    state->panMoved = true;
  }

  if (input.mouse.isDown(btn)) {
    if (state->panMoved) {
      state->pan = Vec2{state->panStartOffset.x + delta.x,
                        state->panStartOffset.y + delta.y};
      tree.markPaintDirty(graph);
    }
  } else {
    const bool wasRightClick = state->panRightButton && !state->panMoved;
    state->panning = false;
    state->panMoved = false;
    state->panRightButton = false;

    if (wasRightClick && content.contains(input.mouse.position)) {
      GraphEvent ev{};
      ev.type = GraphEventType::ContextMenuRequested;
      ev.node = hitTestGraphNode(*state, content, input.mouse.position);
      ev.position = screenToGraph(*state, content, input.mouse.position);
      ev.screenPosition = input.mouse.position;
      pushEvent(*state, ev);
    }
  }
}

void WidgetSystem::cancelNodeGraphInteraction(Tree& tree, NodeHandle graph) {
  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }
  const bool changed = state->draggingNode || state->draggingWire || state->panning;
  state->draggingNode = false;
  state->draggedNode = {};
  state->draggingWire = false;
  state->wireStartPin = {};
  state->panning = false;
  state->panMoved = false;
  state->spliceTargetLink = {};
  if (changed) {
    tree.markPaintDirty(graph);
  }
}

void WidgetSystem::handleNodeGraphKeyEvent(Tree& tree, NodeHandle graph,
                                           const InputEvent& event) {
  if (event.type != InputEventType::Key || event.action != KeyAction::Press) {
    return;
  }
  if (event.key != Key::Delete && event.key != Key::Backspace) {
    return;
  }

  NodeGraphState* state = tree.nodeGraphState(graph);
  if (!state) {
    return;
  }

  if (state->selectedLink) {
    if (const GraphLinkSlot* link = graphLink(*state, state->selectedLink)) {
      GraphEvent ev{};
      ev.type = GraphEventType::LinkRemoved;
      ev.link = state->selectedLink;
      ev.fromPin = link->fromPin;
      ev.toPin = link->toPin;
      (void)removeGraphLink(tree, graph, state->selectedLink);
      pushEvent(*state, ev);
    }
    return;
  }

  if (state->selectedNode) {
    if (const GraphNodeSlot* node = graphNode(*state, state->selectedNode);
        node && node->deletable) {
      if (node->reroute) {
        (void)removeGraphNode(tree, graph, state->selectedNode);
      } else {
        GraphEvent ev{};
        ev.type = GraphEventType::NodeDeleteRequested;
        ev.node = state->selectedNode;
        pushEvent(*state, ev);
      }
    }
  }
}

} // namespace octogui