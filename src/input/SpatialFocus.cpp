// CyVitryx - src/input/SpatialFocus.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/input/SpatialFocus.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <limits>

namespace cyvitryx {

SpatialFocusManager::SpatialFocusManager() { focusCandidates_.reserve(128); }

bool SpatialFocusManager::isWidgetFocusable(const WidgetNode& n) const noexcept {
    return n.focusable && n.resolvedStyle.visibility == Visibility::Visible &&
           !cysokl::hasAny(n.state, UiStateFlags::Disabled) && !n.layoutRect.isEmpty();
}

bool SpatialFocusManager::setFocus(WidgetTree& tree, WidgetId widget) noexcept {
    if (widget == focused_) {
        return widget.isValid();
    }
    WidgetNode* next = tree.get(widget);
    if (!next || !isWidgetFocusable(*next)) {
        return false;
    }
    if (WidgetNode* prev = tree.get(focused_)) {
        prev->state = static_cast<UiStateFlags>(static_cast<u32>(prev->state) & ~static_cast<u32>(UiStateFlags::Focused));
        tree.markDirty(focused_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    }
    focused_ = widget;
    next->state |= UiStateFlags::Focused;
    tree.markDirty(focused_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);

    if (!ringInitialized_) {
        ringRect_ = next->layoutRect;
        ringPosVel_ = {0.0f, 0.0f};
        ringSizeVel_ = {0.0f, 0.0f};
        ringInitialized_ = true;
    }
    return true;
}

void SpatialFocusManager::clearFocus(WidgetTree& tree) noexcept {
    if (WidgetNode* prev = tree.get(focused_)) {
        prev->state = static_cast<UiStateFlags>(static_cast<u32>(prev->state) & ~static_cast<u32>(UiStateFlags::Focused));
        tree.markDirty(focused_, WidgetDirtyFlags::Style | WidgetDirtyFlags::Visual);
    }
    focused_ = WidgetId::invalid();
}

void SpatialFocusManager::setExplicitNeighbor(WidgetId from, UiNavDirection dir, WidgetId to) {
    std::array<WidgetId, 4>* arr = explicitNeighbors_.find(from);
    if (!arr) {
        std::array<WidgetId, 4> init{};
        explicitNeighbors_.insert(from, init);
        arr = explicitNeighbors_.find(from);
    }
    if (arr) {
        (*arr)[static_cast<usize>(dir)] = to;
    }
}

void SpatialFocusManager::collectFocusable(const WidgetTree& tree, WidgetId root, std::vector<WidgetId>& out) const {
    out.clear();
    const WidgetId start = tree.isAlive(root) ? root : tree.root();
    tree.traversePreOrder(start, [&](const WidgetNode& n) {
        if (isWidgetFocusable(n)) {
            out.push_back(n.id);
        }
    });
}

WidgetId SpatialFocusManager::navigate(WidgetTree& tree, UiNavDirection dir) {
    // Check explicit neighbor override first
    if (focused_.isValid()) {
        if (const auto* arr = explicitNeighbors_.find(focused_)) {
            const WidgetId target = (*arr)[static_cast<usize>(dir)];
            if (target.isValid() && setFocus(tree, target)) {
                return focused_;
            }
        }
    }

    collectFocusable(tree, scopeRoot_, focusCandidates_);
    if (focusCandidates_.empty()) {
        return WidgetId::invalid();
    }

    const WidgetNode* current = tree.get(focused_);
    if (!current || !isWidgetFocusable(*current)) {
        setFocus(tree, focusCandidates_.front());
        return focused_;
    }

    Vec2 dirVec{0.0f, 0.0f};
    switch (dir) {
    case UiNavDirection::Up: dirVec = {0.0f, -1.0f}; break;
    case UiNavDirection::Down: dirVec = {0.0f, 1.0f}; break;
    case UiNavDirection::Left: dirVec = {-1.0f, 0.0f}; break;
    case UiNavDirection::Right: dirVec = {1.0f, 0.0f}; break;
    }

    const Vec2 origin = current->layoutRect.center();
    WidgetId bestId{};
    f32 bestScore = std::numeric_limits<f32>::max();

    for (WidgetId cid : focusCandidates_) {
        if (cid == focused_) continue;
        const WidgetNode* cand = tree.get(cid);
        if (!cand) continue;

        const Vec2 c = cand->layoutRect.center();
        const Vec2 delta = c - origin;
        const f32 along = delta.x * dirVec.x + delta.y * dirVec.y;
        if (along <= 1.0f) {
            continue; // strictly in the desired half-plane
        }
        // Perpendicular distance (strongly penalize off-axis items, but still allow irregular grids)
        const f32 perp = cyskalyr::abs(delta.x * dirVec.y - delta.y * dirVec.x);
        // Check overlap along perpendicular axis to give a strong bonus to aligned neighbors
        f32 overlapBonus = 1.0f;
        if (dir == UiNavDirection::Left || dir == UiNavDirection::Right) {
            if (cand->layoutRect.bottom() > current->layoutRect.top() &&
                cand->layoutRect.top() < current->layoutRect.bottom()) {
                overlapBonus = 0.35f;
            }
        } else {
            if (cand->layoutRect.right() > current->layoutRect.left() &&
                cand->layoutRect.left() < current->layoutRect.right()) {
                overlapBonus = 0.35f;
            }
        }

        // Reject targets wildly outside a ~70 deg cone unless no closer match exists
        const f32 score = along + perp * (2.5f * overlapBonus);
        if (score < bestScore) {
            bestScore = score;
            bestId = cid;
        }
    }

    if (bestId.isValid()) {
        setFocus(tree, bestId);
    }
    return focused_;
}

WidgetId SpatialFocusManager::cycleFocus(WidgetTree& tree, bool reverse) {
    collectFocusable(tree, scopeRoot_, focusCandidates_);
    if (focusCandidates_.empty()) {
        return WidgetId::invalid();
    }
    usize curIdx = focusCandidates_.size();
    for (usize i = 0; i < focusCandidates_.size(); ++i) {
        if (focusCandidates_[i] == focused_) {
            curIdx = i;
            break;
        }
    }
    usize nextIdx = 0;
    if (curIdx == focusCandidates_.size()) {
        nextIdx = reverse ? (focusCandidates_.size() - 1) : 0;
    } else if (reverse) {
        nextIdx = (curIdx == 0) ? (focusCandidates_.size() - 1) : (curIdx - 1);
    } else {
        nextIdx = (curIdx + 1) % focusCandidates_.size();
    }
    setFocus(tree, focusCandidates_[nextIdx]);
    return focused_;
}

WidgetId SpatialFocusManager::handleStick(WidgetTree& tree, Vec2 stick, f32 dt) {
    if (stickCooldown_ > 0.0f) {
        stickCooldown_ -= dt;
    }
    const f32 ax = cyskalyr::abs(stick.x);
    const f32 ay = cyskalyr::abs(stick.y);
    if (ax < stickDeadzone_ && ay < stickDeadzone_) {
        stickCooldown_ = 0.0f;
        return focused_;
    }
    if (stickCooldown_ > 0.0f) {
        return focused_;
    }
    stickCooldown_ = 0.22f;
    if (ax >= ay) {
        return navigate(tree, stick.x > 0.0f ? UiNavDirection::Right : UiNavDirection::Left);
    }
    return navigate(tree, stick.y > 0.0f ? UiNavDirection::Down : UiNavDirection::Up);
}

void SpatialFocusManager::tickFocusRing(f32 dt, const WidgetTree& tree) noexcept {
    const WidgetNode* node = tree.get(focused_);
    if (!node || !isWidgetFocusable(*node)) {
        return;
    }
    const Rect2f target = node->layoutRect;
    if (!ringInitialized_) {
        ringRect_ = target;
        ringInitialized_ = true;
        return;
    }
    Vec2 pos{ringRect_.x, ringRect_.y};
    Vec2 sz{ringRect_.width, ringRect_.height};
    (void)ringSpring_.stepVec2(pos, ringPosVel_, {target.x, target.y}, dt);
    (void)ringSpring_.stepVec2(sz, ringSizeVel_, {target.width, target.height}, dt);
    ringRect_ = {pos.x, pos.y, sz.x, sz.y};
}

} // namespace cyvitryx
