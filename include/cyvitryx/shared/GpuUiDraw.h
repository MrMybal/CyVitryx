#ifndef CYVITRYX_SHARED_GPU_UI_DRAW_H
#define CYVITRYX_SHARED_GPU_UI_DRAW_H

#include "GpuCommon.h"

CYV_GPU_NAMESPACE_BEGIN

// ---------------------------------------------------------------------------
// Primitive kinds (stored in GpuUiPrimitive::meta0.x)
// ---------------------------------------------------------------------------
CYV_CONST(uint, CYV_PRIM_ROUNDED_RECT, 0u);
CYV_CONST(uint, CYV_PRIM_CIRCLE, 1u);
CYV_CONST(uint, CYV_PRIM_RADIAL_GAUGE, 2u);
CYV_CONST(uint, CYV_PRIM_BEZIER_CURVE, 3u);
CYV_CONST(uint, CYV_PRIM_IMAGE_QUAD, 4u);
CYV_CONST(uint, CYV_PRIM_NINE_SLICE, 5u);
CYV_CONST(uint, CYV_PRIM_MSDF_GLYPH, 6u);
CYV_CONST(uint, CYV_PRIM_SDF_GLYPH, 7u);
CYV_CONST(uint, CYV_PRIM_BACKDROP_BLUR, 8u);
CYV_CONST(uint, CYV_PRIM_CUSTOM_MATERIAL, 9u);
CYV_CONST(uint, CYV_PRIM_VIEWPORT_EMBED, 10u);

// ---------------------------------------------------------------------------
// Built-in Slang UI material effect IDs (GpuUiMaterialUniforms::header.y)
// ---------------------------------------------------------------------------
CYV_CONST(uint, CYV_EFFECT_NONE, 0u);
CYV_CONST(uint, CYV_EFFECT_FROSTED_GLASS, 1u);
CYV_CONST(uint, CYV_EFFECT_HOLOGRAM, 2u);
CYV_CONST(uint, CYV_EFFECT_LIQUID_GAUGE, 3u);
CYV_CONST(uint, CYV_EFFECT_GLITCH, 4u);
CYV_CONST(uint, CYV_EFFECT_DISSOLVE_MASK, 5u);
CYV_CONST(uint, CYV_EFFECT_COLORBLIND, 6u);
CYV_CONST(uint, CYV_EFFECT_CUSTOM_SLANG, 100u);

// ---------------------------------------------------------------------------
// Primitive flags (GpuUiPrimitive::flags0.x)
// ---------------------------------------------------------------------------
CYV_CONST(uint, CYV_PRIM_FLAG_HAS_BORDER, 1u << 0);
CYV_CONST(uint, CYV_PRIM_FLAG_HAS_SHADOW, 1u << 1);
CYV_CONST(uint, CYV_PRIM_FLAG_HAS_CLIP, 1u << 2);
CYV_CONST(uint, CYV_PRIM_FLAG_HAS_TEXTURE, 1u << 3);
CYV_CONST(uint, CYV_PRIM_FLAG_PREMULTIPLIED, 1u << 4);
CYV_CONST(uint, CYV_PRIM_FLAG_GLYPH_OUTLINE, 1u << 5);
CYV_CONST(uint, CYV_PRIM_FLAG_GLYPH_SHADOW, 1u << 6);
CYV_CONST(uint, CYV_PRIM_FLAG_WORLD_SPACE, 1u << 7);

// ---------------------------------------------------------------------------
// GpuUiFrameUniforms (64 bytes, 16-byte aligned)
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiFrameUniforms {
    CYV_FIELD float4 viewport;      // x=width, y=height, z=1/width, w=1/height
    CYV_FIELD float4 timeAndDpi;    // x=elapsedTime, y=deltaTime, z=dpiScale, w=hdrPeakNits
    CYV_FIELD uint4 accessibility;  // x=colorblindMode, y=highContrast, z=reducedMotion, w=frameIndex
    CYV_FIELD float4 safeArea;      // x=left, y=top, z=right, w=bottom
};
CYV_SIZE_CHECK(GpuUiFrameUniforms, 64);
CYV_OFFSET_CHECK(GpuUiFrameUniforms, viewport, 0);
CYV_OFFSET_CHECK(GpuUiFrameUniforms, timeAndDpi, 16);
CYV_OFFSET_CHECK(GpuUiFrameUniforms, accessibility, 32);
CYV_OFFSET_CHECK(GpuUiFrameUniforms, safeArea, 48);

// ---------------------------------------------------------------------------
// GpuUiClipRect (96 bytes, 16-byte aligned)
// Rounded clip shape of a `clipChildren` widget, expressed in layout space and placed on screen by the
// widget's composed world transform (same convention as GpuUiPrimitive::transform0/1). Nested clips form
// a chain through meta.x: coverage is the product of every clip of the chain, so the rounded corners of
// every ancestor clip are honoured.
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiClipRect {
    CYV_FIELD float4 rect;        // x, y, width, height (layout pixels, before transform)
    CYV_FIELD float4 cornerRadii; // topLeft, topRight, bottomRight, bottomLeft (layout pixels)
    CYV_FIELD float4 transform0;  // world 2x2 matrix: x=m00, y=m01, z=m10, w=m11
    CYV_FIELD float4 transform1;  // x,y = reserved (0), z=translateX, w=translateY (screen pixels)
    CYV_FIELD float4 bounds;      // screen AABB of the whole clip chain: x0, y0, x1, y1 (empty when x1 <= x0)
    CYV_FIELD uint4 meta;         // x=parentClipIndex (CYV_INVALID_INDEX = root), y=depth, z,w = reserved
};
CYV_SIZE_CHECK(GpuUiClipRect, 96);
CYV_OFFSET_CHECK(GpuUiClipRect, rect, 0);
CYV_OFFSET_CHECK(GpuUiClipRect, cornerRadii, 16);
CYV_OFFSET_CHECK(GpuUiClipRect, transform0, 32);
CYV_OFFSET_CHECK(GpuUiClipRect, transform1, 48);
CYV_OFFSET_CHECK(GpuUiClipRect, bounds, 64);
CYV_OFFSET_CHECK(GpuUiClipRect, meta, 80);

// ---------------------------------------------------------------------------
// GpuUiMaterialUniforms (160 bytes, 16-byte aligned)
// Every scalar/vec4 uniform slot is directly animatable by UiTimeline and StateTransition.
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiMaterialUniforms {
    CYV_FIELD uint4 header;          // x=materialId, y=effectType, z=flags, w=paramCount
    CYV_FIELD float4 timeAndOpacity; // x=time, y=deltaTime, z=opacity, w=dpiScale
    CYV_FIELD float4 backdropParams; // x=blurRadius, y=tintStrength, z=saturation, w=chromaticAberration
    CYV_FIELD float4 tintColor;      // linear RGBA
    CYV_FIELD float4 scalarParams0;  // scalar uniform slots [0..3]
    CYV_FIELD float4 scalarParams1;  // scalar uniform slots [4..7]
    CYV_FIELD float4 vecParams0;     // vec4 / color uniform slot 0
    CYV_FIELD float4 vecParams1;     // vec4 / color uniform slot 1
    CYV_FIELD float4 vecParams2;     // vec4 / color uniform slot 2
    CYV_FIELD float4 vecParams3;     // vec4 / color uniform slot 3
};
CYV_SIZE_CHECK(GpuUiMaterialUniforms, 160);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, header, 0);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, timeAndOpacity, 16);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, backdropParams, 32);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, tintColor, 48);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, scalarParams0, 64);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, scalarParams1, 80);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, vecParams0, 96);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, vecParams1, 112);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, vecParams2, 128);
CYV_OFFSET_CHECK(GpuUiMaterialUniforms, vecParams3, 144);

// ---------------------------------------------------------------------------
// GpuUiPrimitive (208 bytes, 16-byte aligned)
// Self-contained GPU record for SDF shapes, MSDF/SDF glyphs, 9-slice, backdrop & custom materials.
//
// Geometry convention: `rect` (and every size in params0/cornerRadii) is in LAYOUT space. The composed
// world transform of the widget (parents included) maps a layout point p to the screen:
//     screen = M * p + t,   M = | transform0.x transform0.y |,  t = transform1.zw
//                               | transform0.z transform0.w |
// Glyphs share the transform of the widget that owns them. `bounds` is the conservative screen-space AABB
// of everything the primitive may touch (shadow, outline and 1px AA included); the composite shader uses
// it for its coarse reject and the tile binning. An empty bounds (x1 <= x0) means "unknown": consumers
// recompute it with cyvitryx::computePrimitiveBounds().
//
// Kind-specific fields:
//   * CYV_PRIM_NINE_SLICE:     cornerRadii = slice insets (left, top, right, bottom) in texture pixels;
//                              params0 keeps its border/shadow meaning.
//   * CYV_PRIM_BACKDROP_BLUR:  meta0.w = index into UiDrawList::backdropPasses.
//   * CYV_PRIM_IMAGE_QUAD / CYV_PRIM_NINE_SLICE / CYV_PRIM_VIEWPORT_EMBED: meta0.w = texture key.
//   * Glyphs:                  meta0.w = font id.
// Colors are linear; straight alpha unless CYV_PRIM_FLAG_PREMULTIPLIED is set, in which case fill/border/
// shadow colors AND the sampled texels are premultiplied.
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiPrimitive {
    CYV_FIELD float4 rect;        // x, y, width, height (layout pixels)
    CYV_FIELD float4 uvRect;      // u0, v0, u1, v1
    CYV_FIELD float4 cornerRadii; // topLeft, topRight, bottomRight, bottomLeft (or 9-slice insets)
    CYV_FIELD float4 fillColor;   // linear RGBA
    CYV_FIELD float4 borderColor; // linear RGBA
    CYV_FIELD float4 shadowColor; // linear RGBA
    CYV_FIELD float4 params0;     // x=borderWidth, y=shadowRadius, z=shadowOffsetX, w=shadowOffsetY
    CYV_FIELD float4 params1;     // x=opacity, y=msdfPxRange/softness, z=aux0(startAngle/fill), w=aux1(endAngle/thickness)
    CYV_FIELD float4 transform0;  // world 2x2 matrix: x=m00, y=m01, z=m10, w=m11
    CYV_FIELD float4 transform1;  // x,y = reserved (0), z=translateX, w=translateY (screen pixels)
    CYV_FIELD uint4 meta0;        // x=kind, y=clipRectIndex, z=materialIndex, w=textureOrFontIndex
    CYV_FIELD uint4 flags0;       // x=flags, y=layerZ, z=richTextEffectFlags, w=widgetUserTag
    CYV_FIELD float4 bounds;      // screen AABB: x0, y0, x1, y1 (empty when x1 <= x0)
};
CYV_SIZE_CHECK(GpuUiPrimitive, 208);
CYV_OFFSET_CHECK(GpuUiPrimitive, rect, 0);
CYV_OFFSET_CHECK(GpuUiPrimitive, uvRect, 16);
CYV_OFFSET_CHECK(GpuUiPrimitive, cornerRadii, 32);
CYV_OFFSET_CHECK(GpuUiPrimitive, fillColor, 48);
CYV_OFFSET_CHECK(GpuUiPrimitive, borderColor, 64);
CYV_OFFSET_CHECK(GpuUiPrimitive, shadowColor, 80);
CYV_OFFSET_CHECK(GpuUiPrimitive, params0, 96);
CYV_OFFSET_CHECK(GpuUiPrimitive, params1, 112);
CYV_OFFSET_CHECK(GpuUiPrimitive, transform0, 128);
CYV_OFFSET_CHECK(GpuUiPrimitive, transform1, 144);
CYV_OFFSET_CHECK(GpuUiPrimitive, meta0, 160);
CYV_OFFSET_CHECK(GpuUiPrimitive, flags0, 176);
CYV_OFFSET_CHECK(GpuUiPrimitive, bounds, 192);

// ---------------------------------------------------------------------------
// GpuUiBackdropPassDesc (32 bytes, 16-byte aligned)
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiBackdropPassDesc {
    CYV_FIELD float4 region; // x, y, width, height (screen pixels, transformed widget AABB)
    CYV_FIELD float4 params; // x=blurRadius, y=downsample (resolution scale), z=kawaseIterations, w=tintStrength
};
CYV_SIZE_CHECK(GpuUiBackdropPassDesc, 32);
CYV_OFFSET_CHECK(GpuUiBackdropPassDesc, region, 0);
CYV_OFFSET_CHECK(GpuUiBackdropPassDesc, params, 16);

// ---------------------------------------------------------------------------
// Compute dispatch constants shared by the CPU runners and the Slang kernels
// ---------------------------------------------------------------------------
CYV_CONST(uint, CYV_UI_TILE_SIZE, 16u);        // composite tile edge (multiple of CYV_THREAD_GROUP_SIZE_2D)
CYV_CONST(uint, CYV_UI_MAX_TEXTURES, 8u);      // sampled texture slots bound to UiComposite (binding 10)
CYV_CONST(uint, CYV_UI_MAX_CLIP_DEPTH, 32u);   // clip chain walk limit in the composite shader
CYV_CONST(uint, CYV_UI_MAX_KAWASE_LEVELS, 8u); // dual-Kawase pyramid depth limit

// GpuUiCompositePush::range.z flags
CYV_CONST(uint, CYV_COMPOSITE_FLAG_SRGB_TARGET, 1u << 0); // target stores sRGB-encoded bytes in a UNORM image
CYV_CONST(uint, CYV_COMPOSITE_FLAG_POST_FX, 1u << 1);     // last segment: apply frame-wide post effects

// ---------------------------------------------------------------------------
// GpuUiCompositePush (64 bytes) — push constants of UiComposite.csUiComposite
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiCompositePush {
    CYV_FIELD uint4 counts; // x=primitiveCount, y=clipCount, z=materialCount, w=textureCount
    CYV_FIELD uint4 range;  // x=firstPrimitive, y=endPrimitive (exclusive), z=CYV_COMPOSITE_FLAG_*, w=reserved
    CYV_FIELD uint4 tiles;  // x=tilesX, y=tilesY, z=tileSize, w=reserved
    CYV_FIELD uint4 origin; // x,y = pixel origin of this dispatch, z,w = reserved
};
CYV_SIZE_CHECK(GpuUiCompositePush, 64);
CYV_OFFSET_CHECK(GpuUiCompositePush, counts, 0);
CYV_OFFSET_CHECK(GpuUiCompositePush, range, 16);
CYV_OFFSET_CHECK(GpuUiCompositePush, tiles, 32);
CYV_OFFSET_CHECK(GpuUiCompositePush, origin, 48);

// ---------------------------------------------------------------------------
// GpuUiKawasePush (32 bytes) — push constants of UiBackdropBlur.csKawaseDownsample/Upsample
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiKawasePush {
    CYV_FIELD float4 params; // x=1/dstWidth, y=1/dstHeight, z=offset (source texels), w=saturation
    CYV_FIELD uint4 region;  // destination texels to write: x0, y0, x1, y1 (exclusive)
};
CYV_SIZE_CHECK(GpuUiKawasePush, 32);
CYV_OFFSET_CHECK(GpuUiKawasePush, params, 0);
CYV_OFFSET_CHECK(GpuUiKawasePush, region, 16);

CYV_GPU_NAMESPACE_END

#endif // CYVITRYX_SHARED_GPU_UI_DRAW_H
