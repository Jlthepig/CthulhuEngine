#include "Systems/PaintSystem.h"

#include "Internal/LayoutGeometry.h"
#include "Internal/PaintHelpers.h"
#include "Internal/WidgetMetrics.h"
#include "Internal/ZOrder.h"
#include "Systems/InteractionSystem.h"
#include "Systems/TextSystem.h"
namespace octogui {
namespace {

void addAccentEdge(DrawList &list, Rect rect, const AccentEdgeStyle &edge) {
  if (edge.width <= 0.0f || edge.color.isTransparent()) {
    return;
  }

  const f32 inset = edge.inset > 0.0f ? edge.inset : 0.0f;
  Rect edgeRect{};

  switch (edge.side) {
  case AccentEdgeSide::Left:
    edgeRect = Rect{rect.x, rect.y + inset, edge.width, rect.h - inset * 2.0f};
    break;

  case AccentEdgeSide::Right:
    edgeRect = Rect{rect.x + rect.w - edge.width, rect.y + inset, edge.width,
                    rect.h - inset * 2.0f};
    break;

  case AccentEdgeSide::Top:
    edgeRect = Rect{rect.x + inset, rect.y, rect.w - inset * 2.0f, edge.width};
    break;

  case AccentEdgeSide::Bottom:
    edgeRect = Rect{rect.x + inset, rect.y + rect.h - edge.width,
                    rect.w - inset * 2.0f, edge.width};
    break;
  }

  if (edgeRect.isEmpty()) {
    return;
  }

  list.addRoundedRectFilled(edgeRect, edge.color, edge.width * 0.5f);
}

void paintVerticalScrollbar(const Tree &tree, DrawList &drawList,
                            NodeHandle node,
                            const InteractionState &interaction, Rect rect) {
  const LayoutStyle *layoutStyle = tree.layoutStyle(node);
  const LayoutResult *layoutResult = tree.layoutResult(node);

  if (!layoutStyle || !layoutStyle->scrollY || !layoutResult) {
    return;
  }

  const Rect viewport = detail::verticalScrollbarViewport(rect, layoutStyle->padding);

  const detail::VerticalScrollbarGeometry geometry =
      detail::verticalScrollbarGeometry(viewport, layoutResult->contentSize.y,
                                        tree.scrollOffsetY(node),
                                        tree.maxScrollOffsetY(node));

  if (!geometry.visible) {
    return;
  }

  Color base = Color::white();
  Color trackColor = Color::white().withAlpha(0.12f);

  if (const VisualStyle *visualStyle = tree.visualStyle(node)) {
    const StateStyle &normal = stateStyle(*visualStyle, StyleState::Normal);

    base = normal.text;

    if (base.isTransparent()) {
      base = normal.border;
    }

    if (base.isTransparent()) {
      base = Color::white();
    }

    Color trackBase = normal.border;

    if (trackBase.isTransparent()) {
      trackBase = base;
    }

    trackColor = trackBase.withAlpha(0.05f);
  }

  f32 thumbAlpha = 0.20f;

  if (interaction.scrollbarHovered == node) {
    thumbAlpha = 0.38f;
  }

  if (interaction.scrollbarActive == node) {
    thumbAlpha = 0.58f;
  }

  const Color thumbColor = base.withAlpha(thumbAlpha);

  const f32 trackRadius = geometry.track.w * 0.5f;
  const f32 thumbRadius = geometry.thumb.w * 0.5f;

  drawList.addRoundedRectFilled(geometry.track, trackColor, trackRadius);

  drawList.addRoundedRectFilled(geometry.thumb, thumbColor, thumbRadius);
}

void paintCornerRivets(DrawList &list, Rect rect,
                       const CornerRivetsStyle &rivets) {
  const f32 r = rivets.radius;
  const f32 inset = rivets.inset;
  if (r <= 0.0f || rect.w < inset * 2.0f + r * 4.0f ||
      rect.h < inset * 2.0f + r * 4.0f) {
    return;
  }

  const Vec2 centers[4] = {
      {rect.x + inset, rect.y + inset},
      {rect.maxX() - inset, rect.y + inset},
      {rect.x + inset, rect.maxY() - inset},
      {rect.maxX() - inset, rect.maxY() - inset},
  };

  for (int i = 0; i < 4; ++i) {
    const Vec2 c = centers[i];
    if (!rivets.shadowColor.isTransparent()) {
      const f32 sr = r + 0.7f;
      list.addRoundedRectFilled(
          Rect{c.x - sr, c.y - sr + 0.75f, sr * 2.0f, sr * 2.0f},
          rivets.shadowColor, sr);
    }
    if (!rivets.rimColor.isTransparent()) {
      list.addRoundedRectFilled(
          Rect{c.x - r, c.y - r, r * 2.0f, r * 2.0f},
          rivets.rimColor, r);
    }
    const f32 br = r > 0.65f ? r - 0.65f : r;
    list.addRoundedRectFilled(
        Rect{c.x - br, c.y - br, br * 2.0f, br * 2.0f},
        rivets.bodyColor, br);
    if (!rivets.slotColor.isTransparent() && br >= 1.5f) {
      const f32 d = br * 0.58f;
      const f32 sx = (i == 0 || i == 3) ? d : -d;
      list.addLine(Vec2{c.x - sx, c.y - d}, Vec2{c.x + sx, c.y + d},
                   rivets.slotColor, 0.85f);
    }
    if (!rivets.highlightColor.isTransparent()) {
      const f32 hr = 0.75f;
      list.addRoundedRectFilled(
          Rect{c.x - r * 0.34f - hr, c.y - r * 0.34f - hr, hr * 2.0f, hr * 2.0f},
          rivets.highlightColor, hr);
    }
  }
}

} // namespace

DrawList &PaintSystem::drawList() noexcept { return drawListData; }

const DrawList &PaintSystem::drawList() const noexcept { return drawListData; }

void PaintSystem::beginFrame() noexcept { drawListData.clear(); }

void PaintSystem::paint(Tree &tree, NodeHandle root,
                        const InteractionState &interaction, TextSystem &text,
                        const IconAtlas &icons) {
  if (!tree.isValid(root)) {
    return;
  }

  textSystemData = &text;
  Font *defaultFont = text.font().isLoaded() ? &text.font() : nullptr;

  zOrderScratch.clear();

  if (paintCache.size() < tree.capacity()) {
    paintCache.resize(tree.capacity());
  }

  pruneComboBoxOverlays(tree);

  paintNode(tree, drawListData, root, interaction, defaultFont, icons,
            Vec2::zero());

  paintComboBoxOverlays(tree, root, interaction, defaultFont);
}

DrawList &PaintSystem::paintCacheFor(NodeHandle handle) {
  PaintCacheEntry &entry = paintCache[handle.index];

  if (entry.generation != handle.generation) {
    entry.generation = handle.generation;
    entry.commands.clear();
  }

  return entry.commands;
}

void PaintSystem::paintNode(Tree &tree, DrawList &drawList, NodeHandle node,
                            const InteractionState &interaction, Font *font,
                            const IconAtlas& icons, Vec2 appendOffset) {
  if (!tree.isValid(node) || !tree.isVisible(node)) {
    return;
  }

  if (tree.type(node) == NodeType::ComboBox) {
    const ComboBoxState* state =
        tree.comboBoxState(node);

    if (state && state->open) {
      trackComboBoxOverlay(node);
    }
  }

  DrawList &cache = paintCacheFor(node);

  const bool selfDirty = tree.isPaintDirty(node);
  const bool childrenDirty = tree.hasDirtyPaintChildren(node);

  if (!selfDirty && !childrenDirty && !cache.empty()) {
    drawList.appendTranslated(cache.span(), appendOffset);
    return;
  }

  cache.clear();

  const Rect rect = tree.rect(node);
  Font *nodeFont = font;
  if (textSystemData) {
    Font &slotFont = textSystemData->fontFor(tree, node);
    if (slotFont.isLoaded()) {
      nodeFont = &slotFont;
    }
  }

  if (tree.type(node) == NodeType::Checkbox) {
    paintCheckbox(tree, cache, node, interaction, nodeFont, rect);
    tree.clearPaintDirty(node);
    tree.clearStyleDirty(node);
    drawList.appendTranslated(cache.span(), appendOffset);
    return;
  }

  if (tree.type(node) == NodeType::Slider) {
    paintSlider(tree, cache, node, interaction, rect);
    tree.clearPaintDirty(node);
    tree.clearStyleDirty(node);
    drawList.appendTranslated(cache.span(), appendOffset);
    return;
  }

  if (tree.type(node) == NodeType::ProgressBar) {
    paintProgressBar(tree, cache, node, nodeFont, rect);

    tree.clearPaintDirty(node);
    tree.clearStyleDirty(node);

    drawList.appendTranslated(cache.span(), appendOffset);

    return;
  }

  if (tree.type(node) == NodeType::RadioButton) {
    paintRadioButton(tree, cache, node, interaction, nodeFont, rect);
    tree.clearPaintDirty(node);
    tree.clearStyleDirty(node);
    drawList.appendTranslated(cache.span(), appendOffset);
    return;
  }

  if (tree.type(node) == NodeType::Separator) {
    paintSeparator(tree, cache, node, interaction, rect);
    tree.clearPaintDirty(node);
    tree.clearStyleDirty(node);
    drawList.appendTranslated(cache.span(), appendOffset);
    return;
  }

  if (tree.type(node) == NodeType::Icon) {
    paintIcon(tree, cache, node, icons, rect);
    tree.clearPaintDirty(node);
    tree.clearStyleDirty(node);
    drawList.appendTranslated(cache.span(),appendOffset);
    return;
  }

  const VisualStyle *visualStyle = tree.visualStyle(node);

  Color textColor = Color::white();

  Rect paintRect = rect;

  if (visualStyle) {
    StyleState styleState;

    if (tree.type(node) == NodeType::TreeView ||
        tree.type(node) == NodeType::NodeGraph) {
      styleState =
          tree.isEnabled(node)
              ? StyleState::Normal
              : StyleState::Disabled;
    } else {
      styleState =
          detail::resolveStyleState(
              tree,
              node,
              interaction);
    }

    const StateStyle &currentState = stateStyle(*visualStyle, styleState);

    if (styleState == StyleState::Active &&
        visualStyle->pressedOffsetY != 0.0f) {
      paintRect.y += visualStyle->pressedOffsetY;
    }

    textColor = currentState.text;

    const CornerStyle corners = visualStyle->cornerStyle;
    const ShadowStyle &shadow = visualStyle->shadow;
    if (!shadow.color.isTransparent()) {
      cache.addBoxShadow(rect, shadow.color, visualStyle->cornerRadius,
                         shadow.offset, shadow.blur, shadow.spread, corners);
    }
    if (visualStyle->cornerRadius > 0.0f) {
      if (currentState.gradient.enabled) {
        cache.addGradientRoundedRect(paintRect, currentState.gradient,
                                     visualStyle->cornerRadius, corners);
      } else {
        cache.addRoundedRectFilled(paintRect, currentState.background,
                                   visualStyle->cornerRadius, corners);
      }
    } else {
      if (currentState.gradient.enabled) {
        cache.addGradientRect(paintRect, currentState.gradient);
      } else {
        cache.addRectFilled(paintRect, currentState.background);
      }
    }
    const SurfaceTextureStyle &surface = visualStyle->surfaceTexture;
    if (surface.texture.isValid() && !surface.tint.isTransparent() &&
        surface.tileSize.x > 0.0f && surface.tileSize.y > 0.0f) {
      const f32 inset = corners == CornerStyle::Chamfer ? 2.0f : visualStyle->borderWidth;
      const Rect texRect = paintRect.shrink(inset);
      if (!texRect.isEmpty()) {
        const Rect uv{0.0f, 0.0f, texRect.w / surface.tileSize.x,
                      texRect.h / surface.tileSize.y};
        cache.addTexturedRect(texRect, uv, surface.texture, surface.tint);
      }
    }
    if (visualStyle->borderWidth > 0.0f && !currentState.border.isTransparent()) {
      if (visualStyle->cornerRadius > 0.0f) {
        cache.addRoundedRectOutline(paintRect, currentState.border,
                                    visualStyle->cornerRadius,
                                    visualStyle->borderWidth, corners);
      } else {
        cache.addRectOutline(paintRect, currentState.border,
                             visualStyle->borderWidth);
      }
    }
    const BevelStyle &bevel = visualStyle->bevel;
    const f32 bw = visualStyle->borderWidth;
    if (!bevel.innerBorder.isTransparent()) {
      const Rect inner = paintRect.shrink(bw);
      if (!inner.isEmpty()) {
        const f32 innerRadius =
            visualStyle->cornerRadius > bw ? visualStyle->cornerRadius - bw : 0.0f;
        if (innerRadius > 0.0f) {
          cache.addRoundedRectOutline(inner, bevel.innerBorder, innerRadius, 1.0f, corners);
        } else {
          cache.addRectOutline(inner, bevel.innerBorder, 1.0f);
        }
      }
    }
    const f32 edgeInset = visualStyle->cornerRadius > bw ? visualStyle->cornerRadius : bw;
    if (!bevel.topEdge.isTransparent() && paintRect.w > edgeInset * 2.0f) {
      cache.addRectFilled(Rect{paintRect.x + edgeInset, paintRect.y + bw,
                               paintRect.w - edgeInset * 2.0f, 1.0f},
                          bevel.topEdge);
    }
    if (!bevel.bottomEdge.isTransparent() && paintRect.w > edgeInset * 2.0f &&
        paintRect.h > bw * 2.0f + 1.0f) {
      cache.addRectFilled(Rect{paintRect.x + edgeInset, paintRect.maxY() - bw - 1.0f,
                               paintRect.w - edgeInset * 2.0f, 1.0f},
                          bevel.bottomEdge);
    }
    addAccentEdge(cache, paintRect, visualStyle->accentEdge);
    detail::addFocusRing(
      cache,
      rect,
      *visualStyle,
      styleState);
  }

  const LayoutStyle *layoutStyle = tree.layoutStyle(node);

  const bool clipped =
      layoutStyle && (layoutStyle->clip || layoutStyle->scrollY);

  Rect clipRect = rect;

  if (layoutStyle && layoutStyle->scrollY) {
    clipRect = detail::contentRect(tree, node, rect);
  }

  if (clipped) {
    cache.pushClip(clipRect);
  }

  if (tree.type(node) == NodeType::TreeView) {
    paintTreeView(tree, cache, nodeFont, icons, node, rect);
  } else if (tree.type(node) == NodeType::NodeGraph) {
    paintNodeGraph(tree, cache, nodeFont, node, rect);
  } else if (nodeFont && nodeFont->isLoaded()) {
    if (tree.type(node) == NodeType::ComboBox) {
      paintComboBoxClosed(tree, cache, *nodeFont, node, paintRect, textColor);
    } else {
      paintNodeText(tree, cache, *nodeFont, node, paintRect, textColor, interaction);
    }
  }

  if (tree.type(node) ==
      NodeType::CollapsibleSection) {
    paintCollapsibleSectionIndicator(
        tree,
        cache,
        node,
        paintRect,
        textColor);
  }

  const detail::ZOrderRange range =
      detail::appendChildrenByZ(tree, node, zOrderScratch);

  Vec2 childOffset = Vec2::zero();

  if (layoutStyle && layoutStyle->scrollY) {
    childOffset.y = -tree.scrollOffsetY(node);
  }

  for (usize i = range.begin; i < range.end; ++i) {
    const NodeHandle child = zOrderScratch[i];
    paintNode(tree, cache, child, interaction, font, icons, childOffset);
  }

  if (tree.type(node) == NodeType::SplitContainer) {
    paintSplitContainerDivider(tree, cache, node, interaction, rect);
  }

  if (clipped) {
    cache.popClip();
  }

  if (layoutStyle && layoutStyle->scrollY) {
    paintVerticalScrollbar(tree, cache, node, interaction, rect);
  }

  if (visualStyle && visualStyle->cornerRivets.radius > 0.0f &&
      !visualStyle->cornerRivets.bodyColor.isTransparent()) {
    paintCornerRivets(cache, paintRect, visualStyle->cornerRivets);
  }

  tree.clearPaintDirty(node);
  tree.clearStyleDirty(node);

  drawList.appendTranslated(cache.span(), appendOffset);
}

} // namespace octogui
