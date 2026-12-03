// CyVitryx - src/input/SpatialFocus.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/input/SpatialFocus.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <limits>

namespace cyvitryx {

SpatialFocusManager::SpatialFocusManager() { focusCandidates_.reserve(128); }

namespace {
// Half-aperture of the navigation cone (70 degrees total): tan(35 deg).
constexpr f32 kNavConeTan = 0.70020754f;
} // namespace

bool SpatialFocusManager::isWidgetFocusable(const WidgetNode& n) const noexcept {
    return n.focusable && n.resolvedStyle.visibility == Visibility::Visible &&
           !cysokl::hasAny(n.state, UiStateFlags::Disabled) && !n.layoutRect.isEmpty();
}

bool SpatialFocusManager::isFocusableInTree(const WidgetTree& tree, WidgetId widget) const noexcept {
    const WidgetNode* n = tree.get(widget);
    // Collapsed is not propagated to descendants: a widget inside a closed modal / hidden tab keeps its own
    // Visible style and its last layoutRect, so the ancestor chain must be checked as well.
    return n && isWidgetFocusable(*n) && !tree.isCollapsedInHierarchy(widget);
}

bool SpatialFocusManager::focusedIsStale(const WidgetTree& tree) const noexcept {
    return focused_.isValid() && !isFocusableInTree(tree, focused_);
}

bool SpatialFocusManager::validateFocus(WidgetTree& tree) noexcept {
    if (!focusedIsStale(tree)) {
        return false;
    }
    clearFocus(tree);
    ringInitialized_ = false;
    ringPosVel_ = {0.0f, 0.0f};
    ringSizeVel_ = {0.0f, 0.0f};
    return true;
}

bool SpatialFocusManager::setFocus(WidgetTree& tree, WidgetId widget) noexcept {
    if (widget == focused_ && widget.isValid() && isFocusableInTree(tree, widget)) {
        return true;
    }
    if (!isFocusableInTree(tree, widget)) {
        return false;
    }
    WidgetNode* next = tree.get(widget);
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

void SpatialFocusManager::collectFocusableRecursive(const WidgetTree& tree, WidgetId id,
                                                    std::vector<WidgetId>& out) const {
    const WidgetNode* n = tree.get(id);
    if (!n || n->resolvedStyle.visibility == Visibility::Collapsed) {
        return; // prune the whole Collapsed subtree
    }
    if (isWidgetFocusable(*n)) {
        out.push_back(n->id);
    }
    for (usize i = 0; i < n->children.size(); ++i) {
        collectFocusableRecursive(tree, n->children[i], out);
    }
}

void SpatialFocusManager::collectFocusable(const WidgetTree& tree, WidgetId root, std::vector<WidgetId>& out) const {
    out.clear();
    const WidgetId start = tree.isAlive(root) ? root : tree.root();
    if (tree.isCollapsedInHierarchy(start)) {
        return; // the scope itself is collapsed (e.g. closed modal)
    }
    collectFocusableRecursive(tree, start, out);
}

WidgetId SpatialFocusManager::navigate(WidgetTree& tree, UiNavDirection dir) {
    CYV_TRACE_SCOPE("CyVitryx.SpatialFocusManager.navigate");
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
    if (!current || !isFocusableInTree(tree, focused_)) {
        validateFocus(tree);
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
    const Rect2f currentRect = current->layoutRect;
    WidgetId bestId{};
    f32 bestScore = std::numeric_limits<f32>::max();
    WidgetId fallbackId{};
    f32 fallbackScore = std::numeric_limits<f32>::max();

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
            if (cand->layoutRect.bottom() > currentRect.top() && cand->layoutRect.top() < currentRect.bottom()) {
                overlapBonus = 0.35f;
            }
        } else {
            if (cand->layoutRect.right() > currentRect.left() && cand->layoutRect.left() < currentRect.right()) {
                overlapBonus = 0.35f;
            }
        }

        const f32 score = along + perp * (2.5f * overlapBonus);
        // ~70 deg cone: aligned neighbours (perpendicular overlap) or within +/-35 deg of the direction.
        // Targets outside the cone are only used when nothing lies inside it.
        const bool inCone = (overlapBonus < 1.0f) || (perp <= along * kNavConeTan);
        if (inCone) {
            if (score < bestScore) {
                bestScore = score;
                bestId = cid;
            }
        } else if (score < fallbackScore) {
            fallbackScore = score;
            fallbackId = cid;
        }
    }

    if (!bestId.isValid()) {
        bestId = fallbackId;
    }
    if (bestId.isValid()) {
        setFocus(tree, bestId);
    }
    return focused_;
}

WidgetId SpatialFocusManager::cycleFocus(WidgetTree& tree, bool reverse) {
    CYV_TRACE_SCOPE("CyVitryx.SpatialFocusManager.cycleFocus");
    validateFocus(tree);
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

void SpatialFocusManager::stepRing(f32 dt, const Rect2f& target) noexcept {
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

void SpatialFocusManager::tickFocusRing(f32 dt, WidgetTree& tree) noexcept {
    if (validateFocus(tree)) {
        return;
    }
    if (const WidgetNode* node = tree.get(focused_)) {
        stepRing(dt, node->layoutRect);
    }
}

void SpatialFocusManager::tickFocusRing(f32 dt, const WidgetTree& tree) noexcept {
    if (focusedIsStale(tree)) {
        // Cannot clear the widget's Focused flag through a const tree; drop focus and hide the ring.
        focused_ = WidgetId::invalid();
        ringInitialized_ = false;
        ringPosVel_ = {0.0f, 0.0f};
        ringSizeVel_ = {0.0f, 0.0f};
        return;
    }
    if (const WidgetNode* node = tree.get(focused_)) {
        stepRing(dt, node->layoutRect);
    }
}

} // namespace cyvitryx
