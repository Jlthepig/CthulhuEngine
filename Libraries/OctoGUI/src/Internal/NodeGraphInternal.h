#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "OctoGui/Tree.h"

namespace octogui::detail {

inline constexpr f32 GraphHeaderHeight = 26.0f;
inline constexpr f32 GraphPinRowHeight = 22.0f;
inline constexpr f32 GraphPinRadius = 5.0f;
inline constexpr f32 GraphPinHitRadius = 10.0f;
inline constexpr f32 GraphNodePadding = 8.0f;
inline constexpr f32 GraphNodeCornerRadius = 6.0f;
inline constexpr f32 GraphPreviewBoxHeight = 64.0f;
inline constexpr f32 GraphPreviewTextHeight = 22.0f;
inline constexpr f32 GraphMinorGridStep = 24.0f;
inline constexpr i32 GraphMajorGridStep = 5;
inline constexpr f32 GraphMinZoom = 0.35f;
inline constexpr f32 GraphMaxZoom = 1.75f;
inline constexpr f32 GraphPanClickThreshold = 5.0f;
inline constexpr f32 GraphLinkHitThreshold = 7.0f;

[[nodiscard]]
inline GraphNodeSlot* graphNode(NodeGraphState& state, GraphNodeId id) noexcept {
  if (!id || id.index >= state.nodes.size()) {
    return nullptr;
  }
  GraphNodeSlot& slot = state.nodes[id.index];
  if (!slot.alive || slot.generation != id.generation) {
    return nullptr;
  }
  return &slot;
}

[[nodiscard]]
inline const GraphNodeSlot* graphNode(const NodeGraphState& state,
                                      GraphNodeId id) noexcept {
  if (!id || id.index >= state.nodes.size()) {
    return nullptr;
  }
  const GraphNodeSlot& slot = state.nodes[id.index];
  if (!slot.alive || slot.generation != id.generation) {
    return nullptr;
  }
  return &slot;
}

[[nodiscard]]
inline GraphPinSlot* graphPin(NodeGraphState& state, GraphPinId id) noexcept {
  if (!id || id.index >= state.pins.size()) {
    return nullptr;
  }
  GraphPinSlot& slot = state.pins[id.index];
  if (!slot.alive || slot.generation != id.generation) {
    return nullptr;
  }
  return &slot;
}

[[nodiscard]]
inline const GraphPinSlot* graphPin(const NodeGraphState& state,
                                    GraphPinId id) noexcept {
  if (!id || id.index >= state.pins.size()) {
    return nullptr;
  }
  const GraphPinSlot& slot = state.pins[id.index];
  if (!slot.alive || slot.generation != id.generation) {
    return nullptr;
  }
  return &slot;
}

[[nodiscard]]
inline GraphLinkSlot* graphLink(NodeGraphState& state, GraphLinkId id) noexcept {
  if (!id || id.index >= state.links.size()) {
    return nullptr;
  }
  GraphLinkSlot& slot = state.links[id.index];
  if (!slot.alive || slot.generation != id.generation) {
    return nullptr;
  }
  return &slot;
}

[[nodiscard]]
inline const GraphLinkSlot* graphLink(const NodeGraphState& state,
                                      GraphLinkId id) noexcept {
  if (!id || id.index >= state.links.size()) {
    return nullptr;
  }
  const GraphLinkSlot& slot = state.links[id.index];
  if (!slot.alive || slot.generation != id.generation) {
    return nullptr;
  }
  return &slot;
}

[[nodiscard]]
inline Vec2 graphToScreen(const NodeGraphState& state, Rect content,
                          Vec2 graphPos) noexcept {
  return Vec2{content.x + state.pan.x + graphPos.x * state.zoom,
              content.y + state.pan.y + graphPos.y * state.zoom};
}

[[nodiscard]]
inline Vec2 screenToGraph(const NodeGraphState& state, Rect content,
                          Vec2 screenPos) noexcept {
  const f32 z = state.zoom > 0.001f ? state.zoom : 1.0f;
  return Vec2{(screenPos.x - content.x - state.pan.x) / z,
              (screenPos.y - content.y - state.pan.y) / z};
}

[[nodiscard]]
inline f32 graphNodePreviewHeight(const GraphNodeSlot& node) noexcept {
  switch (node.previewKind) {
  case GraphPreviewKind::ColorSwatch:
  case GraphPreviewKind::Texture:
    return GraphPreviewBoxHeight + 8.0f;
  case GraphPreviewKind::ValueText:
    return GraphPreviewTextHeight + 8.0f;
  case GraphPreviewKind::None:
    return 0.0f;
  }
  return 0.0f;
}

[[nodiscard]]
inline Vec2 graphNodeSizeGraph(const GraphNodeSlot& node) noexcept {
  if (node.reroute) {
    return Vec2{20.0f, 20.0f};
  }
  const usize rowCount = std::max(node.inputs.size(), node.outputs.size());
  const f32 pinsHeight =
      static_cast<f32>(rowCount) * GraphPinRowHeight + (rowCount > 0 ? 6.0f : 0.0f);
  const f32 previewHeight = graphNodePreviewHeight(node);
  const f32 height =
      GraphHeaderHeight + 6.0f + pinsHeight + previewHeight + GraphNodePadding;
  return Vec2{node.width > 80.0f ? node.width : 160.0f, height};
}

[[nodiscard]]
inline Rect graphNodeRectScreen(const NodeGraphState& state, Rect content,
                                const GraphNodeSlot& node) noexcept {
  const Vec2 topLeft = graphToScreen(state, content, node.position);
  const Vec2 size = graphNodeSizeGraph(node);
  return Rect{topLeft.x, topLeft.y, size.x * state.zoom, size.y * state.zoom};
}

[[nodiscard]]
inline Vec2 graphPinCenterScreen(const NodeGraphState& state, Rect content,
                                 const GraphNodeSlot& node,
                                 GraphPinDirection dir,
                                 usize rowIndex) noexcept {
  if (node.reroute) {
    return graphToScreen(state, content,
                         Vec2{node.position.x + 10.0f, node.position.y + 10.0f});
  }
  const Vec2 size = graphNodeSizeGraph(node);
  const f32 gx = node.position.x +
                 (dir == GraphPinDirection::Input ? 10.0f : (size.x - 10.0f));
  const f32 gy = node.position.y + GraphHeaderHeight + 6.0f +
                 (static_cast<f32>(rowIndex) + 0.5f) * GraphPinRowHeight;
  return graphToScreen(state, content, Vec2{gx, gy});
}

[[nodiscard]]
inline bool graphPinPosition(const NodeGraphState& state, Rect content,
                             GraphPinId pinId, Vec2& outCenter) noexcept {
  const GraphPinSlot* pin = graphPin(state, pinId);
  if (!pin) {
    return false;
  }
  const GraphNodeSlot* node = graphNode(state, pin->node);
  if (!node) {
    return false;
  }

  const auto& list =
      pin->direction == GraphPinDirection::Input ? node->inputs : node->outputs;
  for (usize i = 0; i < list.size(); ++i) {
    if (list[i] == pinId) {
      outCenter = graphPinCenterScreen(state, content, *node, pin->direction, i);
      return true;
    }
  }
  return false;
}

[[nodiscard]]
inline bool graphPinIsConnected(const NodeGraphState& state,
                                GraphPinId pinId) noexcept {
  for (const GraphLinkSlot& link : state.links) {
    if (link.alive && (link.fromPin == pinId || link.toPin == pinId)) {
      return true;
    }
  }
  return false;
}

[[nodiscard]]
inline bool graphWouldCreateCycle(const NodeGraphState& state,
                                  GraphNodeId fromNode,
                                  GraphNodeId toNode) noexcept {
  if (fromNode == toNode) {
    return true;
  }

  std::vector<GraphNodeId> stack;
  std::vector<u32> visited;
  stack.push_back(toNode);
  visited.push_back(toNode.index);

  while (!stack.empty()) {
    const GraphNodeId current = stack.back();
    stack.pop_back();

    for (const GraphLinkSlot& link : state.links) {
      if (!link.alive) {
        continue;
      }
      const GraphPinSlot* srcPin = graphPin(state, link.fromPin);
      const GraphPinSlot* dstPin = graphPin(state, link.toPin);
      if (!srcPin || !dstPin || srcPin->node != current) {
        continue;
      }
      if (dstPin->node == fromNode) {
        return true;
      }
      if (std::find(visited.begin(), visited.end(), dstPin->node.index) ==
          visited.end()) {
        visited.push_back(dstPin->node.index);
        stack.push_back(dstPin->node);
      }
    }
  }

  return false;
}

[[nodiscard]]
inline bool graphCanConnect(const NodeGraphState& state, GraphPinId pinA,
                            GraphPinId pinB, GraphPinId& outFrom,
                            GraphPinId& outTo) noexcept {
  const GraphPinSlot* a = graphPin(state, pinA);
  const GraphPinSlot* b = graphPin(state, pinB);
  if (!a || !b || a->direction == b->direction || a->node == b->node) {
    return false;
  }

  const GraphPinSlot* from = a->direction == GraphPinDirection::Output ? a : b;
  const GraphPinSlot* to = a->direction == GraphPinDirection::Input ? a : b;
  outFrom = a->direction == GraphPinDirection::Output ? pinA : pinB;
  outTo = a->direction == GraphPinDirection::Input ? pinA : pinB;

  if ((from->typeMask & to->typeMask) == 0u) {
    return false;
  }

  for (const GraphLinkSlot& link : state.links) {
    if (link.alive && link.fromPin == outFrom && link.toPin == outTo) {
      return false;
    }
  }

  return !graphWouldCreateCycle(state, from->node, to->node);
}

inline void graphBezierPoints(Vec2 start, Vec2 end, f32 zoom, Vec2& cp1,
                              Vec2& cp2) noexcept {
  const f32 dx = std::fabs(end.x - start.x);
  const f32 tangent = std::max(45.0f * zoom, dx * 0.45f);
  cp1 = Vec2{start.x + tangent, start.y};
  cp2 = Vec2{end.x - tangent, end.y};
}

[[nodiscard]]
inline Vec2 evalCubicBezier(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3,
                            f32 t) noexcept {
  const f32 u = 1.0f - t;
  const f32 tt = t * t;
  const f32 uu = u * u;
  const f32 uuu = uu * u;
  const f32 ttt = tt * t;
  return Vec2{
      uuu * p0.x + 3.0f * uu * t * p1.x + 3.0f * u * tt * p2.x + ttt * p3.x,
      uuu * p0.y + 3.0f * uu * t * p1.y + 3.0f * u * tt * p2.y + ttt * p3.y};
}

[[nodiscard]]
inline f32 distanceToSegmentSq(Vec2 p, Vec2 a, Vec2 b) noexcept {
  const f32 vx = b.x - a.x;
  const f32 vy = b.y - a.y;
  const f32 lenSq = vx * vx + vy * vy;
  if (lenSq <= 0.0001f) {
    const f32 dx = p.x - a.x;
    const f32 dy = p.y - a.y;
    return dx * dx + dy * dy;
  }
  const f32 t =
      std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy) / lenSq, 0.0f, 1.0f);
  const f32 px = a.x + vx * t;
  const f32 py = a.y + vy * t;
  const f32 dx = p.x - px;
  const f32 dy = p.y - py;
  return dx * dx + dy * dy;
}

[[nodiscard]]
inline GraphPinId hitTestGraphPin(const NodeGraphState& state, Rect content,
                                  Vec2 mousePos) noexcept {
  const f32 hitR = std::max(7.0f, GraphPinHitRadius * state.zoom);
  const f32 hitRSq = hitR * hitR;

  for (auto it = state.drawOrder.rbegin(); it != state.drawOrder.rend(); ++it) {
    const GraphNodeSlot* node = graphNode(state, *it);
    if (!node) {
      continue;
    }
    if (node->reroute && !state.draggingWire) {
      continue;
    }

    for (usize i = 0; i < node->inputs.size(); ++i) {
      const Vec2 c =
          graphPinCenterScreen(state, content, *node, GraphPinDirection::Input, i);
      const f32 dx = mousePos.x - c.x;
      const f32 dy = mousePos.y - c.y;
      if (dx * dx + dy * dy <= hitRSq) {
        return node->inputs[i];
      }
    }

    for (usize i = 0; i < node->outputs.size(); ++i) {
      const Vec2 c = graphPinCenterScreen(state, content, *node,
                                          GraphPinDirection::Output, i);
      const f32 dx = mousePos.x - c.x;
      const f32 dy = mousePos.y - c.y;
      if (dx * dx + dy * dy <= hitRSq) {
        return node->outputs[i];
      }
    }
  }

  return {};
}

[[nodiscard]]
inline GraphNodeId hitTestGraphNode(const NodeGraphState& state, Rect content,
                                    Vec2 mousePos) noexcept {
  for (auto it = state.drawOrder.rbegin(); it != state.drawOrder.rend(); ++it) {
    const GraphNodeSlot* node = graphNode(state, *it);
    if (!node) {
      continue;
    }
    if (graphNodeRectScreen(state, content, *node).contains(mousePos)) {
      return *it;
    }
  }
  return {};
}

[[nodiscard]]
inline GraphLinkId hitTestGraphLink(const NodeGraphState& state, Rect content,
                                    Vec2 mousePos) noexcept {
  const f32 threshSq = GraphLinkHitThreshold * GraphLinkHitThreshold;
  constexpr u32 Steps = 20;

  for (usize i = 0; i < state.links.size(); ++i) {
    const GraphLinkSlot& link = state.links[i];
    if (!link.alive) {
      continue;
    }
    Vec2 p0{}, p3{};
    if (!graphPinPosition(state, content, link.fromPin, p0) ||
        !graphPinPosition(state, content, link.toPin, p3)) {
      continue;
    }
    Vec2 p1{}, p2{};
    graphBezierPoints(p0, p3, state.zoom, p1, p2);

    Vec2 prev = p0;
    for (u32 s = 1; s <= Steps; ++s) {
      const f32 t = static_cast<f32>(s) / static_cast<f32>(Steps);
      const Vec2 cur = evalCubicBezier(p0, p1, p2, p3, t);
      if (distanceToSegmentSq(mousePos, prev, cur) <= threshSq) {
        return GraphLinkId{static_cast<u32>(i), link.generation};
      }
      prev = cur;
    }
  }
  return {};
}

[[nodiscard]]
inline bool graphNodeHasAnyLinks(const NodeGraphState& state,
                                 GraphNodeId nodeId) noexcept {
  const GraphNodeSlot* node = graphNode(state, nodeId);
  if (!node) {
    return false;
  }
  for (GraphPinId p : node->inputs) {
    if (graphPinIsConnected(state, p)) {
      return true;
    }
  }
  for (GraphPinId p : node->outputs) {
    if (graphPinIsConnected(state, p)) {
      return true;
    }
  }
  return false;
}

[[nodiscard]]
inline bool graphFindSplicePins(const NodeGraphState& state, GraphNodeId nodeId,
                                GraphLinkId linkId, GraphPinId& outInPin,
                                GraphPinId& outOutPin) noexcept {
  const GraphNodeSlot* node = graphNode(state, nodeId);
  const GraphLinkSlot* link = graphLink(state, linkId);
  if (!node || !link || node->reroute || node->inputs.empty() ||
      node->outputs.empty() || graphNodeHasAnyLinks(state, nodeId)) {
    return false;
  }

  const GraphPinSlot* srcPin = graphPin(state, link->fromPin);
  const GraphPinSlot* dstPin = graphPin(state, link->toPin);
  if (!srcPin || !dstPin || srcPin->node == nodeId || dstPin->node == nodeId) {
    return false;
  }

  GraphPinId matchedIn{};
  for (GraphPinId inId : node->inputs) {
    if (const GraphPinSlot* p = graphPin(state, inId);
        p && (p->typeMask & srcPin->typeMask) != 0u) {
      matchedIn = inId;
      break;
    }
  }
  if (!matchedIn) {
    return false;
  }

  GraphPinId matchedOut{};
  for (GraphPinId outId : node->outputs) {
    if (const GraphPinSlot* p = graphPin(state, outId);
        p && (p->typeMask & dstPin->typeMask) != 0u) {
      matchedOut = outId;
      break;
    }
  }
  if (!matchedOut) {
    return false;
  }

  outInPin = matchedIn;
  outOutPin = matchedOut;
  return true;
}

[[nodiscard]]
inline GraphLinkId findSpliceTargetLink(const NodeGraphState& state,
                                        Rect content,
                                        GraphNodeId draggedNode) noexcept {
  const GraphNodeSlot* node = graphNode(state, draggedNode);
  if (!node || node->reroute || graphNodeHasAnyLinks(state, draggedNode)) {
    return {};
  }

  const Rect card = graphNodeRectScreen(state, content, *node);
  constexpr u32 Steps = 20;

  for (usize i = 0; i < state.links.size(); ++i) {
    const GraphLinkSlot& link = state.links[i];
    if (!link.alive) {
      continue;
    }
    const GraphLinkId linkId{static_cast<u32>(i), link.generation};
    GraphPinId tmpIn{}, tmpOut{};
    if (!graphFindSplicePins(state, draggedNode, linkId, tmpIn, tmpOut)) {
      continue;
    }
    Vec2 p0{}, p3{};
    if (!graphPinPosition(state, content, link.fromPin, p0) ||
        !graphPinPosition(state, content, link.toPin, p3)) {
      continue;
    }
    Vec2 p1{}, p2{};
    graphBezierPoints(p0, p3, state.zoom, p1, p2);
    for (u32 s = 1; s < Steps; ++s) {
      const f32 t = static_cast<f32>(s) / static_cast<f32>(Steps);
      if (card.contains(evalCubicBezier(p0, p1, p2, p3, t))) {
        return linkId;
      }
    }
  }

  return {};
}

} // namespace octogui::detail