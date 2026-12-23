#include <vector>

#include "OctoGui/Context.h"
#include "Internal/ContextImpl.h"
#include "Internal/TreeViewInternal.h"
#include "Internal/LayoutGeometry.h"
namespace octogui {
namespace {

void markIconPaintDirty(
    Tree &tree,
    NodeHandle root,
    std::string_view name) {
  if (!tree.isValid(root)) {
    return;
  }

  std::vector<NodeHandle> stack;
  stack.push_back(root);

  while (!stack.empty()) {
    const NodeHandle node = stack.back();
    stack.pop_back();

    if (tree.type(node) == NodeType::Icon) {
      const IconState *state = tree.iconState(node);

      if (state && state->name == name) {
        tree.markPaintDirty(node);
      }
    }

    NodeHandle child = tree.firstChild(node);

    while (tree.isValid(child)) {
      stack.push_back(child);
      child = tree.nextSibling(child);
    }
  }
}

void markAllIconsPaintDirty(Tree &tree, NodeHandle root) {
  if (!tree.isValid(root)) {
    return;
  }

  std::vector<NodeHandle> stack;
  stack.push_back(root);

  while (!stack.empty()) {
    const NodeHandle node = stack.back();
    stack.pop_back();

    if (tree.type(node) == NodeType::Icon) {
      tree.markPaintDirty(node);
    }

    NodeHandle child = tree.firstChild(node);

    while (tree.isValid(child)) {
      stack.push_back(child);
      child = tree.nextSibling(child);
    }
  }
}

} // namespace

Context::Context() : impl(std::make_unique<Impl>()) {
  impl->styles.resetDefaults();
}

Context::~Context() = default;

InputState &Context::input() noexcept { return impl->input; }

const InputState &Context::input() const noexcept { return impl->input; }

DrawList &Context::drawList() noexcept { return impl->paint.drawList(); }

const DrawList &Context::drawList() const noexcept {
  return impl->paint.drawList();
}

Tree &Context::tree() noexcept { return impl->tree; }

const Tree &Context::tree() const noexcept { return impl->tree; }

bool Context::isValid(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle);
}

bool Context::isVisible(NodeHandle handle) const noexcept {
  return impl->tree.isVisible(handle);
}

Rect Context::visibleRect(NodeHandle handle) const noexcept {
  const Tree &tree = impl->tree;
  if (!tree.isValid(handle)) return {};

  Rect rect = detail::visualRect(tree, handle).intersection(Rect{0.0f, 0.0f, impl->input.displaySize.x, impl->input.displaySize.y});

  for (NodeHandle node = handle; tree.isValid(node); node = tree.parent(node)) {
    if (!tree.isVisible(node)) return {};

    const LayoutStyle *layout = tree.layoutStyle(node);
    if (node != handle && layout && (layout->clip || layout->scrollY)) {
      const Rect clip = layout->scrollY ? detail::visualContentRect(tree, node) : detail::visualRect(tree, node);
      rect = rect.intersection(clip);
    }
  }
  return rect;
}

void Context::setVisible(NodeHandle handle, bool visible) {
  impl->tree.setVisible(handle, visible);
}

bool Context::isEnabled(NodeHandle handle) const noexcept {
  return impl->tree.isEnabled(handle);
}

void Context::setEnabled(NodeHandle handle, bool enabled) {
  impl->tree.setEnabled(handle, enabled);
}

void Context::setTooltip(NodeHandle handle, std::string_view text) {
  impl->tooltips.set(impl->tree, handle, text);
}

bool Context::openContextMenu(NodeHandle owner, Vec2 position, std::span<const ContextMenuItem> items) {
    const MouseState& mouse = impl->input.mouse;
    if (impl->menus.ownsInput() ||
        mouse.isDown(MouseButton::Left) ||
        (mouse.wasDown(MouseButton::Left) && !isClicked(owner)) ||
        mouse.isDown(MouseButton::Middle) ||
        mouse.wasDown(MouseButton::Middle)) {
        return false;
    }

    const NodeHandle root = ensureRoot();
    const Rect viewport = impl->tree.rect(root).intersection(Rect{0.0f, 0.0f, impl->input.displaySize.x, impl->input.displaySize.y});

    if (!impl->menus.open(impl->tree, root, owner, viewport, position, items, impl->text.font())) {
        return false;
    }

    impl->menuFocus = impl->interaction.state().focused;
    impl->interaction.clearFocus(impl->tree, impl->widgets, impl->events);
    impl->interaction.suspend(impl->tree, impl->widgets, impl->events, mouse.position);
    impl->tooltips.reset();
    return true;
}

void Context::closeContextMenu() {
    impl->menus.close();
}

bool Context::contextMenuOwnsInput() const noexcept {
    return impl->menus.ownsInput();
}

bool Context::pollContextMenuSelection(ContextMenuSelection& selection, NodeHandle owner) noexcept {
    return impl->menus.poll(impl->tree, impl->root, selection, owner);
}

const Theme &Context::theme() const noexcept { return impl->styles.theme(); }

void Context::setTheme(const Theme &theme) {
  impl->styles.setTheme(impl->tree, impl->root, theme);
}

u64 Context::frameIndex() const noexcept { return impl->frameCounter; }

i32 Context::zLayer(NodeHandle handle) const noexcept {
  return impl->tree.zLayer(handle);
}

void Context::setZLayer(NodeHandle handle, i32 layer) {
  impl->tree.setZLayer(handle, layer);
}

f32 Context::scrollOffsetY(NodeHandle handle) const noexcept {
  return impl->tree.scrollOffsetY(handle);
}

f32 Context::maxScrollOffsetY(NodeHandle handle) const noexcept {
  return impl->tree.maxScrollOffsetY(handle);
}

void Context::setScrollOffsetY(NodeHandle handle, f32 offset) {
  impl->tree.setScrollOffsetY(handle, offset);
}

void Context::beginFrame(f32 deltaTime) {
  impl->input.deltaTime = deltaTime < 0.0f ? 0.0f : deltaTime;

  impl->paint.beginFrame();

  ++impl->frameCounter;
}

void Context::layout() {
  ensureRoot();

  impl->layout.update(impl->tree, impl->root, impl->input, impl->text);

  Font *font = impl->text.font().isLoaded() ? &impl->text.font() : nullptr;

    const Rect viewport = impl->tree.rect(impl->root).intersection(Rect{0.0f, 0.0f, impl->input.displaySize.x, impl->input.displaySize.y});

  impl->menus.update(impl->tree, impl->root, viewport, impl->input, font);

  if (impl->menus.ownsInput()) {
    impl->interaction.suspend(impl->tree, impl->widgets, impl->events, impl->input.mouse.position);
  } else {
    const NodeHandle restore = impl->menuFocus;
    impl->menuFocus = {};

    bool restoreAllowed = false;
    for (NodeHandle node = restore; impl->tree.isValid(node); node = impl->tree.parent(node)) {
      if (!impl->tree.isVisible(node) || !impl->tree.isEnabled(node)) {
        break;
      }
      if (node == impl->root) {
        restoreAllowed = true;
        break;
      }
    }

    if (restoreAllowed && !impl->tree.isValid(impl->interaction.state().focused)) {
      impl->interaction.setFocused(impl->tree, impl->widgets, impl->events, restore);
    }

    impl->interaction.update(impl->tree, impl->root, impl->input, impl->widgets,
                             impl->events, impl->text);
  }

  if (impl->tree.isLayoutDirty(impl->root) || impl->tree.hasDirtyLayoutChildren(impl->root)) {
    impl->layout.update(impl->tree, impl->root, impl->input, impl->text);
  }

  if (impl->menus.ownsInput()) {
    impl->tooltips.reset();
  } else {
    impl->tooltips.update(impl->tree, impl->input, impl->interaction.state());
  }
}

void Context::resolvePendingLayout() {
  if (!impl->tree.isValid(impl->root)) {
    return;
  }

  if (impl->tree.isLayoutDirty(impl->root) ||
      impl->tree.hasDirtyLayoutChildren(impl->root)) {
    impl->layout.update(
        impl->tree, impl->root, impl->input, impl->text);
  }
}

void Context::paint() {
  if (!impl->tree.isValid(impl->root)) {
    return;
  }

  Font *font = impl->text.font().isLoaded() ? &impl->text.font() : nullptr;

  impl->paint.paint(impl->tree, impl->root, impl->interaction.state(),
                    impl->text, impl->icons);
  if (impl->menus.ownsInput()) {
    impl->menus.paint(impl->tree, impl->root, font, impl->styles.theme(), impl->paint.drawList());
  } else {
    impl->tooltips.paint(impl->tree, impl->root, impl->input, impl->interaction.state(), font, impl->styles.theme(), impl->paint.drawList());
  }
}

void Context::endFrame() { impl->input.endFrame(); }

bool Context::pollEvent(UIEvent &event) noexcept {
  return impl->events.poll(event);
}

bool Context::hasEvents() const noexcept { return !impl->events.empty(); }

usize Context::pendingEventCount() const noexcept {
  return impl->events.size();
}

void Context::clearEvents() noexcept { impl->events.clear(); }

NodeHandle Context::createCustomNode(NodeHandle parent) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createNode(impl->tree, impl->styles, NodeType::Custom,
                                 parent);
}

NodeHandle Context::createContainer(NodeHandle parent) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  NodeHandle handle = impl->widgets.createNode(
      impl->tree, impl->styles, NodeType::Container, parent);

  StyleProxy containerStyle = style(handle);
  containerStyle.all.background = Color::transparent();
  containerStyle.all.border = Color::transparent();
  containerStyle.borderWidth = 0.0f;
  containerStyle.bevel = BevelStyle{};
  containerStyle.surfaceTexture = SurfaceTextureStyle{};
  containerStyle.shadow = ShadowStyle{};

  return handle;
}

NodeHandle Context::createPanel(NodeHandle parent) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createPanel(impl->tree, impl->styles, parent);
}

NodeHandle Context::createButton(NodeHandle parent, std::string_view text) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createButton(impl->tree, impl->styles, parent, text);
}

NodeHandle Context::createLabel(NodeHandle parent, std::string_view text) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createLabel(impl->tree, impl->styles, parent, text);
}

NodeHandle Context::createIcon(
    NodeHandle parent,
    std::string_view name) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createIcon(
      impl->tree,
      impl->styles,
      parent,
      name);
}

void Context::setIcon(
    NodeHandle handle,
    std::string_view name) {
  impl->widgets.setIcon(
      impl->tree,
      handle,
      name);
}

void Context::setIconColor(
    NodeHandle handle,
    Color color) {
  if (!impl->tree.isValid(handle) ||
      impl->tree.type(handle) != NodeType::Icon) {
    return;
  }

  const IconState* state = impl->tree.iconState(handle);

  if (state && impl->icons.isImageColor(state->name)) {
    return;
  }

  impl->widgets.setIconColor(
      impl->tree,
      handle,
      color);
}

void Context::setIconSize(
    NodeHandle handle,
    f32 size) {
  impl->widgets.setIconSize(
      impl->tree,
      handle,
      size);
}

NodeHandle Context::createCheckbox(NodeHandle parent, std::string_view text,
                                   bool checked) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createCheckbox(impl->tree, impl->styles, parent, text,
                                      checked);
}

NodeHandle Context::createSlider(NodeHandle parent, f32 value, f32 minValue,
                                 f32 maxValue) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createSlider(impl->tree, impl->styles, parent, value,
                                    minValue, maxValue);
}

NodeHandle Context::createProgressBar(NodeHandle parent, f64 value,
                                       f64 minValue, f64 maxValue) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createProgressBar(
      impl->tree, impl->styles, parent, value, minValue, maxValue);
}

f64 Context::progressValue(NodeHandle handle) const noexcept {
  return impl->widgets.progressValue(impl->tree, handle);
}

void Context::setProgressValue(NodeHandle handle, f64 value) {
  impl->widgets.setProgressValue(impl->tree, handle, value);
}

void Context::setProgressRange(NodeHandle handle, f64 minValue, f64 maxValue) {
  impl->widgets.setProgressRange(impl->tree, handle, minValue, maxValue);
}

void Context::setProgressShowPercentage(NodeHandle handle, bool showPercentage) {
  impl->widgets.setProgressShowPercentage(impl->tree, handle, showPercentage);
}

NodeHandle Context::createRadioButton(NodeHandle parent, std::string_view text,
                                      bool checked) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createRadioButton(impl->tree, impl->styles, parent, text,
                                         checked);
}

void Context::selectRadioButton(NodeHandle handle) {
  impl->widgets.selectRadioButton(impl->tree, impl->events, handle);
}

NodeHandle Context::createTextInput(NodeHandle parent, std::string_view text,
                                    std::string_view placeholder) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createTextInput(impl->tree, impl->styles, parent, text,
                                       placeholder);
}

NodeHandle Context::createNumericInput(NodeHandle parent, f64 value, NumericInputType type) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createNumericInput(
      impl->tree, impl->styles, parent, value, type);
}

NodeHandle Context::createSeparator(NodeHandle parent,
                                    SeparatorOrientation orientation) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createSeparator(
      impl->tree,
      impl->styles,
      parent,
      orientation
  );
}

void Context::setSeparatorOrientation(NodeHandle handle,
                                      SeparatorOrientation orientation) {
  impl->widgets.setSeparatorOrientation(
      impl->tree,
      handle,
      orientation
  );
}

NodeHandle Context::createSplitContainer(NodeHandle parent,
                                         SplitOrientation orientation,
                                         f32 ratio) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createSplitContainer(
      impl->tree,
      impl->styles,
      parent,
      orientation,
      ratio);
}

NodeHandle Context::splitFirstPane(NodeHandle handle) const noexcept {
  return impl->widgets.splitFirstPane(impl->tree, handle);
}

NodeHandle Context::splitSecondPane(NodeHandle handle) const noexcept {
  return impl->widgets.splitSecondPane(impl->tree, handle);
}

f32 Context::splitRatio(NodeHandle handle) const noexcept {
  return impl->widgets.splitRatio(impl->tree, handle);
}

void Context::setSplitRatio(NodeHandle handle, f32 ratio) {
  impl->widgets.setSplitRatio(impl->tree, handle, ratio);
}

void Context::setSplitOrientation(NodeHandle handle,
                                  SplitOrientation orientation) {
  impl->widgets.setSplitOrientation(impl->tree, handle, orientation);
}

void Context::setSplitMinimumSizes(NodeHandle handle, f32 first, f32 second) {
  impl->widgets.setSplitMinimumSizes(impl->tree, handle, first, second);
}

void Context::setSplitDividerLineWidth(NodeHandle handle, f32 width) {
  SplitContainerState *state = impl->tree.splitContainerState(handle);

  if (!state) {
    return;
  }

  width = width > 0.0f ? width : 0.0f;

  if (state->dividerLineWidth == width) {
    return;
  }

  state->dividerLineWidth = width;
  impl->tree.markPaintDirty(handle);
}

void Context::setSplitFlush(NodeHandle handle, bool flush) {
  SplitContainerState *state = impl->tree.splitContainerState(handle);

  if (!state || state->flush == flush) {
    return;
  }

  state->flush = flush;
  impl->tree.markLayoutDirty(handle);
  impl->tree.markPaintDirty(handle);
}

NodeHandle Context::createComboBox(
    NodeHandle parent,
    const std::vector<std::string>& items,
    i32 selectedIndex) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createComboBox(
      impl->tree,
      impl->styles,
      parent,
      items,
      selectedIndex);
}

i32 Context::comboBoxSelectedIndex(
    NodeHandle handle) const noexcept {
  return impl->widgets.comboBoxSelectedIndex(
      impl->tree,
      handle);
}

std::string_view Context::comboBoxSelectedText(
    NodeHandle handle) const noexcept {
  return impl->widgets.comboBoxSelectedText(
      impl->tree,
      handle);
}

void Context::setComboBoxSelectedIndex(
    NodeHandle handle,
    i32 index) {
  impl->widgets.setComboBoxSelectedIndex(
      impl->tree,
      impl->events,
      handle,
      index);
}

void Context::setComboBoxItems(
    NodeHandle handle,
    const std::vector<std::string>& items) {
  impl->widgets.setComboBoxItems(
      impl->tree,
      impl->events,
      handle,
      items);
}

NodeHandle Context::createCollapsibleSection(
    NodeHandle parent,
    std::string_view title,
    bool collapsed) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createCollapsibleSection(
      impl->tree,
      impl->styles,
      parent,
      title,
      collapsed);
}

NodeHandle Context::collapsibleSectionContent(
    NodeHandle handle) const noexcept {
  return impl->widgets.collapsibleSectionContent(
      impl->tree,
      handle);
}

bool Context::isCollapsibleSectionCollapsed(
    NodeHandle handle) const noexcept {
  return impl->widgets.isCollapsibleSectionCollapsed(
      impl->tree,
      handle);
}

void Context::setCollapsibleSectionCollapsed(
    NodeHandle handle,
    bool collapsed) {
  impl->widgets.setCollapsibleSectionCollapsed(
      impl->tree,
      handle,
      collapsed);
}

NodeHandle Context::createTreeView(NodeHandle parent) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }

  return impl->widgets.createTreeView(impl->tree, impl->styles, parent);
}

TreeViewItemId Context::addTreeViewItem(NodeHandle treeView,
                                        TreeViewItemId parent,
                                        std::string_view text,
                                        u64 userValue) {
  return impl->widgets.addTreeViewItem(impl->tree, treeView, parent, text,
                                       userValue);
}

bool Context::removeTreeViewItem(NodeHandle treeView, TreeViewItemId item) {
  return impl->widgets.removeTreeViewItem(impl->tree, impl->events, treeView,
                                          item);
}

void Context::clearTreeView(NodeHandle treeView) {
  impl->widgets.clearTreeView(impl->tree, impl->events, treeView);
}

bool Context::treeViewItemExists(NodeHandle treeView,
                                 TreeViewItemId item) const noexcept {
  return impl->widgets.treeViewItemExists(impl->tree, treeView, item);
}

u32 Context::treeViewItemCount(NodeHandle treeView) const noexcept {
  return impl->widgets.treeViewItemCount(impl->tree, treeView);
}

TreeViewItemId Context::treeViewSelectedItem(NodeHandle treeView) const noexcept {
  return impl->widgets.treeViewSelectedItem(impl->tree, treeView);
}

void Context::setTreeViewSelectedItem(NodeHandle treeView,
                                      TreeViewItemId item) {
  impl->widgets.setTreeViewSelectedItem(impl->tree, impl->events, treeView,
                                        item);
}

void Context::setTreeViewItemHighlighted(NodeHandle treeView,
                                         TreeViewItemId item, bool highlighted) {
  impl->widgets.setTreeViewItemHighlighted(impl->tree, treeView, item, highlighted);
}

std::string_view Context::treeViewItemText(NodeHandle treeView,
                                           TreeViewItemId item) const noexcept {
  return impl->widgets.treeViewItemText(impl->tree, treeView, item);
}

void Context::setTreeViewItemText(NodeHandle treeView, TreeViewItemId item,
                                  std::string_view text) {
  impl->widgets.setTreeViewItemText(impl->tree, treeView, item, text);
}


void Context::setTreeViewItemIcon(NodeHandle treeView, TreeViewItemId item,
                                  std::string_view icon, Color color) {
  TreeViewState *state = impl->tree.treeViewState(treeView);
  TreeViewItemSlot *slot = state ? detail::treeViewItem(*state, item) : nullptr;

  if (!slot || (slot->icon == icon && slot->iconColor == color)) {
    return;
  }

  slot->icon.assign(icon.data(), icon.size());
  slot->iconColor = color;
  impl->tree.markPaintDirty(treeView);
}

u64 Context::treeViewItemUserValue(NodeHandle treeView,
                                   TreeViewItemId item) const noexcept {
  return impl->widgets.treeViewItemUserValue(impl->tree, treeView, item);
}

void Context::setTreeViewItemUserValue(NodeHandle treeView, TreeViewItemId item,
                                       u64 value) {
  impl->widgets.setTreeViewItemUserValue(impl->tree, treeView, item, value);
}

bool Context::isTreeViewItemExpanded(NodeHandle treeView,
                                     TreeViewItemId item) const noexcept {
  return impl->widgets.isTreeViewItemExpanded(impl->tree, treeView, item);
}

void Context::setTreeViewItemExpanded(NodeHandle treeView, TreeViewItemId item,
                                      bool expanded) {
  impl->widgets.setTreeViewItemExpanded(impl->tree, treeView, item, expanded);
}

void Context::setTreeViewDragEnabled(NodeHandle treeView, bool enabled) {
  impl->widgets.setTreeViewDragEnabled(
      impl->tree, impl->events, treeView, enabled);
}

void Context::setTreeViewMaxIndentWidth(NodeHandle treeView, f32 maxIndentWidth) {
  impl->widgets.setTreeViewMaxIndentWidth(impl->tree, treeView, maxIndentWidth);
}

f32 Context::treeViewMaxIndentWidth(NodeHandle treeView) const noexcept {
  if (const TreeViewState *state = impl->tree.treeViewState(treeView)) {
    return state->maxIndentWidth;
  }
  return 0.0f;
}

bool Context::pollTreeViewDrop(NodeHandle treeView, TreeViewDrop &out) noexcept {
  UIEvent event;
  if (!impl->events.pollFiltered(event, UIEventType::TreeViewDrop, treeView)) {
    return false;
  }
  out = {event.draggedItem, event.dropTarget, event.dropPosition};
  if (TreeViewState *state = impl->tree.treeViewState(treeView)) {
    state->pendingDrop = false;
  }
  return true;
}

NodeHandle Context::createNodeGraph(NodeHandle parent) {
  if (!impl->tree.isValid(parent)) {
    parent = ensureRoot();
  }
  return impl->widgets.createNodeGraph(impl->tree, impl->styles, parent);
}

GraphNodeId Context::addGraphNode(NodeHandle graph, std::string_view title,
                                  Vec2 position, Color headerColor,
                                  u64 userValue) {
  return impl->widgets.addGraphNode(impl->tree, graph, title, position,
                                    headerColor, userValue);
}

bool Context::removeGraphNode(NodeHandle graph, GraphNodeId nodeId) {
  return impl->widgets.removeGraphNode(impl->tree, graph, nodeId);
}

void Context::clearNodeGraph(NodeHandle graph) {
  impl->widgets.clearNodeGraph(impl->tree, graph);
}

GraphPinId Context::addGraphPin(NodeHandle graph, GraphNodeId nodeId,
                                GraphPinDirection direction,
                                std::string_view label, Color color,
                                u32 typeMask, u64 userValue) {
  return impl->widgets.addGraphPin(impl->tree, graph, nodeId, direction, label,
                                   color, typeMask, userValue);
}

GraphLinkId Context::addGraphLink(NodeHandle graph, GraphPinId fromPin,
                                  GraphPinId toPin) {
  return impl->widgets.addGraphLink(impl->tree, graph, fromPin, toPin);
}

bool Context::removeGraphLink(NodeHandle graph, GraphLinkId linkId) {
  return impl->widgets.removeGraphLink(impl->tree, graph, linkId);
}

void Context::setGraphNodeTitle(NodeHandle graph, GraphNodeId nodeId,
                                std::string_view title) {
  impl->widgets.setGraphNodeTitle(impl->tree, graph, nodeId, title);
}

void Context::setGraphNodePosition(NodeHandle graph, GraphNodeId nodeId,
                                   Vec2 position) {
  impl->widgets.setGraphNodePosition(impl->tree, graph, nodeId, position);
}

void Context::setGraphNodeWidth(NodeHandle graph, GraphNodeId nodeId,
                                f32 width) {
  impl->widgets.setGraphNodeWidth(impl->tree, graph, nodeId, width);
}

void Context::setGraphNodeDeletable(NodeHandle graph, GraphNodeId nodeId,
                                    bool deletable) {
  impl->widgets.setGraphNodeDeletable(impl->tree, graph, nodeId, deletable);
}

void Context::setGraphNodePreviewColor(NodeHandle graph, GraphNodeId nodeId,
                                       Color color) {
  impl->widgets.setGraphNodePreviewColor(impl->tree, graph, nodeId, color);
}

void Context::setGraphNodePreviewTexture(NodeHandle graph, GraphNodeId nodeId,
                                         TextureHandle texture) {
  impl->widgets.setGraphNodePreviewTexture(impl->tree, graph, nodeId, texture);
}

void Context::setGraphNodePreviewText(NodeHandle graph, GraphNodeId nodeId,
                                      std::string_view text) {
  impl->widgets.setGraphNodePreviewText(impl->tree, graph, nodeId, text);
}

void Context::setGraphView(NodeHandle graph, Vec2 pan, f32 zoom) {
  impl->widgets.setGraphView(impl->tree, graph, pan, zoom);
}

void Context::setGraphSelectedNode(NodeHandle graph, GraphNodeId nodeId) {
  impl->widgets.setGraphSelectedNode(impl->tree, graph, nodeId);
}

bool Context::pollGraphEvent(NodeHandle graph, GraphEvent& out) noexcept {
  return impl->widgets.pollGraphEvent(impl->tree, graph, out);
}

void Context::toggleCollapsibleSection(
    NodeHandle handle) {
  impl->widgets.toggleCollapsibleSection(
      impl->tree,
      handle);
}

NodeHandle Context::root() const noexcept { return impl->root; }

void Context::setRoot(NodeHandle handle) noexcept { impl->root = handle; }

NodeHandle Context::ensureRoot() {
  if (!impl->tree.isValid(impl->root)) {
    impl->root = impl->tree.createRoot(NodeType::Root);

    impl->styles.applyDefault(impl->tree, impl->root, NodeType::Root);
  }

  return impl->root;
}

NodeHandle Context::hovered() const noexcept {
  return impl->interaction.state().hovered;
}

NodeHandle Context::active() const noexcept {
  return impl->interaction.state().active;
}

NodeHandle Context::focused() const noexcept {
  return impl->interaction.state().focused;
}

NodeHandle Context::pressed() const noexcept {
  return impl->interaction.state().pressed;
}

NodeHandle Context::released() const noexcept {
  return impl->interaction.state().released;
}

NodeHandle Context::clicked() const noexcept {
  return impl->interaction.state().clicked;
}

bool Context::isHovered(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle) &&
         handle == impl->interaction.state().hovered;
}

bool Context::isActive(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle) &&
         handle == impl->interaction.state().active;
}

bool Context::isFocused(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle) &&
         handle == impl->interaction.state().focused;
}

bool Context::isPressed(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle) &&
         handle == impl->interaction.state().pressed;
}

bool Context::isReleased(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle) &&
         handle == impl->interaction.state().released;
}

bool Context::isClicked(NodeHandle handle) const noexcept {
  return impl->tree.isValid(handle) &&
         handle == impl->interaction.state().clicked;
}

bool Context::isChecked(NodeHandle handle) const noexcept {
  return impl->widgets.isChecked(impl->tree, handle);
}

void Context::setChecked(NodeHandle handle, bool checked) {
  impl->widgets.setChecked(impl->tree, impl->events, handle, checked);
}

void Context::toggleChecked(NodeHandle handle) {
  impl->widgets.toggleChecked(impl->tree, impl->events, handle);
}

f32 Context::sliderValue(NodeHandle handle) const noexcept {
  return impl->widgets.sliderValue(impl->tree, handle);
}

void Context::setSliderValue(NodeHandle handle, f32 value) {
  impl->widgets.setSliderValue(impl->tree, impl->events, handle, value);
}

void Context::setSliderRange(NodeHandle handle, f32 minValue, f32 maxValue) {
  impl->widgets.setSliderRange(impl->tree, impl->events, handle, minValue,
                               maxValue);
}

void Context::setSliderStep(NodeHandle handle, f32 step) {
  impl->widgets.setSliderStep(impl->tree, impl->events, handle, step);
}

f64 Context::numericValue(NodeHandle handle) const noexcept {
  return impl->widgets.numericValue(impl->tree, handle);
}

void Context::setNumericValue(NodeHandle handle, f64 value) {
  impl->widgets.setNumericValue(
      impl->tree, impl->events, handle, value);
}

void Context::setNumericRange(NodeHandle handle, f64 minValue, f64 maxValue) {
  impl->widgets.setNumericRange(
      impl->tree, impl->events, handle, minValue, maxValue);
}

void Context::setNumericStep(NodeHandle handle, f64 step) {
  impl->widgets.setNumericStep(
      impl->tree, handle, step);
}

void Context::setNumericType(NodeHandle handle, NumericInputType type) {
  impl->widgets.setNumericType(
      impl->tree, impl->events, handle, type);
}

void Context::setTextInputCharacterLimit(NodeHandle handle, u32 maxCharacters) {
  impl->widgets.setTextInputCharacterLimit(
      impl->tree,
      handle,
      maxCharacters);
}

u32 Context::textInputCharacterLimit(NodeHandle handle) const noexcept {
  return impl->widgets.textInputCharacterLimit(
      impl->tree,
      handle);
}

void Context::setFocused(NodeHandle handle) {
  impl->interaction.setFocused(impl->tree, impl->widgets,impl->events, handle);
}

void Context::clearFocus() {
  impl->interaction.clearFocus(impl->tree, impl->widgets, impl->events);
}

void Context::setTextureBackend(TextureBackend *backend) noexcept {
  impl->text.setTextureBackend(backend);
  impl->icons.setTextureBackend(backend);
}

bool Context::loadDefaultFont(std::string_view path, u32 pixelSize) {
  return loadFont(FontSlot::Default, path, pixelSize);
}

bool Context::loadFont(FontSlot slot, std::string_view path, u32 pixelSize) {
  const bool loaded = impl->text.loadFont(slot, path, pixelSize);

  if (loaded) {
    impl->menus.close();
    impl->tooltips.reset();
  }

  if (loaded && impl->tree.isValid(impl->root)) {
    impl->tree.markLayoutDirty(impl->root);
    impl->tree.markStyleDirtySubtree(impl->root);
  }

  return loaded;
}

bool Context::loadDefaultIconAtlas(std::string_view path) {
  const bool loaded =
      impl->icons.loadDefault(path);

  if (loaded &&
      impl->tree.isValid(impl->root)) {
    markAllIconsPaintDirty(
        impl->tree,
        impl->root);
  }

  return loaded;
}

bool Context::loadIconAtlas(
    std::string_view path,
    u32 cellSize,
    std::span<const std::string_view> names,
    IconColorMode colorMode) {
  const bool loaded =
      impl->icons.loadAtlas(path, cellSize, names, colorMode);

  if (loaded &&
      impl->tree.isValid(impl->root)) {
    markAllIconsPaintDirty(
        impl->tree,
        impl->root);
  }

  return loaded;
}

bool Context::loadIconAtlas(
    std::string_view path,
    u32 cellSize,
    std::initializer_list<std::string_view> names,
    IconColorMode colorMode) {
  return loadIconAtlas(
      path,
      cellSize,
      std::span<const std::string_view>{names.begin(), names.size()},
      colorMode);
}

bool Context::loadIconDirectory(
    std::string_view directoryPath,
    IconColorMode colorMode) {
  const bool loaded =
      impl->icons.loadDirectory(directoryPath, colorMode);

  if (loaded &&
      impl->tree.isValid(impl->root)) {
    markAllIconsPaintDirty(
        impl->tree,
        impl->root);
  }

  return loaded;
}

bool Context::loadIcon(
    std::string_view name,
    std::string_view path,
    IconColorMode colorMode) {
  if (!impl->icons.loadCustom(name, path, colorMode)) {
    return false;
  }

  markIconPaintDirty(
      impl->tree,
      impl->root,
      name);

  return true;
}

TextureHandle Context::loadTexture(std::string_view path, TextureWrap wrap) {
  return impl->icons.loadTexture(path, wrap);
}

void Context::destroyTexture(TextureHandle handle) noexcept {
  impl->icons.destroyTexture(handle);
}

Font &Context::font() noexcept { return impl->text.font(); }

const Font &Context::font() const noexcept { return impl->text.font(); }


Font &Context::font(FontSlot slot) noexcept { return impl->text.font(slot); }

const Font &Context::font(FontSlot slot) const noexcept {
  return impl->text.font(slot);
}

void Context::setText(NodeHandle handle, std::string_view value) {
  impl->tree.setText(handle, value);
}

std::string_view Context::text(NodeHandle handle) const noexcept {
  return impl->tree.text(handle);
}

void Context::setTextAlign(NodeHandle handle, TextAlign horizontal, TextAlign vertical) {
  impl->tree.setTextAlign(handle, horizontal, vertical);
}


void Context::setFontSlot(NodeHandle handle, FontSlot slot) {
  impl->tree.setFontSlot(handle, slot);
}

void Context::setTextInputPlaceholder(NodeHandle handle,
                                      std::string_view placeholder) {
  impl->widgets.setTextInputPlaceholder(impl->tree, handle, placeholder);
}

std::string_view
Context::textInputPlaceholder(NodeHandle handle) const noexcept {
  return impl->widgets.textInputPlaceholder(impl->tree, handle);
}

void Context::setTextInputReadOnly(NodeHandle handle, bool readOnly) {
  impl->widgets.setTextInputReadOnly(impl->tree, handle, readOnly);
}

bool Context::isTextInputReadOnly(NodeHandle handle) const noexcept {
  return impl->widgets.isTextInputReadOnly(impl->tree, handle);
}

void Context::destroyNode(NodeHandle handle) {
  if (!impl->tree.isValid(handle)) {
    return;
  }

  if (handle == impl->root) {
    impl->root = NodeHandle{};
  }

  NodeHandle ownedContent{};

  if (impl->tree.type(handle) ==
      NodeType::CollapsibleSection) {
    ownedContent =
        impl->widgets.collapsibleSectionContent(
            impl->tree,
            handle);
  }

    const NodeHandle focused =
      impl->interaction.state().focused;

    if (impl->tree.isDescendant(handle, focused) ||
      impl->tree.isDescendant(ownedContent, focused)) {
    impl->interaction.clearFocus(
      impl->tree,
      impl->widgets,
      impl->events);
    }

  if (impl->tree.isValid(ownedContent)) {
    impl->interaction.onNodeDestroyed(
        impl->tree,
        impl->events,
        ownedContent);

    impl->tree.destroy(
        ownedContent);
  }

  impl->interaction.onNodeDestroyed(impl->tree, impl->events, handle);

  impl->tree.destroy(handle);
  impl->tooltips.pruneInvalid(impl->tree);
}

StyleProxy Context::style(NodeHandle handle) noexcept {
  detail::StyleTarget target;
  target.tree = &impl->tree;
  target.handle = handle;

  return StyleProxy{target};
}

StyleProxy Context::defaultStyle(NodeType type) noexcept {
  detail::StyleTarget target;
  target.direct = &impl->styles.defaultVisualStyle(type);

  return StyleProxy{target};
}

LayoutProxy Context::layoutStyle(NodeHandle handle) noexcept {
  detail::LayoutTarget target;
  target.tree = &impl->tree;
  target.handle = handle;

  return LayoutProxy{target};
}

void Context::resetDefaultStyles() noexcept { impl->styles.resetDefaults(); }

} // namespace octogui
