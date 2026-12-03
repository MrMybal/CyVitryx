// UiComposite.slang — Unified UI SDF + MSDF + BackdropBlur + Custom IUiMaterial compositor.
// Compiles cleanly to SPIR-V 1.6 and runs headless in VulkanRunner or Cyveyl::UiOverlay.
//
// Tiled: each 16x16 pixel tile walks only the primitives binned to it (cyvitryx::buildTileBins), and a
// dispatch may cover a sub-range of primitives [range.x, range.y) so backdrop blurs can be inserted between
// segments. Blending happens in LINEAR light with PREMULTIPLIED alpha; with CYV_COMPOSITE_FLAG_SRGB_TARGET
// the RGBA8 UNORM target holds sRGB-encoded values that are decoded on read and encoded on write.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiComposite;

import CyVitryxShared;
import UiMaterialInterface;
import UiSdfPrimitives;
import UiMsdfText;
import UiEffectsLib;

[[vk::push_constant]] ConstantBuffer<GpuUiCompositePush> gPush;
[[vk::binding(0, 0)]] ConstantBuffer<GpuUiFrameUniforms> gFrame;
[[vk::binding(1, 0)]] StructuredBuffer<GpuUiPrimitive> gPrimitives;
[[vk::binding(2, 0)]] StructuredBuffer<GpuUiClipRect> gClips;
[[vk::binding(3, 0)]] StructuredBuffer<GpuUiMaterialUniforms> gMaterials;
[[vk::binding(4, 0)]] Texture2D<float4> gFontAtlas;
[[vk::binding(5, 0)]] Texture2D<float4> gBackdropTex;
[[vk::binding(6, 0)]] SamplerState gLinearSampler;
[[vk::binding(7, 0)]] [format("rgba8")] RWTexture2D<float4> gOutputTarget;
[[vk::binding(8, 0)]] StructuredBuffer<uint2> gTileRanges;   // per tile: first index, count
[[vk::binding(9, 0)]] StructuredBuffer<uint> gTileIndices;   // concatenated ascending primitive indices
[[vk::binding(10, 0)]] Texture2D<float4> gTextures[8];       // CYV_UI_MAX_TEXTURES image / viewport slots

// Constant-index access only: no descriptor-indexing feature is required.
float4 sampleUiTexture(uint slot, float2 uv) {
    switch (slot) {
    case 0: return gTextures[0].SampleLevel(gLinearSampler, uv, 0.0);
    case 1: return gTextures[1].SampleLevel(gLinearSampler, uv, 0.0);
    case 2: return gTextures[2].SampleLevel(gLinearSampler, uv, 0.0);
    case 3: return gTextures[3].SampleLevel(gLinearSampler, uv, 0.0);
    case 4: return gTextures[4].SampleLevel(gLinearSampler, uv, 0.0);
    case 5: return gTextures[5].SampleLevel(gLinearSampler, uv, 0.0);
    case 6: return gTextures[6].SampleLevel(gLinearSampler, uv, 0.0);
    default: return gTextures[7].SampleLevel(gLinearSampler, uv, 0.0);
    }
}

float2 uiTextureSize(uint slot) {
    uint w = 1, h = 1;
    switch (slot) {
    case 0: gTextures[0].GetDimensions(w, h); break;
    case 1: gTextures[1].GetDimensions(w, h); break;
    case 2: gTextures[2].GetDimensions(w, h); break;
    case 3: gTextures[3].GetDimensions(w, h); break;
    case 4: gTextures[4].GetDimensions(w, h); break;
    case 5: gTextures[5].GetDimensions(w, h); break;
    case 6: gTextures[6].GetDimensions(w, h); break;
    default: gTextures[7].GetDimensions(w, h); break;
    }
    return max(float2(w, h), float2(1.0, 1.0));
}

// Maps a destination coordinate of a 9-slice axis to source texels (insets shrink if the quad is too small).
float nineSliceAxis(float pos, float dstLen, float srcLen, float lo, float hi) {
    float k = min(1.0, dstLen / max(lo + hi, 1e-3));
    float dLo = lo * k;
    float dHi = hi * k;
    if (pos <= dLo) {
        return pos / max(k, 1e-3);
    }
    if (pos >= dstLen - dHi) {
        return srcLen - (dstLen - pos) / max(k, 1e-3);
    }
    float t = (pos - dLo) / max(dstLen - dLo - dHi, 1e-3);
    return lo + t * max(srcLen - lo - hi, 0.0);
}

float2 texturedPrimitiveUv(GpuUiPrimitive prim, float2 layoutP, uint slot) {
    float2 size = max(prim.rect.zw, float2(1e-3, 1e-3));
    float2 pos = clamp(layoutP - prim.rect.xy, float2(0.0, 0.0), size);
    if (prim.meta0.x == CYV_PRIM_NINE_SLICE) {
        float2 texSize = uiTextureSize(slot);
        float2 srcSize = max(prim.uvRect.zw - prim.uvRect.xy, float2(0.0, 0.0)) * texSize;
        float2 srcPx = float2(nineSliceAxis(pos.x, size.x, srcSize.x, prim.cornerRadii.x, prim.cornerRadii.z),
                              nineSliceAxis(pos.y, size.y, srcSize.y, prim.cornerRadii.y, prim.cornerRadii.w));
        return prim.uvRect.xy + srcPx / texSize;
    }
    return lerp(prim.uvRect.xy, prim.uvRect.zw, pos / size);
}

// Product of the coverages of every rounded clip of the primitive's clip chain.
float evalClipChain(GpuUiPrimitive prim, float2 pixelPos) {
    if ((prim.flags0.x & CYV_PRIM_FLAG_HAS_CLIP) == 0) {
        return 1.0;
    }
    float cov = 1.0;
    uint ci = prim.meta0.y;
    for (uint depth = 0; depth < CYV_UI_MAX_CLIP_DEPTH && ci < gPush.counts.y; ++depth) {
        GpuUiClipRect clip = gClips[ci];
        if (depth == 0 && clip.bounds.z > clip.bounds.x &&
            (pixelPos.x < clip.bounds.x || pixelPos.x > clip.bounds.z || pixelPos.y < clip.bounds.y ||
             pixelPos.y > clip.bounds.w)) {
            return 0.0; // outside the screen AABB of the whole chain
        }
        float2 lp = uiInverseAffine(clip.transform0, clip.transform1.zw, pixelPos);
        float2 halfSize = clip.rect.zw * 0.5;
        float d = sdRoundedBox(lp - (clip.rect.xy + halfSize), halfSize, clip.cornerRadii);
        cov *= uiSmoothCoverage(d * uiAffinePixelScale(clip.transform0), 1.0);
        if (cov <= 1e-4) {
            return 0.0;
        }
        // Parents are always emitted before their children: a parent index that is not smaller than the
        // current one (e.g. 0 in a value-initialized hand-built clip, CYV_INVALID_INDEX at the root) ends
        // the chain instead of re-applying the same clip up to CYV_UI_MAX_CLIP_DEPTH times.
        uint parent = clip.meta.x;
        if (parent >= ci) {
            break;
        }
        ci = parent;
    }
    return cov;
}

[shader("compute")]
[numthreads(8, 8, 1)]
public void csUiComposite(uint3 tid : SV_DispatchThreadID) {
    uint2 pix = tid.xy + gPush.origin.xy;
    uint outW, outH;
    gOutputTarget.GetDimensions(outW, outH);
    if (pix.x >= outW || pix.y >= outH) {
        return;
    }

    bool srgbTarget = (gPush.range.z & CYV_COMPOSITE_FLAG_SRGB_TARGET) != 0;
    float2 pixelPos = float2(pix) + 0.5;
    float2 screenUv = pixelPos / float2(outW, outH);
    uint atlasW, atlasH;
    gFontAtlas.GetDimensions(atlasW, atlasH);
    float2 atlasSize = float2(atlasW, atlasH);

    float4 stored = gOutputTarget[pix];
    float4 accum = uiPremultiply(srgbTarget ? float4(uiSrgbToLinear(stored.rgb), stored.a) : stored);

    uint tileSize = max(gPush.tiles.z, 1u);
    uint tx = pix.x / tileSize;
    uint ty = pix.y / tileSize;
    uint2 tileRange = (tx < gPush.tiles.x && ty < gPush.tiles.y) ? gTileRanges[ty * gPush.tiles.x + tx] : uint2(0, 0);

    for (uint j = 0; j < tileRange.y; ++j) {
        uint i = gTileIndices[tileRange.x + j];
        if (i < gPush.range.x) {
            continue;
        }
        if (i >= gPush.range.y || i >= gPush.counts.x) {
            break; // tile lists are sorted: nothing of this segment remains
        }
        GpuUiPrimitive prim = gPrimitives[i];

        // Coarse reject on the transformed screen AABB (shadow / outline / AA included)
        if (prim.bounds.z > prim.bounds.x &&
            (pixelPos.x < prim.bounds.x || pixelPos.x > prim.bounds.z || pixelPos.y < prim.bounds.y ||
             pixelPos.y > prim.bounds.w)) {
            continue;
        }

        float clipCov = evalClipChain(prim, pixelPos);
        if (clipCov <= 1e-4) {
            continue;
        }

        uint kind = prim.meta0.x;
        bool premul = (prim.flags0.x & CYV_PRIM_FLAG_PREMULTIPLIED) != 0;
        float2 layoutP = uiToLayoutPoint(prim, pixelPos);
        float pixelScale = uiPixelScale(prim);
        float4 primCol = float4(0.0, 0.0, 0.0, 0.0);

        if (kind == CYV_PRIM_MSDF_GLYPH || kind == CYV_PRIM_SDF_GLYPH) {
            float2 localUv = (layoutP - prim.rect.xy) / max(prim.rect.zw, float2(1e-3, 1e-3));
            if (localUv.x >= 0.0 && localUv.x <= 1.0 && localUv.y >= 0.0 && localUv.y <= 1.0) {
                float2 glyphUv = lerp(prim.uvRect.xy, prim.uvRect.zw, localUv);
                float4 tex = gFontAtlas.SampleLevel(gLinearSampler, glyphUv, 0.0);
                primCol = evalMsdfGlyph(tex, prim, atlasSize, kind == CYV_PRIM_MSDF_GLYPH, pixelScale);
            }
        } else {
            float2 localP = layoutP - (prim.rect.xy + prim.rect.zw * 0.5);
            UiShapeCoverage cov = evalSdfShape(prim, localP, pixelScale);
            float4 fillP = uiToPremultiplied(prim.fillColor, premul);

            // Textured quads: texel * tint (the runner remaps meta0.w to a bound slot, or INVALID)
            if ((kind == CYV_PRIM_IMAGE_QUAD || kind == CYV_PRIM_NINE_SLICE || kind == CYV_PRIM_VIEWPORT_EMBED) &&
                (prim.flags0.x & CYV_PRIM_FLAG_HAS_TEXTURE) != 0 && prim.meta0.w < gPush.counts.w &&
                cov.fill > 1e-4) {
                uint slot = prim.meta0.w;
                float4 texel = sampleUiTexture(slot, texturedPrimitiveUv(prim, layoutP, slot));
                fillP = uiToPremultiplied(texel, premul) * fillP;
            }

            // Materials REPLACE the base fill (opacity is already inside baseColor.a / applied once by
            // the material); shadow and border of the widget are kept around it.
            if ((kind == CYV_PRIM_BACKDROP_BLUR || kind == CYV_PRIM_CUSTOM_MATERIAL) &&
                prim.meta0.z < gPush.counts.z && cov.fill > 1e-4) {
                UiSurfaceInput surf;
                surf.pixelPos = pixelPos;
                surf.uv = saturate((layoutP - prim.rect.xy) / max(prim.rect.zw, float2(1.0, 1.0)));
                surf.localPos = localP;
                surf.rectSize = prim.rect.zw;
                surf.baseColor = uiUnpremultiply(fillP);
                surf.backdropColor = (kind == CYV_PRIM_BACKDROP_BLUR)
                                         ? gBackdropTex.SampleLevel(gLinearSampler, screenUv, 0.0)
                                         : uiUnpremultiply(accum);
                surf.sdfDistance = cov.distance;
                surf.elapsedTime = gFrame.timeAndDpi.x;
                surf.deltaTime = gFrame.timeAndDpi.y;
                surf.dpiScale = gFrame.timeAndDpi.z;
                surf.uniforms = gMaterials[prim.meta0.z];

                float4 matCol = evalBuiltInUiMaterial(surf);
                fillP = uiPremultiply(float4(matCol.rgb, saturate(matCol.a)));
            }

            primCol = uiComposeShape(prim, cov, fillP);
        }

        accum = uiOverPremultiplied(accum, primCol * clipCov);
    }

    float4 outCol = uiUnpremultiply(accum);
    // Frame-wide accessibility colorblind transform (linear light), once, in the last segment only
    if ((gPush.range.z & CYV_COMPOSITE_FLAG_POST_FX) != 0 && gFrame.accessibility.x != 0) {
        outCol.rgb = applyColorblindTransform(outCol.rgb, gFrame.accessibility.x, 1.0);
    }
    outCol = saturate(outCol);
    gOutputTarget[pix] = srgbTarget ? float4(uiLinearToSrgb(outCol.rgb), outCol.a) : outCol;
}
