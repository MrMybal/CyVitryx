// CyVitryx - widgets/Controls.h
// Complete suite of UI controls: Text, RichText, Image, NineSlice, VectorShape, Button, Toggle,
// Slider, ProgressBar, RadialGauge, TextInput (+IME), Dropdown, ViewportWidget.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/widgets/Widget.h"

#include <string_view>

namespace cyvitryx::widgets {

WidgetId createText(WidgetTree& tree, WidgetId parent, std::string_view text, f32 fontSize = 16.0f,
                    std::string_view name = "Text");
WidgetId createRichText(WidgetTree& tree, WidgetId parent, std::string_view markup, f32 fontSize = 16.0f,
                        std::string_view name = "RichText");
WidgetId createImage(WidgetTree& tree, WidgetId parent, TextureId tex, Rect2f uv = {0, 0, 1, 1},
                     std::string_view name = "Image");
WidgetId createNineSlice(WidgetTree& tree, WidgetId parent, TextureId tex, Edges borders,
                         std::string_view name = "NineSlice");
WidgetId createVectorShape(WidgetTree& tree, WidgetId parent, u32 shapeType = 0, std::string_view name = "VectorShape");
WidgetId createButton(WidgetTree& tree, WidgetId parent, std::string_view label, std::string_view name = "Button");
WidgetId createToggle(WidgetTree& tree, WidgetId parent, bool initialChecked = false, std::string_view label = {},
                      std::string_view name = "Toggle");
WidgetId createSlider(WidgetTree& tree, WidgetId parent, f32 minVal, f32 maxVal, f32 initialVal, f32 step = 0.0f,
                      std::string_view name = "Slider");
WidgetId createProgressBar(WidgetTree& tree, WidgetId parent, f32 initialRatio = 0.0f,
                           std::string_view name = "ProgressBar");
WidgetId createRadialGauge(WidgetTree& tree, WidgetId parent, f32 initialRatio = 0.0f, f32 ringThickness = 12.0f,
                           std::string_view name = "RadialGauge");
WidgetId createTextInput(WidgetTree& tree, WidgetId parent, std::string_view placeholder = {},
                         std::string_view name = "TextInput");
WidgetId createDropdown(WidgetTree& tree, WidgetId parent, std::string_view name = "Dropdown");
WidgetId createViewportWidget(WidgetTree& tree, WidgetId parent, u32 viewportId, u32 textureSlot = 0,
                              std::string_view name = "ViewportWidget");

// Control state mutation helpers
void setText(WidgetTree& tree, WidgetId id, std::string_view text);
void setToggleChecked(WidgetTree& tree, WidgetId id, bool checked) noexcept;
bool toggleFlip(WidgetTree& tree, WidgetId id) noexcept;

void setSliderValue(WidgetTree& tree, WidgetId id, f32 value) noexcept;
void setSliderFromNormalized(WidgetTree& tree, WidgetId id, f32 t01) noexcept;
[[nodiscard]] f32 sliderNormalizedValue(const WidgetTree& tree, WidgetId id) noexcept;

void setProgress(WidgetTree& tree, WidgetId id, f32 ratio01) noexcept;

// TextInput editing & IME composition
// Cursor / selection are byte offsets kept on UTF-8 boundaries and re-clamped by every edit function, so text
// replaced through setText (or directly in the payload) can never leave them out of range.
// payload.maxLength (0 = unlimited) counts codepoints, and insertion never truncates inside a UTF-8 sequence.
void textInputInsertUtf8(WidgetTree& tree, WidgetId id, std::string_view utf8);
void textInputBackspace(WidgetTree& tree, WidgetId id);
void textInputDelete(WidgetTree& tree, WidgetId id);
void textInputSetCursor(WidgetTree& tree, WidgetId id, u32 byteOffset) noexcept;
void textInputSelectAll(WidgetTree& tree, WidgetId id) noexcept;

// Dropdown manipulation
void dropdownAddOption(WidgetTree& tree, WidgetId id, std::string_view label);
void dropdownSetSelected(WidgetTree& tree, WidgetId id, i32 index) noexcept;
void dropdownSetOpen(WidgetTree& tree, WidgetId id, bool open) noexcept;

} // namespace cyvitryx::widgets
