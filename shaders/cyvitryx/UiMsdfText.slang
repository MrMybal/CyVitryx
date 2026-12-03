// UiMsdfText.slang — Resolution-independent MSDF & SDF text shader with crisp edges,
// optional outline, and soft drop shadow.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiMsdfText;

import CyVitryxShared;
import UiMaterialInterface;

public float msdfMedian(float3 v) {
    return max(min(v.r, v.g), min(max(v.r, v.g), v.b));
}

// Returns the PREMULTIPLIED linear glyph color. `pixelScale` = screen pixels per layout pixel of the glyph's
// world transform, so scaled/rotated labels keep a 1-pixel anti-aliasing ramp.
public float4 evalMsdfGlyph(float4 atlasSample, GpuUiPrimitive prim, float2 atlasSize, bool isMsdf, float pixelScale) {
    float sd = isMsdf ? msdfMedian(atlasSample.rgb) : atlasSample.a;
    bool premul = (prim.flags0.x & CYV_PRIM_FLAG_PREMULTIPLIED) != 0;

    // Compute screen pixel range from glyph UV span and the on-screen quad size
    float2 uvSpan = max(prim.uvRect.zw - prim.uvRect.xy, float2(1e-5, 1e-5));
    float2 unitRange = float2(prim.params1.y, prim.params1.y) / max(atlasSize, float2(1.0, 1.0));
    float2 screenTexSize = prim.rect.zw * pixelScale / uvSpan;
    float screenPxRange = max(0.5 * dot(unitRange, screenTexSize), 1.0);

    float screenPxDist = screenPxRange * (sd - 0.5);
    float fillAlpha = clamp(screenPxDist + 0.5, 0.0, 1.0);

    float4 outCol = float4(0.0, 0.0, 0.0, 0.0);

    // Optional outline stroke around glyph (width in layout pixels)
    if ((prim.flags0.x & CYV_PRIM_FLAG_GLYPH_OUTLINE) != 0 && prim.params0.x > 0.01) {
        float outlineAlpha = clamp(screenPxDist + prim.params0.x * pixelScale + 0.5, 0.0, 1.0);
        outCol = uiOverPremultiplied(outCol, uiToPremultiplied(prim.borderColor, premul) * outlineAlpha);
    }

    outCol = uiOverPremultiplied(outCol, uiToPremultiplied(prim.fillColor, premul) * fillAlpha);
    return outCol;
}
