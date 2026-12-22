#include <cmath>
#include <cstdio>

#include "Internal/LayoutGeometry.h"
#include "Internal/NodeGraphInternal.h"
#include "Internal/PaintHelpers.h"
#include "Systems/PaintSystem.h"

namespace octogui {
namespace {

using namespace detail;

Color darken(Color c, f32 factor) noexcept {
  return Color{c.r * factor, c.g * factor, c.b * factor, c.a};
}

Color brighten(Color c, f32 add) noexcept {
  return Color{std::min(1.0f, c.r + add), std::min(1.0f, c.g + add),
               std::min(1.0f, c.b + add), c.a};
}

void paintGrid(DrawList& drawList, const NodeGraphState& state, Rect content,
               bool darkCanvas) {
  const Color bg = darkCanvas ? Color::fromRGBA8(22, 23, 27)
                              : Color::fromRGBA8(236, 238, 242);
  drawList.addRectFilled(content, bg);

  const f32 minorStep = GraphMinorGridStep * state.zoom;
  if (minorStep < 4.0f) {
    return;
  }

  const Color minorColor = darkCanvas ? Color::fromRGBA8(32, 34, 40)
                                      : Color::fromRGBA8(222, 225, 231);
  const Color majorColor = darkCanvas ? Color::fromRGBA8(14, 15, 18)
                                      : Color::fromRGBA8(198, 203, 212);

  const f32 originX = content.x + state.pan.x;
  const f32 originY = content.y + state.pan.y;

  const i32 startCol =
      static_cast<i32>(std::floor((content.x - originX) / minorStep));
  const i32 endCol =
      static_cast<i32>(std::ceil((content.maxX() - originX) / minorStep));
  for (i32 col = startCol; col <= endCol; ++col) {
    const f32 x = originX + static_cast<f32>(col) * minorStep;
    const bool major = (col % GraphMajorGridStep) == 0;
    drawList.addLine(Vec2{x, content.y}, Vec2{x, content.maxY()},
                     major ? majorColor : minorColor, major ? 1.5f : 1.0f);
  }

  const i32 startRow =
      static_cast<i32>(std::floor((content.y - originY) / minorStep));
  const i32 endRow =
      static_cast<i32>(std::ceil((content.maxY() - originY) / minorStep));
  for (i32 row = startRow; row <= endRow; ++row) {
    const f32 y = originY + static_cast<f32>(row) * minorStep;
    const bool major = (row % GraphMajorGridStep) == 0;
    drawList.addLine(Vec2{content.x, y}, Vec2{content.maxX(), y},
                     major ? majorColor : minorColor, major ? 1.5f : 1.0f);
  }
}

void paintWire(DrawList& drawList, Vec2 p0, Vec2 p3, f32 zoom, Color color,
               f32 thickness) {
  Vec2 p1{}, p2{};
  graphBezierPoints(p0, p3, zoom, p1, p2);

  // Soft dark backing stroke for contrast over grid lines
  drawList.addCubicBezier(Vec2{p0.x, p0.y + 1.5f}, Vec2{p1.x, p1.y + 1.5f},
                          Vec2{p2.x, p2.y + 1.5f}, Vec2{p3.x, p3.y + 1.5f},
                          Color::fromRGBA8(0, 0, 0, 110), thickness + 2.0f, 24);
  drawList.addCubicBezier(p0, p1, p2, p3, color, thickness, 24);
}

void paintPinCircle(DrawList& drawList, Vec2 center, f32 radius, Color color,
                    bool connected, bool hovered) {
  const f32 r = hovered ? (radius + 1.5f) : radius;
  const Rect box{center.x - r, center.y - r, r * 2.0f, r * 2.0f};
  if (connected) {
    drawList.addRoundedRectFilled(box, hovered ? brighten(color, 0.2f) : color, r);
  } else {
    drawList.addRoundedRectFilled(box, Color::fromRGBA8(18, 19, 23), r);
    drawList.addRoundedRectOutline(box, hovered ? brighten(color, 0.25f) : color,
                                   r, std::max(1.5f, r * 0.35f));
  }
}

} // namespace

void PaintSystem::paintNodeGraph(Tree& tree, DrawList& drawList, Font* font,
                                 NodeHandle node, Rect rect) {
  const NodeGraphState* state = tree.nodeGraphState(node);
  if (!state) {
    return;
  }

  const Rect content = contentRect(tree, node, rect);
  if (content.isEmpty()) {
    return;
  }

  const VisualStyle* style = tree.visualStyle(node);
  const Color bgRef = style ? stateStyle(*style, StyleState::Normal).background : Color::fromRGBA8(28, 30, 35);
  const bool darkCanvas = (bgRef.r + bgRef.g + bgRef.b) < 1.5f;
  const Color accent =
      (style && !style->focusRing.color.isTransparent())
          ? style->focusRing.color
          : Color::fromRGBA8(88, 166, 255);

  drawList.pushClip(content);

  // 1. Background & Unreal-style minor/major grid
  paintGrid(drawList, *state, content, darkCanvas);

  // 2. Existing wires
  for (usize i = 0; i < state->links.size(); ++i) {
    const GraphLinkSlot& link = state->links[i];
    if (!link.alive) {
      continue;
    }
    Vec2 p0{}, p3{};
    if (!graphPinPosition(*state, content, link.fromPin, p0) ||
        !graphPinPosition(*state, content, link.toPin, p3)) {
      continue;
    }
    const GraphLinkId linkId{static_cast<u32>(i), link.generation};
    const GraphPinSlot* fromPin = graphPin(*state, link.fromPin);
    Color wireColor = fromPin ? fromPin->color : Color::white();
    const bool selected = state->selectedLink == linkId;
    const bool hovered = state->hoveredLink == linkId;
    const bool spliceTarget = state->spliceTargetLink == linkId;
    if (spliceTarget) {
      wireColor = Color::fromRGBA8(255, 224, 112);
    } else if (selected) {
      wireColor = brighten(accent, 0.15f);
    } else if (hovered) {
      wireColor = brighten(wireColor, 0.22f);
    }
    const f32 thickness =
        std::max(1.5f, (spliceTarget ? 4.0f : (selected || hovered ? 3.2f : 2.2f)) * state->zoom);
    paintWire(drawList, p0, p3, state->zoom, wireColor, thickness);
  }

  // 3. Live wire drag preview
  if (state->draggingWire) {
    Vec2 startPos{};
    if (graphPinPosition(*state, content, state->wireStartPin, startPos)) {
      const GraphPinSlot* startPin = graphPin(*state, state->wireStartPin);
      Color wireColor = startPin ? startPin->color : Color::white();
      Vec2 endPos = state->wireEndScreen;

      if (state->hoveredPin) {
        GraphPinId tmpFrom{}, tmpTo{};
        if (graphCanConnect(*state, state->wireStartPin, state->hoveredPin,
                            tmpFrom, tmpTo)) {
          (void)graphPinPosition(*state, content, state->hoveredPin, endPos);
          wireColor = brighten(wireColor, 0.25f);
        } else {
          wireColor = Color::fromRGBA8(230, 82, 82);
        }
      }

      const bool startIsInput =
          startPin && startPin->direction == GraphPinDirection::Input;
      paintWire(drawList, startIsInput ? endPos : startPos,
                startIsInput ? startPos : endPos, state->zoom, wireColor,
                std::max(1.8f, 2.5f * state->zoom));
    }
  }

  // 4. Nodes << in z / drawOrder >>
  const bool canPaintText = font && font->isLoaded();
  const f32 textScale = state->zoom;
  const f32 textHeight = canPaintText ? fontTextHeight(font->metrics()) * textScale : 0.0f;
  const Color nodeBg = darkCanvas ? Color::fromRGBA8(34, 36, 42, 242)
                                  : Color::fromRGBA8(248, 249, 252, 245);
  const Color nodeBorder = darkCanvas ? Color::fromRGBA8(14, 15, 18)
                                      : Color::fromRGBA8(170, 176, 186);
  const Color labelColor = darkCanvas ? Color::fromRGBA8(232, 235, 240)
                                      : Color::fromRGBA8(28, 32, 38);

  for (GraphNodeId nodeId : state->drawOrder) {
    const GraphNodeSlot* slot = graphNode(*state, nodeId);
    if (!slot) {
      continue;
    }

    const Rect card = graphNodeRectScreen(*state, content, *slot);
    if (card.maxX() < content.x || card.x > content.maxX() ||
        card.maxY() < content.y || card.y > content.maxY()) {
      continue;
    }

    if (slot->reroute) {
      const Vec2 center{card.x + card.w * 0.5f, card.y + card.h * 0.5f};
      const f32 dotR = std::max(4.0f, 7.5f * state->zoom);
      const Rect dotBox{center.x - dotR, center.y - dotR, dotR * 2.0f, dotR * 2.0f};
      const bool selected = state->selectedNode == nodeId;
      const bool hovered = state->hoveredNode == nodeId;
      drawList.addRoundedRectFilled(
          Rect{dotBox.x - 1.5f, dotBox.y - 1.5f, dotBox.w + 3.0f, dotBox.h + 3.0f},
          Color::fromRGBA8(14, 15, 18, 220), dotR + 1.5f);
      drawList.addRoundedRectFilled(
          dotBox, hovered ? brighten(slot->headerColor, 0.2f) : slot->headerColor, dotR);
      if (selected) {
        drawList.addRoundedRectOutline(
            Rect{dotBox.x - 2.0f, dotBox.y - 2.0f, dotBox.w + 4.0f, dotBox.h + 4.0f},
            accent, dotR + 2.0f, 2.0f);
      }
      continue;
    }

    const f32 radius = GraphNodeCornerRadius * state->zoom;
    const bool selected = state->selectedNode == nodeId;
    const bool hovered = state->hoveredNode == nodeId;

    drawList.addBoxShadow(card, Color::fromRGBA8(0, 0, 0, 110), radius,
                          Vec2{0.0f, 3.0f * state->zoom}, 8.0f * state->zoom,
                          0.0f);
    drawList.addRoundedRectFilled(card, nodeBg, radius);

    // Header gradient bar
    const Rect header{card.x, card.y, card.w, GraphHeaderHeight * state->zoom};
    LinearGradient headerGrad{};
    headerGrad.enabled = true;
    headerGrad.start = brighten(slot->headerColor, 0.08f);
    headerGrad.end = darken(slot->headerColor, 0.72f);
    headerGrad.direction = Vec2{0.0f, 1.0f};
    drawList.addGradientRoundedRect(header, headerGrad, radius);
    // Square off bottom corners of header bar
    if (header.h > radius) {
      drawList.addRectFilled(
          Rect{header.x, header.maxY() - radius, header.w, radius},
          headerGrad.end);
    }

    // Header title
    if (canPaintText && !slot->title.empty()) {
      const f32 padX = 8.0f * state->zoom;
      const Rect titleClip{header.x + padX, header.y,
                           std::max(0.0f, header.w - padX * 2.0f), header.h};
      const f32 titleY = header.y + (header.h - textHeight) * 0.5f;
      font->drawTextClippedScaled(drawList, slot->title,
                                  Vec2{titleClip.x, titleY},
                                  Color::fromRGBA8(245, 247, 250), titleClip,
                                  textScale);
    }

    // Compact preview area << below pins >>
    const usize rowCount = std::max(slot->inputs.size(), slot->outputs.size());
    const f32 pinsBottomY =
        header.maxY() +
        (6.0f + static_cast<f32>(rowCount) * GraphPinRowHeight +
         (rowCount > 0 ? 4.0f : 0.0f)) *
            state->zoom;

    if (slot->previewKind == GraphPreviewKind::ColorSwatch ||
        slot->previewKind == GraphPreviewKind::Texture) {
      const f32 pad = GraphNodePadding * state->zoom;
      const f32 boxH = GraphPreviewBoxHeight * state->zoom;
      const Rect previewRect{card.x + pad, pinsBottomY,
                             std::max(0.0f, card.w - pad * 2.0f), boxH};
      if (slot->previewKind == GraphPreviewKind::ColorSwatch) {
        drawList.addRoundedRectFilled(previewRect, slot->previewColor,
                                      3.0f * state->zoom);
      } else if (slot->previewTexture.isValid()) {
        drawList.addImage(slot->previewTexture, previewRect);
      } else {
        drawList.addRoundedRectFilled(previewRect, Color::fromRGBA8(22, 23, 27),
                                      3.0f * state->zoom);
      }
      drawList.addRoundedRectOutline(previewRect, Color::fromRGBA8(80, 86, 98),
                                     3.0f * state->zoom, 1.0f);
    } else if (slot->previewKind == GraphPreviewKind::ValueText) {
      const f32 pad = GraphNodePadding * state->zoom;
      const f32 boxH = GraphPreviewTextHeight * state->zoom;
      const Rect pill{card.x + pad, pinsBottomY,
                      std::max(0.0f, card.w - pad * 2.0f), boxH};
      drawList.addRoundedRectFilled(pill, Color::fromRGBA8(20, 22, 26),
                                    3.0f * state->zoom);
      drawList.addRoundedRectOutline(pill, Color::fromRGBA8(64, 69, 80),
                                     3.0f * state->zoom, 1.0f);
      if (canPaintText && !slot->previewText.empty()) {
        const Rect clip = pill.shrink(4.0f * state->zoom);
        const f32 ty = pill.y + (pill.h - textHeight) * 0.5f;
        font->drawTextClippedScaled(drawList, slot->previewText,
                                    Vec2{clip.x, ty}, labelColor, clip,
                                    textScale);
      }
    }

    // Pins + pin labels
    const f32 pinR = std::max(3.0f, GraphPinRadius * state->zoom);
    const f32 pinGap = 8.0f * state->zoom;
    const f32 halfW = card.w * 0.5f;

    for (usize i = 0; i < slot->inputs.size(); ++i) {
      const GraphPinId pinId = slot->inputs[i];
      const GraphPinSlot* pin = graphPin(*state, pinId);
      if (!pin) {
        continue;
      }
      const Vec2 c =
          graphPinCenterScreen(*state, content, *slot, GraphPinDirection::Input, i);
      paintPinCircle(drawList, c, pinR, pin->color,
                     graphPinIsConnected(*state, pinId),
                     state->hoveredPin == pinId);

      if (canPaintText && !pin->label.empty()) {
        const f32 tx = c.x + pinR + pinGap * 0.6f;
        const Rect clip{tx, c.y - GraphPinRowHeight * state->zoom * 0.5f,
                        std::max(0.0f, (card.x + halfW + 12.0f * state->zoom) - tx),
                        GraphPinRowHeight * state->zoom};
        font->drawTextClippedScaled(drawList, pin->label,
                                    Vec2{tx, c.y - textHeight * 0.5f},
                                    labelColor, clip, textScale * 0.92f);
      }
    }

    for (usize i = 0; i < slot->outputs.size(); ++i) {
      const GraphPinId pinId = slot->outputs[i];
      const GraphPinSlot* pin = graphPin(*state, pinId);
      if (!pin) {
        continue;
      }
      const Vec2 c = graphPinCenterScreen(*state, content, *slot,
                                          GraphPinDirection::Output, i);
      paintPinCircle(drawList, c, pinR, pin->color,
                     graphPinIsConnected(*state, pinId),
                     state->hoveredPin == pinId);

      if (canPaintText && !pin->label.empty()) {
        const f32 pinScale = textScale * 0.92f;
        const f32 measuredW = font->measureText(pin->label).x * pinScale;
        const f32 rightEdge = c.x - pinR - pinGap * 0.6f;
        const f32 leftEdge = card.x + halfW - 12.0f * state->zoom;
        const f32 tx = std::max(leftEdge, rightEdge - measuredW);
        const Rect clip{leftEdge, c.y - GraphPinRowHeight * state->zoom * 0.5f,
                        std::max(0.0f, rightEdge - leftEdge),
                        GraphPinRowHeight * state->zoom};
        font->drawTextClippedScaled(drawList, pin->label,
                                    Vec2{tx, c.y - textHeight * 0.5f},
                                    labelColor, clip, pinScale);
      }
    }

    // Card outline << accent highlight when selected >>
    if (selected) {
      drawList.addRoundedRectOutline(card, accent, radius, 2.0f);
    } else if (hovered) {
      drawList.addRoundedRectOutline(card, Color::fromRGBA8(120, 130, 148),
                                     radius, 1.25f);
    } else {
      drawList.addRoundedRectOutline(card, nodeBorder, radius, 1.0f);
    }
  }

  // 5. Subtle zoom badge in bottom-right corner
  if (canPaintText) {
    char zoomText[32];
    std::snprintf(zoomText, sizeof(zoomText), "%d%%",
                  static_cast<int>(std::round(state->zoom * 100.0f)));
    const Rect badge{content.maxX() - 62.0f, content.maxY() - 28.0f, 54.0f, 22.0f};
    drawList.addRoundedRectFilled(badge, Color::fromRGBA8(16, 17, 20, 180), 4.0f);
    const f32 badgeTextH = fontTextHeight(font->metrics());
    const Vec2 sz = font->measureText(zoomText);
    font->drawTextClipped(
        drawList, zoomText,
        Vec2{badge.x + (badge.w - sz.x) * 0.5f,
             badge.y + (badge.h - badgeTextH) * 0.5f},
        Color::fromRGBA8(185, 192, 204), badge);
  }

  drawList.popClip();
}

} // namespace octogui