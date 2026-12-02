// CyVitryx - src/render/DrawListBuilder.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/render/DrawListBuilder.h"
#include "cyvitryx/text/FontAtlas.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <algorithm>

namespace cyvitryx {

DrawListBuilder::DrawListBuilder() { items_.reserve(512); }

static gpu::float4 toGpuColor(Color c, f32 opacity) noexcept {
    return {c.r, c.g, c.b, c.a * opacity};
}

static void fillTransform(const Transform2D& t, gpu::GpuUiPrimitive& p) noexcept {
    if (t.isIdentity()) {
        p.transform0 = {1.0f, 0.0f, 0.0f, 1.0f};
        p.transform1 = {t.pivot.x, t.pivot.y, 0.0f, 0.0f};
        return;
    }
    const f32 c = cyskalyr::cos(t.rotationRad);
    const f32 s = cyskalyr::sin(t.rotationRad);
    p.transform0 = {c * t.scale.x, -s * t.scale.y, s * t.scale.x, c * t.scale.y};
    p.transform1 = {t.pivot.x, t.pivot.y, t.translation.x, t.translation.y};
}

void DrawListBuilder::build(const WidgetTree& tree, const DrawBuildContext& ctx, UiDrawList& outList) {
    outList.clear();
    items_.clear();

    const f32 vw = ctx.metrics.viewportWidth > 0.0f ? ctx.metrics.viewportWidth : 1.0f;
    const f32 vh = ctx.metrics.viewportHeight > 0.0f ? ctx.metrics.viewportHeight : 1.0f;
    outList.frameUniforms.viewport = {vw, vh, 1.0f / vw, 1.0f / vh};
    outList.frameUniforms.timeAndDpi = {ctx.elapsedTime, ctx.deltaTime, ctx.metrics.dpiScale, ctx.hdrPeakNits};
    outList.frameUniforms.accessibility = {static_cast<u32>(ctx.colorblindMode), ctx.highContrast ? 1u : 0u,
                                           ctx.reducedMotion ? 1u : 0u, ctx.frameIndex};
    outList.frameUniforms.safeArea = {ctx.metrics.safeArea.left, ctx.metrics.safeArea.top, ctx.metrics.safeArea.right,
                                      ctx.metrics.safeArea.bottom};

    collectRecursive(tree, tree.root(), gpu::CYV_INVALID_INDEX, outList);

    // Sort strictly by (layer, zOrder, treeOrder) — std::sort on contiguous POD array allocates 0 bytes!
    std::sort(items_.begin(), items_.end(), [](const DrawItemRef& a, const DrawItemRef& b) {
        if (a.layer != b.layer) return a.layer < b.layer;
        if (a.zOrder != b.zOrder) return a.zOrder < b.zOrder;
        return a.treeOrder < b.treeOrder;
    });

    for (const DrawItemRef& ref : items_) {
        if (const WidgetNode* node = tree.get(ref.id)) {
            emitWidget(*node, ref.clipIndex, ctx, outList);
        }
    }
}

void DrawListBuilder::collectRecursive(const WidgetTree& tree, WidgetId id, u32 activeClipIndex, UiDrawList& outList) {
    const WidgetNode* node = tree.get(id);
    if (!node || node->resolvedStyle.visibility == Visibility::Collapsed) {
        return;
    }

    u32 myClip = activeClipIndex;
    if (node->clipChildren) {
        myClip = static_cast<u32>(outList.clipRects.size());
        gpu::GpuUiClipRect clip{};
        clip.rect = {node->clipRect.x, node->clipRect.y, node->clipRect.width, node->clipRect.height};
        clip.cornerRadii = {node->resolvedStyle.cornerRadii.topLeft, node->resolvedStyle.cornerRadii.topRight,
                            node->resolvedStyle.cornerRadii.bottomRight, node->resolvedStyle.cornerRadii.bottomLeft};
        outList.clipRects.push_back(clip);
    }

    if (node->resolvedStyle.visibility == Visibility::Visible && node->computedOpacity > 1e-4f) {
        DrawItemRef ref{};
        ref.id = id;
        ref.layer = static_cast<u16>(node->layer);
        ref.zOrder = node->zOrder;
        ref.treeOrder = static_cast<u32>(items_.size());
        ref.clipIndex = activeClipIndex;
        items_.push_back(ref);
    }

    for (usize i = 0; i < node->children.size(); ++i) {
        collectRecursive(tree, node->children[i], myClip, outList);
    }
}

void DrawListBuilder::pushPrimitive(const gpu::GpuUiPrimitive& prim, UiLayer layer, bool isBackdrop, u32 backdropIdx,
                                    UiDrawList& outList) {
    const u32 primIndex = static_cast<u32>(outList.primitives.size());
    outList.primitives.push_back(prim);

    if (!isBackdrop && !outList.batches.empty()) {
        UiDrawBatch& last = outList.batches.back();
        if (!last.requiresBackdropPass && last.layer == layer && last.clipRectIndex == prim.meta0.y &&
            last.materialIndex == prim.meta0.z && last.textureOrFontIndex == prim.meta0.w) {
            ++last.primitiveCount;
            return;
        }
    }

    UiDrawBatch batch{};
    batch.firstPrimitive = primIndex;
    batch.primitiveCount = 1;
    batch.clipRectIndex = prim.meta0.y;
    batch.materialIndex = prim.meta0.z;
    batch.textureOrFontIndex = prim.meta0.w;
    batch.layer = layer;
    batch.requiresBackdropPass = isBackdrop;
    batch.backdropPassIndex = backdropIdx;
    outList.batches.push_back(batch);
}

void DrawListBuilder::emitWidget(const WidgetNode& node, u32 clipIndex, const DrawBuildContext& ctx,
                                 UiDrawList& outList) {
    if (node.layoutRect.isEmpty()) {
        return;
    }
    const ResolvedStyle& st = node.resolvedStyle;
    const f32 alpha = node.computedOpacity;

    // Pack custom or built-in Slang UiMaterial if attached
    u32 materialIdx = gpu::CYV_INVALID_INDEX;
    if (node.material.isValid()) {
        materialIdx = static_cast<u32>(outList.materials.size());
        outList.materials.push_back(
            node.material.packUniforms(ctx.elapsedTime, ctx.deltaTime, alpha, ctx.metrics.dpiScale));

        // Emit Kawase BackdropBlur pass marker before the widget when enabled
        if (node.material.backdrop.enabled) {
            const u32 backdropIdx = static_cast<u32>(outList.backdropPasses.size());
            gpu::GpuUiBackdropPassDesc bp{};
            bp.region = {node.layoutRect.x, node.layoutRect.y, node.layoutRect.width, node.layoutRect.height};
            bp.params = {node.material.backdrop.blurRadius, node.material.backdrop.downsampleFactor,
                         static_cast<f32>(node.material.backdrop.kawaseIterations),
                         node.material.backdrop.tintStrength};
            outList.backdropPasses.push_back(bp);

            gpu::GpuUiPrimitive blurPrim{};
            blurPrim.rect = bp.region;
            blurPrim.cornerRadii = {st.cornerRadii.topLeft, st.cornerRadii.topRight, st.cornerRadii.bottomRight,
                                    st.cornerRadii.bottomLeft};
            blurPrim.fillColor = toGpuColor(node.material.backdrop.tintColor, alpha);
            blurPrim.params1 = {alpha, node.material.backdrop.blurRadius, 0.0f, 0.0f};
            fillTransform(node.transform, blurPrim);
            blurPrim.meta0 = {gpu::CYV_PRIM_BACKDROP_BLUR, clipIndex, materialIdx, 0u};
            blurPrim.flags0 = {clipIndex != gpu::CYV_INVALID_INDEX ? gpu::CYV_PRIM_FLAG_HAS_CLIP : 0u,
                               static_cast<u32>(node.layer), 0u, node.userTag};
            pushPrimitive(blurPrim, node.layer, true, backdropIdx, outList);
        }
    }

    auto makeBasePrim = [&](u32 primKind, const Rect2f& r) {
        gpu::GpuUiPrimitive p{};
        p.rect = {r.x, r.y, r.width, r.height};
        p.uvRect = {0.0f, 0.0f, 1.0f, 1.0f};
        p.cornerRadii = {st.cornerRadii.topLeft, st.cornerRadii.topRight, st.cornerRadii.bottomRight,
                         st.cornerRadii.bottomLeft};
        p.fillColor = toGpuColor(st.backgroundColor, alpha);
        p.borderColor = toGpuColor(st.borderColor, alpha);
        p.shadowColor = toGpuColor(st.shadowColor, alpha);
        p.params0 = {st.borderWidth, st.shadowRadius, st.shadowOffset.x, st.shadowOffset.y};
        p.params1 = {alpha, 4.0f, 0.0f, 0.0f};
        fillTransform(node.transform, p);
        p.meta0 = {primKind, clipIndex, materialIdx, 0u};
        u32 flags = 0u;
        if (st.borderWidth > 0.0f && st.borderColor.a > 0.0f) flags |= gpu::CYV_PRIM_FLAG_HAS_BORDER;
        if (st.shadowRadius > 0.0f && st.shadowColor.a > 0.0f) flags |= gpu::CYV_PRIM_FLAG_HAS_SHADOW;
        if (clipIndex != gpu::CYV_INVALID_INDEX) flags |= gpu::CYV_PRIM_FLAG_HAS_CLIP;
        p.flags0 = {flags, static_cast<u32>(node.layer), 0u, node.userTag};
        return p;
    };

    const bool hasVisibleBox =
        st.backgroundColor.a > 1e-4f || (st.borderWidth > 0.0f && st.borderColor.a > 1e-4f) ||
        (st.shadowRadius > 0.0f && st.shadowColor.a > 1e-4f) || materialIdx != gpu::CYV_INVALID_INDEX;

    switch (node.kind) {
    case WidgetKind::Image: {
        gpu::GpuUiPrimitive p = makeBasePrim(gpu::CYV_PRIM_IMAGE_QUAD, node.layoutRect);
        p.uvRect = {node.payload.uvRect.x, node.payload.uvRect.y, node.payload.uvRect.right(),
                    node.payload.uvRect.bottom()};
        p.fillColor = toGpuColor(st.backgroundColor.a > 1e-4f ? st.backgroundColor : Color::white(), alpha);
        p.meta0.w = node.payload.textureId.raw();
        p.flags0.x |= gpu::CYV_PRIM_FLAG_HAS_TEXTURE;
        pushPrimitive(p, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    case WidgetKind::NineSlice: {
        gpu::GpuUiPrimitive p = makeBasePrim(gpu::CYV_PRIM_NINE_SLICE, node.layoutRect);
        p.params0 = {node.payload.nineSliceBorders.left, node.payload.nineSliceBorders.top,
                     node.payload.nineSliceBorders.right, node.payload.nineSliceBorders.bottom};
        p.fillColor = toGpuColor(st.backgroundColor.a > 1e-4f ? st.backgroundColor : Color::white(), alpha);
        p.meta0.w = node.payload.textureId.raw();
        p.flags0.x |= gpu::CYV_PRIM_FLAG_HAS_TEXTURE;
        pushPrimitive(p, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    case WidgetKind::RadialGauge: {
        gpu::GpuUiPrimitive p = makeBasePrim(gpu::CYV_PRIM_RADIAL_GAUGE, node.layoutRect);
        p.params1 = {alpha, node.payload.ringThickness, node.payload.startAngleRad,
                     node.payload.startAngleRad +
                         (node.payload.endAngleRad - node.payload.startAngleRad) * cyskalyr::saturate(node.payload.value)};
        pushPrimitive(p, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    case WidgetKind::VectorShape: {
        const u32 kind = (node.payload.vectorShapeType == 1)
                             ? gpu::CYV_PRIM_CIRCLE
                             : (node.payload.vectorShapeType == 2 ? gpu::CYV_PRIM_BEZIER_CURVE : gpu::CYV_PRIM_ROUNDED_RECT);
        gpu::GpuUiPrimitive p = makeBasePrim(kind, node.layoutRect);
        if (kind == gpu::CYV_PRIM_BEZIER_CURVE) {
            p.uvRect = {node.payload.bezierP0.x, node.payload.bezierP0.y, node.payload.bezierP1.x,
                        node.payload.bezierP1.y};
            p.cornerRadii = {node.payload.bezierP2.x, node.payload.bezierP2.y, node.payload.bezierP3.x,
                             node.payload.bezierP3.y};
        }
        pushPrimitive(p, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    case WidgetKind::ViewportWidget: {
        gpu::GpuUiPrimitive p = makeBasePrim(gpu::CYV_PRIM_VIEWPORT_EMBED, node.layoutRect);
        p.meta0.w = node.payload.viewportTextureSlot;
        p.flags0.w = node.payload.viewportId;
        p.flags0.x |= gpu::CYV_PRIM_FLAG_HAS_TEXTURE;
        pushPrimitive(p, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    case WidgetKind::ProgressBar: {
        // Track background
        if (hasVisibleBox) {
            pushPrimitive(makeBasePrim(gpu::CYV_PRIM_ROUNDED_RECT, node.layoutRect), node.layer, false,
                          gpu::CYV_INVALID_INDEX, outList);
        }
        // Fill bar
        const f32 ratio = cyskalyr::saturate(node.payload.value);
        if (ratio > 0.0f) {
            Rect2f fillR = node.contentRect;
            fillR.width *= ratio;
            gpu::GpuUiPrimitive fill = makeBasePrim(
                materialIdx != gpu::CYV_INVALID_INDEX ? gpu::CYV_PRIM_CUSTOM_MATERIAL : gpu::CYV_PRIM_ROUNDED_RECT,
                fillR);
            fill.fillColor = toGpuColor(st.borderColor.a > 1e-4f ? st.borderColor : Color{0.1f, 0.75f, 1.0f, 1.0f}, alpha);
            fill.params0.x = 0.0f;
            fill.flags0.x &= ~gpu::CYV_PRIM_FLAG_HAS_BORDER;
            pushPrimitive(fill, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        }
        break;
    }
    case WidgetKind::Slider: {
        // Track
        if (hasVisibleBox) {
            pushPrimitive(makeBasePrim(gpu::CYV_PRIM_ROUNDED_RECT, node.layoutRect), node.layer, false,
                          gpu::CYV_INVALID_INDEX, outList);
        }
        // Thumb knob
        const f32 span = node.payload.maxValue - node.payload.minValue;
        const f32 t = (span > 0.0f) ? cyskalyr::saturate((node.payload.value - node.payload.minValue) / span) : 0.0f;
        const f32 thumbSize = node.layoutRect.height;
        const f32 thumbX = node.layoutRect.x + t * std::max(0.0f, node.layoutRect.width - thumbSize);
        gpu::GpuUiPrimitive thumb = makeBasePrim(gpu::CYV_PRIM_CIRCLE, {thumbX, node.layoutRect.y, thumbSize, thumbSize});
        thumb.fillColor = toGpuColor(st.textColor, alpha);
        pushPrimitive(thumb, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    default: {
        if (hasVisibleBox) {
            const u32 primKind = (materialIdx != gpu::CYV_INVALID_INDEX && !node.material.backdrop.enabled)
                                     ? gpu::CYV_PRIM_CUSTOM_MATERIAL
                                     : gpu::CYV_PRIM_ROUNDED_RECT;
            pushPrimitive(makeBasePrim(primKind, node.layoutRect), node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        }
        break;
    }
    }

    // Emit text glyph quads for Text / RichText / Button / Toggle / TextInput / Dropdown / Tooltip
    const bool hasLabel = !node.payload.text.empty() &&
                          (node.kind == WidgetKind::Text || node.kind == WidgetKind::RichText ||
                           node.kind == WidgetKind::Button || node.kind == WidgetKind::Toggle ||
                           node.kind == WidgetKind::TextInput || node.kind == WidgetKind::Dropdown ||
                           node.kind == WidgetKind::Tooltip);
    if (hasLabel) {
        const FontAtlas* atlas = ctx.fontAtlas;
        const f32 scale = (atlas && atlas->basePixelHeight() > 0.0f) ? (st.fontSize / atlas->basePixelHeight()) : 1.0f;
        const f32 fallbackW = st.fontSize * 0.55f;
        const f32 glyphH = st.fontSize;
        f32 cursorX = node.contentRect.x;
        const f32 cursorY = node.contentRect.y + std::max(0.0f, (node.contentRect.height - glyphH) * 0.5f);
        const char* p = node.payload.text.data();
        const char* end = p + node.payload.text.size();
        const u32 glyphKind = (atlas && atlas->mode() == AtlasMode::Sdf) ? gpu::CYV_PRIM_SDF_GLYPH
                                                                          : gpu::CYV_PRIM_MSDF_GLYPH;
        const f32 pxRange = atlas ? atlas->pxRange() : 4.0f;
        while (p < end) {
            const u32 cp = FontAtlas::decodeUtf8(p, end);
            const GlyphMetrics* gm = atlas ? atlas->findGlyph(cp) : nullptr;
            const f32 adv = gm ? (gm->advanceX * scale) : fallbackW;
            if (cp <= ' ') {
                cursorX += adv;
                continue;
            }
            const f32 gw = gm ? (gm->size.x * scale) : fallbackW;
            const f32 gh = gm ? (gm->size.y * scale) : glyphH;
            const f32 gx = cursorX + (gm ? gm->bearing.x * scale : 0.0f);
            const f32 gy = cursorY + (gm ? gm->bearing.y * scale : 0.0f);
            gpu::GpuUiPrimitive gp = makeBasePrim(glyphKind, {gx, gy, gw, gh});
            if (gm) {
                gp.uvRect = {gm->uvRect.x, gm->uvRect.y, gm->uvRect.right(), gm->uvRect.bottom()};
            }
            gp.fillColor = toGpuColor(st.textColor, alpha);
            gp.params1 = {alpha, pxRange, static_cast<f32>(cp), 0.0f};
            gp.meta0.w = st.fontId.raw();
            gp.flags0.x = (clipIndex != gpu::CYV_INVALID_INDEX ? gpu::CYV_PRIM_FLAG_HAS_CLIP : 0u) |
                          gpu::CYV_PRIM_FLAG_HAS_TEXTURE;
            pushPrimitive(gp, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
            cursorX += adv;
        }
    }
}

} // namespace cyvitryx
