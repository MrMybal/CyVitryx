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
// GpuUiClipRect (32 bytes, 16-byte aligned)
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiClipRect {
    CYV_FIELD float4 rect;        // x, y, width, height
    CYV_FIELD float4 cornerRadii; // topLeft, topRight, bottomRight, bottomLeft
};
CYV_SIZE_CHECK(GpuUiClipRect, 32);
CYV_OFFSET_CHECK(GpuUiClipRect, rect, 0);
CYV_OFFSET_CHECK(GpuUiClipRect, cornerRadii, 16);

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
// GpuUiPrimitive (192 bytes, 16-byte aligned)
// Self-contained GPU record for SDF shapes, MSDF/SDF glyphs, 9-slice, backdrop & custom materials.
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiPrimitive {
    CYV_FIELD float4 rect;        // x, y, width, height (pixels)
    CYV_FIELD float4 uvRect;      // u0, v0, u1, v1
    CYV_FIELD float4 cornerRadii; // topLeft, topRight, bottomRight, bottomLeft
    CYV_FIELD float4 fillColor;   // linear RGBA
    CYV_FIELD float4 borderColor; // linear RGBA
    CYV_FIELD float4 shadowColor; // linear RGBA
    CYV_FIELD float4 params0;     // x=borderWidth, y=shadowRadius, z=shadowOffsetX, w=shadowOffsetY
    CYV_FIELD float4 params1;     // x=opacity, y=msdfPxRange/softness, z=aux0(startAngle/fill), w=aux1(endAngle/thickness)
    CYV_FIELD float4 transform0;  // 2x2 matrix: x=m00, y=m01, z=m10, w=m11
    CYV_FIELD float4 transform1;  // x=pivotX, y=pivotY, z=translateX, w=translateY
    CYV_FIELD uint4 meta0;        // x=kind, y=clipRectIndex, z=materialIndex, w=textureOrFontIndex
    CYV_FIELD uint4 flags0;       // x=flags, y=layerZ, z=richTextEffectFlags, w=widgetUserTag
};
CYV_SIZE_CHECK(GpuUiPrimitive, 192);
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

// ---------------------------------------------------------------------------
// GpuUiBackdropPassDesc (32 bytes, 16-byte aligned)
// ---------------------------------------------------------------------------
CYV_STRUCT GpuUiBackdropPassDesc {
    CYV_FIELD float4 region; // x, y, width, height (pixels)
    CYV_FIELD float4 params; // x=blurRadius, y=downsample, z=kawaseIterations, w=tintStrength
};
CYV_SIZE_CHECK(GpuUiBackdropPassDesc, 32);
CYV_OFFSET_CHECK(GpuUiBackdropPassDesc, region, 0);
CYV_OFFSET_CHECK(GpuUiBackdropPassDesc, params, 16);

CYV_GPU_NAMESPACE_END

#endif // CYVITRYX_SHARED_GPU_UI_DRAW_H
