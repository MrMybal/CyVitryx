// UiSdfPrimitives.slang — Analytical resolution-independent SDF UI shapes:
// Rounded rectangles (4 independent radii), borders, soft shadows, circles, radial gauges, Bezier curves.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiSdfPrimitives;

import CyVitryxShared;
import UiMaterialInterface;

// Analytical SDF for a box centered at origin with 4 corner radii: (tl, tr, br, bl).
public float sdRoundedBox(float2 p, float2 halfSize, float4 radii) {
    float rTop = (p.x > 0.0) ? radii.y : radii.x;
    float rBot = (p.x > 0.0) ? radii.z : radii.w;
    float r = (p.y > 0.0) ? rBot : rTop;
    r = clamp(r, 0.0, min(halfSize.x, halfSize.y));
    float2 q = abs(p) - halfSize + float2(r, r);
    return min(max(q.x, q.y), 0.0) + length(max(q, float2(0.0, 0.0))) - r;
}

public float sdCircle(float2 p, float radius) {
    return length(p) - radius;
}

public float sdSegment(float2 p, float2 a, float2 b) {
    float2 pa = p - a;
    float2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h);
}

// Analytical SDF for an angular arc / radial gauge ring.
public float sdRadialGauge(float2 p, float outerRadius, float thickness, float startAngle, float endAngle) {
    float r = length(p);
    float innerRadius = max(0.0, outerRadius - thickness);
    float ringDist = max(r - outerRadius, innerRadius - r);

    float span = endAngle - startAngle;
    if (span >= 6.28318) {
        return ringDist;
    }
    if (span <= 1e-4) {
        return 1e5;
    }

    float angle = atan2(p.y, p.x);
    float rel = angle - startAngle;
    // Wrap rel into [0, 2*pi)
    const float twoPi = 6.2831853;
    rel = rel - twoPi * floor(rel / twoPi);
    if (rel <= span) {
        return ringDist;
    }

    // Distance to the two rounded end caps
    float midR = 0.5 * (outerRadius + innerRadius);
    float capR = 0.5 * thickness;
    float2 capA = float2(cos(startAngle), sin(startAngle)) * midR;
    float2 capB = float2(cos(endAngle), sin(endAngle)) * midR;
    return min(length(p - capA), length(p - capB)) - capR;
}

// Approximated cubic Bezier curve SDF using 12 uniform segments.
public float sdCubicBezier(float2 p, float2 p0, float2 p1, float2 p2, float2 p3) {
    float minD = 1e9;
    float2 prev = p0;
    for (int i = 1; i <= 12; ++i) {
        float t = float(i) / 12.0;
        float s = 1.0 - t;
        float2 curr = (s * s * s) * p0 + (3.0 * s * s * t) * p1 + (3.0 * s * t * t) * p2 + (t * t * t) * p3;
        minD = min(minD, sdSegment(p, prev, curr));
        prev = curr;
    }
    return minD;
}

// Evaluates local point relative to widget rect with optional inverse 2D affine transform.
public float2 uiToLocalPoint(GpuUiPrimitive prim, float2 pixelPos) {
    float2 origin = prim.rect.xy;
    float2 size = prim.rect.zw;
    float2 pivotPx = origin + size * prim.transform1.xy;
    float2 q = pixelPos - pivotPx - prim.transform1.zw;
    float det = prim.transform0.x * prim.transform0.w - prim.transform0.y * prim.transform0.z;
    if (abs(det) > 1e-6) {
        float invDet = 1.0 / det;
        float2 invQ = float2(
             prim.transform0.w * q.x - prim.transform0.y * q.y,
            -prim.transform0.z * q.x + prim.transform0.x * q.y
        ) * invDet;
        return invQ + pivotPx - (origin + size * 0.5);
    }
    return pixelPos - (origin + size * 0.5);
}

// Evaluates fill + border + soft shadow for SDF primitives (RoundedRect, Circle, RadialGauge, Bezier).
public float4 evalSdfPrimitive(GpuUiPrimitive prim, float2 pixelPos, out float outSdfDist) {
    float2 halfSize = prim.rect.zw * 0.5;
    float2 localP = uiToLocalPoint(prim, pixelPos);
    uint kind = prim.meta0.x;

    float d = 1e6;
    if (kind == CYV_PRIM_CIRCLE) {
        d = sdCircle(localP, min(halfSize.x, halfSize.y));
    } else if (kind == CYV_PRIM_RADIAL_GAUGE) {
        d = sdRadialGauge(localP, min(halfSize.x, halfSize.y), prim.params1.y, prim.params1.z, prim.params1.w);
    } else if (kind == CYV_PRIM_BEZIER_CURVE) {
        float2 uvP = (localP + halfSize) / max(prim.rect.zw, float2(1.0, 1.0));
        float bd = sdCubicBezier(uvP, prim.uvRect.xy, prim.uvRect.zw, prim.cornerRadii.xy, prim.cornerRadii.zw);
        d = bd * min(prim.rect.z, prim.rect.w) - max(prim.params0.x, 2.0) * 0.5;
    } else {
        d = sdRoundedBox(localP, halfSize, prim.cornerRadii);
    }
    outSdfDist = d;

    float4 result = float4(0.0, 0.0, 0.0, 0.0);

    // 1. Soft drop shadow (outside/underneath)
    if ((prim.flags0.x & CYV_PRIM_FLAG_HAS_SHADOW) != 0 && prim.params0.y > 0.01) {
        float2 shadowP = localP - prim.params0.zw;
        float sd = sdRoundedBox(shadowP, halfSize, prim.cornerRadii);
        float shadowAlpha = 1.0 - smoothstep(-prim.params0.y * 0.25, prim.params0.y, sd);
        float4 shCol = float4(prim.shadowColor.rgb, prim.shadowColor.a * shadowAlpha);
        result = uiAlphaOver(result, shCol);
    }

    // 2. Main fill
    float fillCov = uiSmoothCoverage(d, 1.0);
    if (fillCov > 0.0) {
        float4 fillCol = float4(prim.fillColor.rgb, prim.fillColor.a * fillCov);
        result = uiAlphaOver(result, fillCol);
    }

    // 3. Crisp inner border stroke
    if ((prim.flags0.x & CYV_PRIM_FLAG_HAS_BORDER) != 0 && prim.params0.x > 0.01) {
        float bw = prim.params0.x;
        float innerCov = uiSmoothCoverage(d + bw, 1.0);
        float borderCov = saturate(fillCov - innerCov);
        if (borderCov > 0.0) {
            float4 bCol = float4(prim.borderColor.rgb, prim.borderColor.a * borderCov);
            result = uiAlphaOver(result, bCol);
        }
    }

    return result;
}
