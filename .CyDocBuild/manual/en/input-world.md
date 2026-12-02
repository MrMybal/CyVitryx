---
id: input-world
title: Input and world-space panels
description: Route host events and map a 3D pointing ray to logical interface coordinates.
section: Integration
order: 70
revision: 1
previous: documents
next: rendering
---

## Route input {#input}

Translate platform events into `UiInputEvent` and pass them to `UiContext::pushInput`. Pointer coordinates must use the same logical display space as layout. Forward keyboard/text/IME and gamepad information from the host, then advance the UI once per frame.

Connect `UiContextCallbacks` through `setCallbacks` for clicks, value changes, toggles and text changes. Use `SpatialFocusManager` for directional focus and `IPromptProvider` to resolve action prompts. The default provider is available; a platform-specific provider can supply your own mappings without introducing a hard CyPylor dependency.

Set interactive/focusable state on the intended controls. For typed drag and drop, configure `DragDropManager` callbacks to accept compatible payloads and update the underlying model after a successful drop. Recycled virtual cells still need current item identities.

## Place a panel in the world {#world}

`WorldSpacePanelDesc` combines a world pose, physical size, logical pixel size, sidedness and interaction distance. Physical dimensions and world positions use centimeters. The panel convention is +X forward/normal, +Y right/+U and +Z up/−V, in a left-handed system. UV `(0,0)` is the top-left corner.

Use `raycastWorld` for a double-precision world ray. Use `raycastCameraRelative` with the camera origin for a float ray near a floating origin. A successful `WorldUiRayHit` contains UVs, logical pixel coordinates, distance and geometric information.

Convert a valid hit with `WorldSpacePanel::makePointerEvent`, then feed the event to the panel's UI context. Use the same logical resolution in the panel description and UI display metrics; otherwise picking and drawing disagree.

## Keep picking and rendering aligned {#alignment}

`cameraRelativeModelMatrix` provides the transform for the host renderer, and `uvToWorldPoint` maps a logical surface point back to world coordinates. Keep camera origins, units and panel poses consistent across picking and drawing. Raycast support alone does not display a 3D panel; connect a [rendering backend](doc:rendering).
