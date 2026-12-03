// CyVitryx - src/widgets/DragAndDrop.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/widgets/DragAndDrop.h"
#include "cyvitryx/render/DrawListBuilder.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Math.h>

namespace cyvitryx {

bool DragDropManager::beginPotentialDrag(WidgetTree& tree, WidgetId source, Vec2 startPos, DragPayload payload) {
    CYV_TRACE_SCOPE("CyVitryx.DragDropManager.beginPotentialDrag");
    const WidgetNode* node = tree.get(source);
    if (!node || !node->draggable) {
        return false;
    }
    if (phase_ != DragPhase::Idle) {
        // Abort the previous drag without mutating the SlotMap (callers such as UiContext keep WidgetNode*
        // across this call): flags only, the ghost is hidden now and destroyed by flushDeferred().
        const bool wasActive = (phase_ == DragPhase::Active);
        if (WidgetNode* src = tree.get(payload_.sourceWidget)) {
            src->state = static_cast<UiStateFlags>(static_cast<u32>(src->state) &
                                                   ~static_cast<u32>(UiStateFlags::Dragging));
            tree.markDirty(payload_.sourceWidget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
        clearTargetFlag(tree);
        if (WidgetNode* g = tree.get(ghostWidget_)) {
            g->inlineStyle.setVisibility(Visibility::Collapsed);
            g->resolvedStyle.visibility = Visibility::Collapsed;
            tree.markDirty(ghostWidget_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Layout | WidgetDirtyFlags::Visual);
            // A ghost only exists after updatePointer(), which flushes first: at most one ghost is ever pending.
            staleGhost_ = ghostWidget_;
        }
        ghostWidget_ = WidgetId::invalid();
        if (wasActive) {
            deferredCancelPayload_ = payload_;
            hasDeferredCancel_ = true;
        }
    }
    phase_ = DragPhase::Pending;
    startPos_ = startPos;
    currentPos_ = startPos;
    payload_ = std::move(payload);
    payload_.sourceWidget = source;
    hoveredTarget_ = WidgetId::invalid();
    hoveredTargetAccepts_ = false;
    return true;
}

void DragDropManager::flushDeferred(WidgetTree& tree) {
    if (staleGhost_.isValid()) {
        const WidgetId ghost = staleGhost_;
        staleGhost_ = WidgetId::invalid();
        if (tree.isAlive(ghost)) {
            tree.destroyWidget(ghost).ignore();
        }
    }
    if (hasDeferredCancel_) {
        hasDeferredCancel_ = false;
        const DragPayload cancelled = std::move(deferredCancelPayload_);
        deferredCancelPayload_ = DragPayload{};
        if (callbacks_.onCancel) {
            callbacks_.onCancel(cancelled);
        }
    }
}

void DragDropManager::hitTestRecursive(const WidgetTree& tree, WidgetId id, Vec2 pos, const UiAffine2D& parentWorld,
                                       WidgetId& best, u16& bestLayer, i32& bestZ) const noexcept {
    const WidgetNode* n = tree.get(id);
    if (!n || n->resolvedStyle.visibility == Visibility::Collapsed) {
        return; // Collapsed is not propagated to descendants: prune the whole subtree here
    }
    // Same world-transform convention as DrawListBuilder / EditorApi: test the pointer in this widget's layout space.
    const UiAffine2D world = UiAffine2D::compose(parentWorld, UiAffine2D::fromWidget(n->transform, n->layoutRect));
    Vec2 local{};
    const bool inside = world.inverseApply(pos, local) && n->layoutRect.contains(local);
    // A clipping widget hides every descendant outside its own (transformed) rect: prune the subtree.
    if (n->clipChildren && !inside) {
        return;
    }
    if (inside && n->dropTarget && n->id != ghostWidget_ && n->id != payload_.sourceWidget &&
        n->resolvedStyle.visibility == Visibility::Visible && n->hitTestVisible) {
        const u16 l = static_cast<u16>(n->layer);
        if (!best.isValid() || l > bestLayer || (l == bestLayer && n->zOrder >= bestZ)) {
            best = n->id;
            bestLayer = l;
            bestZ = n->zOrder;
        }
    }
    for (usize i = 0; i < n->children.size(); ++i) {
        hitTestRecursive(tree, n->children[i], pos, world, best, bestLayer, bestZ);
    }
}

WidgetId DragDropManager::hitTestDropTarget(const WidgetTree& tree, Vec2 pos) const noexcept {
    WidgetId best{};
    u16 bestLayer = 0;
    i32 bestZ = -2147483647;
    hitTestRecursive(tree, tree.root(), pos, UiAffine2D::identity(), best, bestLayer, bestZ);
    return best;
}

void DragDropManager::clearTargetFlag(WidgetTree& tree) {
    if (WidgetNode* prev = tree.get(hoveredTarget_)) {
        prev->state = static_cast<UiStateFlags>(static_cast<u32>(prev->state) &
                                                ~static_cast<u32>(UiStateFlags::DropTarget));
        tree.markDirty(hoveredTarget_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    }
    hoveredTarget_ = WidgetId::invalid();
    hoveredTargetAccepts_ = false;
}

void DragDropManager::destroyGhost(WidgetTree& tree) {
    if (ghostWidget_.isValid() && tree.isAlive(ghostWidget_)) {
        tree.destroyWidget(ghostWidget_).ignore();
    }
    ghostWidget_ = WidgetId::invalid();
}

void DragDropManager::updatePointer(WidgetTree& tree, Vec2 pointerPos) {
    flushDeferred(tree);
    if (phase_ == DragPhase::Idle) {
        return;
    }
    currentPos_ = pointerPos;

    if (phase_ == DragPhase::Pending) {
        const Vec2 d = pointerPos - startPos_;
        const f32 distSq = d.x * d.x + d.y * d.y;
        if (distSq < thresholdPx_ * thresholdPx_) {
            return;
        }
        // Promote Pending -> Active drag
        phase_ = DragPhase::Active;
        if (WidgetNode* src = tree.get(payload_.sourceWidget)) {
            src->state |= UiStateFlags::Dragging;
            tree.markDirty(payload_.sourceWidget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
        }
        // Create floating Ghost preview widget on DragGhost layer
        ghostWidget_ = tree.createWidget(WidgetKind::Panel, "DragGhost", tree.root());
        if (WidgetNode* g = tree.get(ghostWidget_)) {
            g->layer = UiLayer::DragGhost;
            g->hitTestVisible = false;
            g->payload.text = payload_.label;
            g->payload.textureId = payload_.icon;
            g->inlineStyle.setOpacity(0.8f)
                .setBackground({0.12f, 0.18f, 0.28f, 0.9f})
                .setBorder(1.5f, {0.2f, 0.8f, 1.0f, 1.0f})
                .setCornerRadii(CornerRadii::all(6.0f));
            g->layout.width = Length::px(72.0f);
            g->layout.height = Length::px(72.0f);
            g->layout.anchor = AnchorProps::topLeft(pointerPos.x - 36.0f, pointerPos.y - 36.0f);
            g->layoutRect = {pointerPos.x - 36.0f, pointerPos.y - 36.0f, 72.0f, 72.0f};
        }
    }

    // Update Ghost position
    if (WidgetNode* g = tree.get(ghostWidget_)) {
        g->layout.anchor = AnchorProps::topLeft(pointerPos.x - 36.0f, pointerPos.y - 36.0f);
        g->layoutRect.x = pointerPos.x - 36.0f;
        g->layoutRect.y = pointerPos.y - 36.0f;
        tree.markDirty(ghostWidget_, WidgetDirtyFlags::Visual);
    }

    // Hit-test drop targets
    const WidgetId target = hitTestDropTarget(tree, pointerPos);
    if (target != hoveredTarget_) {
        clearTargetFlag(tree);
        hoveredTarget_ = target;
        if (hoveredTarget_.isValid()) {
            hoveredTargetAccepts_ = callbacks_.canDrop ? callbacks_.canDrop(payload_, hoveredTarget_) : true;
            if (hoveredTargetAccepts_) {
                if (WidgetNode* tn = tree.get(hoveredTarget_)) {
                    tn->state |= UiStateFlags::DropTarget;
                    tree.markDirty(hoveredTarget_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
                }
            }
        }
    }
}

bool DragDropManager::commitDrop(WidgetTree& tree) {
    CYV_TRACE_SCOPE("CyVitryx.DragDropManager.commitDrop");
    flushDeferred(tree);
    if (phase_ != DragPhase::Active) {
        cancel(tree);
        return false;
    }

    bool accepted = false;
    if (hoveredTarget_.isValid() && hoveredTargetAccepts_) {
        accepted = callbacks_.onDrop ? callbacks_.onDrop(payload_, hoveredTarget_) : true;
    }

    const DragPayload finishedPayload = payload_;
    if (WidgetNode* src = tree.get(payload_.sourceWidget)) {
        src->state = static_cast<UiStateFlags>(static_cast<u32>(src->state) &
                                               ~static_cast<u32>(UiStateFlags::Dragging));
        tree.markDirty(payload_.sourceWidget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    }
    clearTargetFlag(tree);
    destroyGhost(tree);
    phase_ = DragPhase::Idle;
    payload_ = DragPayload{};

    if (!accepted && callbacks_.onCancel) {
        callbacks_.onCancel(finishedPayload);
    }
    return accepted;
}

void DragDropManager::cancel(WidgetTree& tree) {
    CYV_TRACE_SCOPE("CyVitryx.DragDropManager.cancel");
    flushDeferred(tree);
    if (phase_ == DragPhase::Idle) {
        return;
    }
    const bool wasActive = (phase_ == DragPhase::Active);
    const DragPayload cancelledPayload = payload_;
    if (WidgetNode* src = tree.get(payload_.sourceWidget)) {
        src->state = static_cast<UiStateFlags>(static_cast<u32>(src->state) &
                                               ~static_cast<u32>(UiStateFlags::Dragging));
        tree.markDirty(payload_.sourceWidget, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    }
    clearTargetFlag(tree);
    destroyGhost(tree);
    phase_ = DragPhase::Idle;
    payload_ = DragPayload{};

    if (wasActive && callbacks_.onCancel) {
        callbacks_.onCancel(cancelledPayload);
    }
}

} // namespace cyvitryx
