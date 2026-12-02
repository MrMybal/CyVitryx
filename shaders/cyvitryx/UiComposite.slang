// UiComposite.slang — Unified UI SDF + MSDF + BackdropBlur + Custom IUiMaterial compositor.
// Compiles cleanly to SPIR-V 1.6 and runs headless in VulkanRunner or Cyveyl::UiOverlay.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiComposite;

import CyVitryxShared;
import UiMaterialInterface;
import UiSdfPrimitives;
import UiMsdfText;
import UiEffectsLib;

public struct UiCompositePush {
    public uint primitiveCount;
    public uint clipCount;
    public uint materialCount;
    public uint reserved;
};

[[vk::push_constant]] ConstantBuffer<UiCompositePush> gPush;
[[vk::binding(0, 0)]] ConstantBuffer<GpuUiFrameUniforms> gFrame;
[[vk::binding(1, 0)]] StructuredBuffer<GpuUiPrimitive> gPrimitives;
[[vk::binding(2, 0)]] StructuredBuffer<GpuUiClipRect> gClips;
[[vk::binding(3, 0)]] StructuredBuffer<GpuUiMaterialUniforms> gMaterials;
[[vk::binding(4, 0)]] Texture2D<float4> gFontAtlas;
[[vk::binding(5, 0)]] Texture2D<float4> gBackdropTex;
[[vk::binding(6, 0)]] SamplerState gLinearSampler;
[[vk::binding(7, 0)]] RWTexture2D<float4> gOutputTarget;

[shader("compute")]
[numthreads(8, 8, 1)]
public void csUiComposite(uint3 tid : SV_DispatchThreadID) {
    uint outW, outH;
    gOutputTarget.GetDimensions(outW, outH);
    if (tid.x >= outW || tid.y >= outH) {
        return;
    }

    float2 pixelPos = float2(tid.xy) + 0.5;
    float2 screenUv = pixelPos * gFrame.viewport.zw;
    uint atlasW, atlasH;
    gFontAtlas.GetDimensions(atlasW, atlasH);
    float2 atlasSize = float2(atlasW, atlasH);

    float4 accum = gOutputTarget[tid.xy];
    float4 backdropCol = gBackdropTex.SampleLevel(gLinearSampler, screenUv, 0.0);

    for (uint i = 0; i < gPush.primitiveCount; ++i) {
        GpuUiPrimitive prim = gPrimitives[i];

        // Coarse bounding reject (accounts for drop shadow expansion)
        float pad = max(prim.params0.y + max(abs(prim.params0.z), abs(prim.params0.w)), 2.0);
        if (pixelPos.x < prim.rect.x - pad || pixelPos.x > prim.rect.x + prim.rect.z + pad ||
            pixelPos.y < prim.rect.y - pad || pixelPos.y > prim.rect.y + prim.rect.w + pad) {
            continue;
        }

        // Rounded clip mask test
        float clipCov = 1.0;
        if ((prim.flags0.x & CYV_PRIM_FLAG_HAS_CLIP) != 0 && prim.meta0.y < gPush.clipCount) {
            GpuUiClipRect clip = gClips[prim.meta0.y];
            float2 clipHalf = clip.rect.zw * 0.5;
            float2 clipLocal = pixelPos - (clip.rect.xy + clipHalf);
            float cd = sdRoundedBox(clipLocal, clipHalf, clip.cornerRadii);
            clipCov = uiSmoothCoverage(cd, 1.0);
            if (clipCov <= 1e-4) {
                continue;
            }
        }

        uint kind = prim.meta0.x;
        float4 primCol = float4(0.0, 0.0, 0.0, 0.0);

        if (kind == CYV_PRIM_MSDF_GLYPH || kind == CYV_PRIM_SDF_GLYPH) {
            float2 localUv = (pixelPos - prim.rect.xy) / max(prim.rect.zw, float2(1.0, 1.0));
            if (localUv.x >= 0.0 && localUv.x <= 1.0 && localUv.y >= 0.0 && localUv.y <= 1.0) {
                float2 glyphUv = lerp(prim.uvRect.xy, prim.uvRect.zw, localUv);
                float4 tex = gFontAtlas.SampleLevel(gLinearSampler, glyphUv, 0.0);
                primCol = evalMsdfGlyph(tex, prim, atlasSize, kind == CYV_PRIM_MSDF_GLYPH);
            }
        } else {
            float sdfDist = 0.0;
            float4 baseCol = evalSdfPrimitive(prim, pixelPos, sdfDist);

            if ((kind == CYV_PRIM_BACKDROP_BLUR || kind == CYV_PRIM_CUSTOM_MATERIAL) &&
                prim.meta0.z < gPush.materialCount) {
                float maskCov = uiSmoothCoverage(sdfDist, 1.0);
                if (maskCov > 1e-4) {
                    UiSurfaceInput surf;
                    surf.pixelPos = pixelPos;
                    surf.uv = saturate((pixelPos - prim.rect.xy) / max(prim.rect.zw, float2(1.0, 1.0)));
                    surf.localPos = uiToLocalPoint(prim, pixelPos);
                    surf.rectSize = prim.rect.zw;
                    surf.baseColor = prim.fillColor;
                    surf.backdropColor = backdropCol;
                    surf.sdfDistance = sdfDist;
                    surf.elapsedTime = gFrame.timeAndDpi.x;
                    surf.deltaTime = gFrame.timeAndDpi.y;
                    surf.dpiScale = gFrame.timeAndDpi.z;
                    surf.uniforms = gMaterials[prim.meta0.z];

                    float4 matCol = evalBuiltInUiMaterial(surf);
                    matCol.a *= maskCov;
                    primCol = uiAlphaOver(baseCol, matCol);
                } else {
                    primCol = baseCol;
                }
            } else {
                primCol = baseCol;
            }
        }

        primCol.a *= clipCov;
        if (primCol.a > 1e-4) {
            accum = uiAlphaOver(accum, primCol);
        }
    }

    // Global accessibility colorblind transform if enabled in FrameUniforms
    if (gFrame.accessibility.x != 0) {
        accum.rgb = applyColorblindTransform(accum.rgb, gFrame.accessibility.x, 1.0);
    }

    gOutputTarget[tid.xy] = accum;
}
