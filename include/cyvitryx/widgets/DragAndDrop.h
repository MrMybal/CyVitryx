// CyVitryx - widgets/DragAndDrop.h
// Typed Drag-and-Drop controller with threshold detection, DropTarget validation, Ghost preview, and cancel.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/widgets/Widget.h"

#include <functional>
#include <string>

namespace cyvitryx {

struct DragPayload {
    Name payloadType{};
    u64 itemId = 0;
    i64 userData = 0;
    std::string label;
    TextureId icon{};
    WidgetId sourceWidget{};
};

enum class DragPhase : u8 {
    Idle = 0,
    Pending = 1, // pointer down on draggable, waiting to cross threshold
    Active = 2,  // actively dragging with ghost preview
};

struct DragDropCallbacks {
    std::function<bool(const DragPayload& payload, WidgetId target)> canDrop;
    std::function<bool(const DragPayload& payload, WidgetId target)> onDrop;
    std::function<void(const DragPayload& payload)> onCancel;
};

class DragDropManager {
public:
    void setDragThreshold(f32 pixels) noexcept { thresholdPx_ = pixels; }
    void setCallbacks(DragDropCallbacks callbacks) { callbacks_ = std::move(callbacks); }

    // Begins a potential drag from `source` at `startPos`.
    bool beginPotentialDrag(WidgetTree& tree, WidgetId source, Vec2 startPos, DragPayload payload);

    // Updates pointer position; transitions Pending -> Active once threshold is crossed,
    // updates Ghost widget position, and hit-tests valid DropTarget widgets.
    void updatePointer(WidgetTree& tree, Vec2 pointerPos);

    // Attempts to drop on current hovered valid DropTarget; returns true if accepted.
    bool commitDrop(WidgetTree& tree);

    // Cancels any pending or active drag and cleans up Ghost & flags.
    void cancel(WidgetTree& tree);

    [[nodiscard]] DragPhase phase() const noexcept { return phase_; }
    [[nodiscard]] bool isDragging() const noexcept { return phase_ == DragPhase::Active; }
    [[nodiscard]] const DragPayload& payload() const noexcept { return payload_; }
    [[nodiscard]] WidgetId hoveredTarget() const noexcept { return hoveredTarget_; }
    [[nodiscard]] bool hoveredTargetAccepts() const noexcept { return hoveredTargetAccepts_; }
    [[nodiscard]] WidgetId ghostWidget() const noexcept { return ghostWidget_; }
    [[nodiscard]] Vec2 pointerPosition() const noexcept { return currentPos_; }

private:
    [[nodiscard]] WidgetId hitTestDropTarget(const WidgetTree& tree, Vec2 pos) const noexcept;
    void destroyGhost(WidgetTree& tree);
    void clearTargetFlag(WidgetTree& tree);

    DragPhase phase_ = DragPhase::Idle;
    f32 thresholdPx_ = 6.0f;
    Vec2 startPos_{0.0f, 0.0f};
    Vec2 currentPos_{0.0f, 0.0f};
    DragPayload payload_{};
    WidgetId hoveredTarget_{};
    bool hoveredTargetAccepts_ = false;
    WidgetId ghostWidget_{};
    DragDropCallbacks callbacks_{};
};

} // namespace cyvitryx
