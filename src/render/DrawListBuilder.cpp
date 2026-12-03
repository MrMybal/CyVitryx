// CyVitryx - src/render/DrawListBuilder.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/render/DrawListBuilder.h"
#include "debug/Trace.h"
#include "cyvitryx/text/FontAtlas.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <algorithm>
#include <cmath>

namespace cyvitryx {

namespace {

constexpr f32 kAaPadPx = 1.5f; // screen-space anti-aliasing margin added to every bounds

gpu::float4 toGpuColor(Color c, f32 opacity) noexcept { return {c.r, c.g, c.b, c.a * opacity}; }

void fillTransform(const UiAffine2D& w, gpu::GpuUiPrimitive& p) noexcept {
    p.transform0 = {w.m00, w.m01, w.m10, w.m11};
    p.transform1 = {0.0f, 0.0f, w.tx, w.ty};
}

UiAffine2D affineOf(const gpu::float4& t0, const gpu::float4& t1) noexcept {
    return {t0.x, t0.y, t0.z, t0.w, t1.z, t1.w};
}

gpu::float4 intersectBounds(const gpu::float4& a, const gpu::float4& b) noexcept {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::min(a.z, b.z), std::min(a.w, b.w)};
}

bool isGlyphKind(u32 kind) noexcept { return kind == gpu::CYV_PRIM_MSDF_GLYPH || kind == gpu::CYV_PRIM_SDF_GLYPH; }

} // namespace

// ---------------------------------------------------------------------------
// UiAffine2D
// ---------------------------------------------------------------------------
UiAffine2D UiAffine2D::fromWidget(const Transform2D& t, const Rect2f& r) noexcept {
    if (t.isIdentity()) {
        return identity();
    }
    const f32 c = cyskalyr::cos(t.rotationRad);
    const f32 s = cyskalyr::sin(t.rotationRad);
    UiAffine2D a{};
    a.m00 = c * t.scale.x;
    a.m01 = -s * t.scale.y;
    a.m10 = s * t.scale.x;
    a.m11 = c * t.scale.y;
    // p' = P + M (p - P) + T  =>  t = P + T - M P   (P = pivot in layout pixels)
    const f32 px = r.x + t.pivot.x * r.width;
    const f32 py = r.y + t.pivot.y * r.height;
    a.tx = px + t.translation.x - (a.m00 * px + a.m01 * py);
    a.ty = py + t.translation.y - (a.m10 * px + a.m11 * py);
    return a;
}

gpu::float4 UiAffine2D::transformAabb(f32 x0, f32 y0, f32 x1, f32 y1) const noexcept {
    const Vec2 c0 = apply({x0, y0});
    const Vec2 c1 = apply({x1, y0});
    const Vec2 c2 = apply({x0, y1});
    const Vec2 c3 = apply({x1, y1});
    return {std::min(std::min(c0.x, c1.x), std::min(c2.x, c3.x)), std::min(std::min(c0.y, c1.y), std::min(c2.y, c3.y)),
            std::max(std::max(c0.x, c1.x), std::max(c2.x, c3.x)), std::max(std::max(c0.y, c1.y), std::max(c2.y, c3.y))};
}

// ---------------------------------------------------------------------------
// Bounds & tile binning
// ---------------------------------------------------------------------------
gpu::float4 computePrimitiveBounds(const gpu::GpuUiPrimitive& prim) noexcept {
    const u32 kind = prim.meta0.x;
    const u32 flags = prim.flags0.x;
    f32 x0 = prim.rect.x;
    f32 y0 = prim.rect.y;
    f32 x1 = prim.rect.x + std::max(prim.rect.z, 0.0f);
    f32 y1 = prim.rect.y + std::max(prim.rect.w, 0.0f);

    if (kind == gpu::CYV_PRIM_BEZIER_CURVE) {
        // The curve lies in the convex hull of its control points (normalized to the rect).
        const f32 us[4] = {prim.uvRect.x, prim.uvRect.z, prim.cornerRadii.x, prim.cornerRadii.z};
        const f32 vs[4] = {prim.uvRect.y, prim.uvRect.w, prim.cornerRadii.y, prim.cornerRadii.w};
        const f32 half = std::max(prim.params0.x, 2.0f) * 0.5f;
        f32 bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
        for (int i = 0; i < 4; ++i) {
            const f32 px = prim.rect.x + us[i] * prim.rect.z;
            const f32 py = prim.rect.y + vs[i] * prim.rect.w;
            bx0 = std::min(bx0, px);
            by0 = std::min(by0, py);
            bx1 = std::max(bx1, px);
            by1 = std::max(by1, py);
        }
        x0 = bx0 - half;
        y0 = by0 - half;
        x1 = bx1 + half;
        y1 = by1 + half;
    } else if (isGlyphKind(kind)) {
        if ((flags & gpu::CYV_PRIM_FLAG_GLYPH_OUTLINE) != 0 && prim.params0.x > 0.0f) {
            x0 -= prim.params0.x;
            y0 -= prim.params0.x;
            x1 += prim.params0.x;
            y1 += prim.params0.x;
        }
    } else if ((flags & gpu::CYV_PRIM_FLAG_HAS_SHADOW) != 0 && prim.params0.y > 0.0f) {
        // Shadow SDF reaches `shadowRadius` beyond the offset rect.
        const f32 r = prim.params0.y;
        x0 = std::min(x0, prim.rect.x + prim.params0.z - r);
        y0 = std::min(y0, prim.rect.y + prim.params0.w - r);
        x1 = std::max(x1, prim.rect.x + prim.rect.z + prim.params0.z + r);
        y1 = std::max(y1, prim.rect.y + prim.rect.w + prim.params0.w + r);
    }

    gpu::float4 b = affineOf(prim.transform0, prim.transform1).transformAabb(x0, y0, x1, y1);
    b.x -= kAaPadPx;
    b.y -= kAaPadPx;
    b.z += kAaPadPx;
    b.w += kAaPadPx;
    return b;
}

void normalizeHandBuiltEntries(std::vector<gpu::GpuUiPrimitive>& primitives,
                               std::vector<gpu::GpuUiClipRect>& clipRects) noexcept {
    const auto zeroMatrix = [](const gpu::float4& m) noexcept {
        return m.x == 0.0f && m.y == 0.0f && m.z == 0.0f && m.w == 0.0f;
    };
    const gpu::float4 identity{1.0f, 0.0f, 0.0f, 1.0f};
    for (gpu::GpuUiPrimitive& p : primitives) {
        if (boundsEmpty(p.bounds)) {
            if (zeroMatrix(p.transform0)) {
                p.transform0 = identity;
            }
            p.bounds = computePrimitiveBounds(p);
        }
    }
    for (u32 i = 0; i < static_cast<u32>(clipRects.size()); ++i) {
        gpu::GpuUiClipRect& c = clipRects[i];
        if (boundsEmpty(c.bounds) && zeroMatrix(c.transform0)) {
            c.transform0 = identity;
        }
        if (c.meta.x >= i) {
            c.meta.x = gpu::CYV_INVALID_INDEX; // self / forward reference: treat as the root of its chain
        }
    }
}

void buildTileBins(const UiDrawList& list, u32 width, u32 height, u32 tileSize, UiTileBins& out) {
    CYV_TRACE_SCOPE("CyVitryx.buildTileBins");
    tileSize = std::max(tileSize, 1u);
    out.tileSize = tileSize;
    out.tilesX = (width + tileSize - 1u) / tileSize;
    out.tilesY = (height + tileSize - 1u) / tileSize;
    const usize tileCount = static_cast<usize>(out.tilesX) * out.tilesY;
    out.tileRanges.assign(tileCount * 2u, 0u);
    out.primIndices.clear();
    if (tileCount == 0) {
        return;
    }

    const u32 clipCount = static_cast<u32>(list.clipRects.size());
    const f32 fw = static_cast<f32>(width);
    const f32 fh = static_cast<f32>(height);
    // Returns false when the primitive touches no pixel center; otherwise the inclusive tile rectangle.
    auto tileRect = [&](const gpu::GpuUiPrimitive& prim, u32& tx0, u32& ty0, u32& tx1, u32& ty1) {
        gpu::float4 b = boundsEmpty(prim.bounds) ? computePrimitiveBounds(prim) : prim.bounds;
        if ((prim.flags0.x & gpu::CYV_PRIM_FLAG_HAS_CLIP) != 0 && prim.meta0.y < clipCount) {
            const gpu::float4& cb = list.clipRects[prim.meta0.y].bounds;
            if (!boundsEmpty(cb)) { // empty = unknown (hand-built clip): stay conservative
                b = intersectBounds(b, cb);
            }
        }
        b = intersectBounds(b, {0.0f, 0.0f, fw, fh});
        if (boundsEmpty(b)) {
            return false;
        }
        // Pixel centers (p + 0.5) inside [b.x, b.z]
        const f32 px0 = std::max(0.0f, std::floor(b.x - 0.5f));
        const f32 py0 = std::max(0.0f, std::floor(b.y - 0.5f));
        const f32 px1 = std::min(fw - 1.0f, std::ceil(b.z - 0.5f));
        const f32 py1 = std::min(fh - 1.0f, std::ceil(b.w - 0.5f));
        if (px1 < px0 || py1 < py0) {
            return false;
        }
        tx0 = static_cast<u32>(px0) / tileSize;
        ty0 = static_cast<u32>(py0) / tileSize;
        tx1 = std::min(static_cast<u32>(px1) / tileSize, out.tilesX - 1u);
        ty1 = std::min(static_cast<u32>(py1) / tileSize, out.tilesY - 1u);
        return true;
    };

    // Pass 1: count primitives per tile.
    usize total = 0;
    for (const gpu::GpuUiPrimitive& prim : list.primitives) {
        u32 tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;
        if (!tileRect(prim, tx0, ty0, tx1, ty1)) {
            continue;
        }
        for (u32 ty = ty0; ty <= ty1; ++ty) {
            for (u32 tx = tx0; tx <= tx1; ++tx) {
                ++out.tileRanges[(static_cast<usize>(ty) * out.tilesX + tx) * 2u + 1u];
            }
        }
        total += static_cast<usize>(tx1 - tx0 + 1u) * (ty1 - ty0 + 1u);
    }
    // Prefix sum -> first index per tile (count reused as a write cursor).
    u32 running = 0;
    for (usize t = 0; t < tileCount; ++t) {
        out.tileRanges[t * 2u] = running;
        running += out.tileRanges[t * 2u + 1u];
        out.tileRanges[t * 2u + 1u] = 0;
    }
    out.primIndices.resize(total);
    // Pass 2: fill in ascending primitive order (preserves painter's order inside each tile).
    for (u32 i = 0; i < static_cast<u32>(list.primitives.size()); ++i) {
        u32 tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;
        if (!tileRect(list.primitives[i], tx0, ty0, tx1, ty1)) {
            continue;
        }
        for (u32 ty = ty0; ty <= ty1; ++ty) {
            for (u32 tx = tx0; tx <= tx1; ++tx) {
                const usize t = static_cast<usize>(ty) * out.tilesX + tx;
                out.primIndices[out.tileRanges[t * 2u] + out.tileRanges[t * 2u + 1u]] = i;
                ++out.tileRanges[t * 2u + 1u];
            }
        }
    }
}

// ---------------------------------------------------------------------------
// DrawListBuilder
// ---------------------------------------------------------------------------
DrawListBuilder::DrawListBuilder() { items_.reserve(512); }

void DrawListBuilder::build(const WidgetTree& tree, const DrawBuildContext& ctx, UiDrawList& outList) {
    CYV_TRACE_SCOPE("CyVitryx.DrawListBuilder.build");
    outList.clear();
    items_.clear();

    const f32 vw = ctx.metrics.viewportWidth > 0.0f ? ctx.metrics.viewportWidth : 1.0f;
    const f32 vh = ctx.metrics.viewportHeight > 0.0f ? ctx.metrics.viewportHeight : 1.0f;
    viewportBounds_ = {0.0f, 0.0f, vw, vh};
    outList.frameUniforms.viewport = {vw, vh, 1.0f / vw, 1.0f / vh};
    outList.frameUniforms.timeAndDpi = {ctx.elapsedTime, ctx.deltaTime, ctx.metrics.dpiScale, ctx.hdrPeakNits};
    outList.frameUniforms.accessibility = {static_cast<u32>(ctx.colorblindMode), ctx.highContrast ? 1u : 0u,
                                           ctx.reducedMotion ? 1u : 0u, ctx.frameIndex};
    outList.frameUniforms.safeArea = {ctx.metrics.safeArea.left, ctx.metrics.safeArea.top, ctx.metrics.safeArea.right,
                                      ctx.metrics.safeArea.bottom};

    collectRecursive(tree, tree.root(), gpu::CYV_INVALID_INDEX, UiAffine2D::identity(), outList);

    // Sort strictly by (layer, zOrder, treeOrder) — std::sort on contiguous POD array allocates 0 bytes!
    std::sort(items_.begin(), items_.end(), [](const DrawItemRef& a, const DrawItemRef& b) {
        if (a.layer != b.layer) return a.layer < b.layer;
        if (a.zOrder != b.zOrder) return a.zOrder < b.zOrder;
        return a.treeOrder < b.treeOrder;
    });

    for (const DrawItemRef& ref : items_) {
        if (const WidgetNode* node = tree.get(ref.id)) {
            emitWidget(*node, ref.clipIndex, ref.world, ctx, outList);
        }
    }
}

void DrawListBuilder::collectRecursive(const WidgetTree& tree, WidgetId id, u32 activeClipIndex,
                                       const UiAffine2D& parentWorld, UiDrawList& outList) {
    const WidgetNode* node = tree.get(id);
    if (!node || node->resolvedStyle.visibility == Visibility::Collapsed) {
        return;
    }

    // World transform = parent world ∘ own local transform (children inherit it).
    const UiAffine2D world = UiAffine2D::compose(parentWorld, UiAffine2D::fromWidget(node->transform, node->layoutRect));

    if (node->resolvedStyle.visibility == Visibility::Visible && node->computedOpacity > 1e-4f) {
        DrawItemRef ref{};
        ref.id = id;
        ref.layer = static_cast<u16>(node->layer);
        ref.zOrder = node->zOrder;
        ref.treeOrder = static_cast<u32>(items_.size());
        ref.clipIndex = activeClipIndex;
        ref.world = world;
        items_.push_back(ref);
    }

    u32 myClip = activeClipIndex;
    if (node->clipChildren) {
        // The clip shape is the widget's own (rounded) rect; ancestors are applied through the parent chain,
        // so their rounded corners survive nesting.
        const Rect2f& r = node->layoutRect;
        gpu::GpuUiClipRect clip{};
        clip.rect = {r.x, r.y, r.width, r.height};
        clip.cornerRadii = {node->resolvedStyle.cornerRadii.topLeft, node->resolvedStyle.cornerRadii.topRight,
                            node->resolvedStyle.cornerRadii.bottomRight, node->resolvedStyle.cornerRadii.bottomLeft};
        clip.transform0 = {world.m00, world.m01, world.m10, world.m11};
        clip.transform1 = {0.0f, 0.0f, world.tx, world.ty};
        const gpu::float4 parentBounds =
            (activeClipIndex < outList.clipRects.size()) ? outList.clipRects[activeClipIndex].bounds : viewportBounds_;
        const gpu::float4 shape = world.transformAabb(r.x, r.y, r.right(), r.bottom());
        if (boundsEmpty(intersectBounds(shape, parentBounds))) {
            return; // every descendant is clipped away: cull the whole subtree on the CPU
        }
        // Like primitive bounds, the clip AABB includes the AA margin: the clip's edge pixels are partially
        // covered, and evalClipChain / buildTileBins reject everything outside this AABB.
        clip.bounds = intersectBounds({shape.x - kAaPadPx, shape.y - kAaPadPx, shape.z + kAaPadPx, shape.w + kAaPadPx},
                                      parentBounds);
        const u32 parentDepth =
            (activeClipIndex < outList.clipRects.size()) ? outList.clipRects[activeClipIndex].meta.y + 1u : 0u;
        clip.meta = {activeClipIndex, parentDepth, 0u, 0u};
        myClip = static_cast<u32>(outList.clipRects.size());
        outList.clipRects.push_back(clip);
    }

    for (usize i = 0; i < node->children.size(); ++i) {
        collectRecursive(tree, node->children[i], myClip, world, outList);
    }
}

bool DrawListBuilder::isCulled(const gpu::GpuUiPrimitive& prim, const UiDrawList& outList) const noexcept {
    gpu::float4 b = intersectBounds(prim.bounds, viewportBounds_);
    if (prim.meta0.y < outList.clipRects.size()) {
        b = intersectBounds(b, outList.clipRects[prim.meta0.y].bounds);
    }
    return boundsEmpty(b);
}

bool DrawListBuilder::pushPrimitive(gpu::GpuUiPrimitive& prim, UiLayer layer, bool isBackdrop, u32 backdropIdx,
                                    UiDrawList& outList) {
    if (boundsEmpty(prim.bounds)) {
        prim.bounds = computePrimitiveBounds(prim);
    }
    if (isCulled(prim, outList)) {
        return false;
    }
    const u32 primIndex = static_cast<u32>(outList.primitives.size());
    outList.primitives.push_back(prim);

    // A batch only needs to break on a layer change or before a backdrop blur (the blur pass must see
    // everything drawn so far). Clip, material and texture state are per-primitive in the compositor.
    if (!isBackdrop && !outList.batches.empty()) {
        UiDrawBatch& last = outList.batches.back();
        if (last.layer == layer) {
            ++last.primitiveCount;
            if (last.clipRectIndex != prim.meta0.y) last.clipRectIndex = gpu::CYV_INVALID_INDEX;
            if (last.materialIndex != prim.meta0.z) last.materialIndex = gpu::CYV_INVALID_INDEX;
            if (last.textureOrFontIndex != prim.meta0.w) last.textureOrFontIndex = gpu::CYV_INVALID_INDEX;
            return true;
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
    return true;
}

void DrawListBuilder::emitWidget(const WidgetNode& node, u32 clipIndex, const UiAffine2D& world,
                                 const DrawBuildContext& ctx, UiDrawList& outList) {
    if (node.layoutRect.isEmpty()) {
        return;
    }
    const ResolvedStyle& st = node.resolvedStyle;
    const f32 alpha = node.computedOpacity;
    const u32 clipFlag = (clipIndex != gpu::CYV_INVALID_INDEX) ? gpu::CYV_PRIM_FLAG_HAS_CLIP : 0u;

    // Pack custom or built-in Slang UiMaterial if attached
    u32 materialIdx = gpu::CYV_INVALID_INDEX;
    if (node.material.isValid()) {
        materialIdx = static_cast<u32>(outList.materials.size());
        outList.materials.push_back(
            node.material.packUniforms(ctx.elapsedTime, ctx.deltaTime, alpha, ctx.metrics.dpiScale));

        // Emit the Kawase BackdropBlur primitive (and its pass) before the widget when enabled
        if (node.material.backdrop.enabled) {
            gpu::GpuUiPrimitive blurPrim{};
            blurPrim.rect = {node.layoutRect.x, node.layoutRect.y, node.layoutRect.width, node.layoutRect.height};
            blurPrim.uvRect = {0.0f, 0.0f, 1.0f, 1.0f};
            blurPrim.cornerRadii = {st.cornerRadii.topLeft, st.cornerRadii.topRight, st.cornerRadii.bottomRight,
                                    st.cornerRadii.bottomLeft};
            blurPrim.fillColor = toGpuColor(node.material.backdrop.tintColor, alpha);
            blurPrim.params1 = {alpha, node.material.backdrop.blurRadius, 0.0f, 0.0f};
            fillTransform(world, blurPrim);
            blurPrim.meta0 = {gpu::CYV_PRIM_BACKDROP_BLUR, clipIndex, materialIdx, gpu::CYV_INVALID_INDEX};
            blurPrim.flags0 = {clipFlag, static_cast<u32>(node.layer), 0u, node.userTag};
            blurPrim.bounds = computePrimitiveBounds(blurPrim);
            if (!isCulled(blurPrim, outList)) {
                const u32 backdropIdx = static_cast<u32>(outList.backdropPasses.size());
                gpu::float4 region = intersectBounds(blurPrim.bounds, viewportBounds_);
                if (clipIndex < outList.clipRects.size()) {
                    region = intersectBounds(region, outList.clipRects[clipIndex].bounds);
                }
                gpu::GpuUiBackdropPassDesc bp{};
                bp.region = {region.x, region.y, region.z - region.x, region.w - region.y};
                bp.params = {node.material.backdrop.blurRadius, node.material.backdrop.downsampleFactor,
                             static_cast<f32>(node.material.backdrop.kawaseIterations),
                             node.material.backdrop.tintStrength};
                outList.backdropPasses.push_back(bp);
                blurPrim.meta0.w = backdropIdx;
                pushPrimitive(blurPrim, node.layer, true, backdropIdx, outList);
            }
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
        fillTransform(world, p);
        p.meta0 = {primKind, clipIndex, materialIdx, 0u};
        u32 flags = clipFlag;
        if (st.borderWidth > 0.0f && st.borderColor.a > 0.0f) flags |= gpu::CYV_PRIM_FLAG_HAS_BORDER;
        if (st.shadowRadius > 0.0f && st.shadowColor.a > 0.0f) flags |= gpu::CYV_PRIM_FLAG_HAS_SHADOW;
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
        // Slice insets travel in cornerRadii so params0 keeps the border/shadow parameters its flags refer to.
        p.cornerRadii = {node.payload.nineSliceBorders.left, node.payload.nineSliceBorders.top,
                         node.payload.nineSliceBorders.right, node.payload.nineSliceBorders.bottom};
        p.uvRect = {node.payload.uvRect.x, node.payload.uvRect.y, node.payload.uvRect.right(),
                    node.payload.uvRect.bottom()};
        if (!(p.uvRect.z > p.uvRect.x && p.uvRect.w > p.uvRect.y)) {
            p.uvRect = {0.0f, 0.0f, 1.0f, 1.0f};
        }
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
        if (!(st.backgroundColor.a > 1e-4f)) {
            p.fillColor = toGpuColor(Color::white(), alpha); // texture tint
        }
        pushPrimitive(p, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        break;
    }
    case WidgetKind::ProgressBar: {
        // Track background
        if (hasVisibleBox) {
            gpu::GpuUiPrimitive track = makeBasePrim(gpu::CYV_PRIM_ROUNDED_RECT, node.layoutRect);
            pushPrimitive(track, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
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
            gpu::GpuUiPrimitive track = makeBasePrim(gpu::CYV_PRIM_ROUNDED_RECT, node.layoutRect);
            pushPrimitive(track, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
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
            gpu::GpuUiPrimitive box = makeBasePrim(primKind, node.layoutRect);
            pushPrimitive(box, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
        }
        break;
    }
    }

    // Emit text glyph quads for Text / RichText / Button / Toggle / TextInput / Dropdown / Tooltip.
    // Glyph rects stay in layout space and inherit the widget's world transform (scaled buttons scale
    // their label too).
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
            gp.params0 = {0.0f, 0.0f, 0.0f, 0.0f};
            gp.params1 = {alpha, pxRange, static_cast<f32>(cp), 0.0f};
            gp.meta0.w = st.fontId.raw();
            gp.flags0.x = clipFlag | gpu::CYV_PRIM_FLAG_HAS_TEXTURE;
            pushPrimitive(gp, node.layer, false, gpu::CYV_INVALID_INDEX, outList);
            cursorX += adv;
        }
    }
}

} // namespace cyvitryx
