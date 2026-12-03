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

// Analytical SDF for an angular arc / radial gauge ring. A negative span (endAngle < startAngle) is a
// counter-clockwise arc and is drawn like the equivalent clockwise arc.
public float sdRadialGauge(float2 p, float outerRadius, float thickness, float startAngle, float endAngle) {
    float r = length(p);
    float innerRadius = max(0.0, outerRadius - thickness);
    float ringDist = max(r - outerRadius, innerRadius - r);

    float span = endAngle - startAngle;
    if (span < 0.0) {
        startAngle = endAngle;
        span = -span;
        endAngle = startAngle + span;
    }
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

// Approximated cubic Bezier curve SDF using 12 uniform segments. All points share one (isotropic) space.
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

// ---------------------------------------------------------------------------
// World transform helpers. GpuUiPrimitive::transform0/1 map a LAYOUT point p to the screen:
// screen = M * p + t. Shapes are evaluated in layout space, distances converted to screen pixels.
// ---------------------------------------------------------------------------
public float2 uiInverseAffine(float4 m, float2 t, float2 screenPos) {
    float det = m.x * m.w - m.y * m.z;
    if (abs(det) <= 1e-8) {
        // Degenerate (zero scale, e.g. an animated scale-0 widget): nothing is visible. A value-initialized
        // hand-built primitive / clip (all-zero matrix, empty bounds) is normalized to identity on the CPU
        // by cyvitryx::normalizeHandBuiltEntries() before it reaches this shader.
        return float2(1e9, 1e9);
    }
    float2 q = screenPos - t;
    return float2(m.w * q.x - m.y * q.y, -m.z * q.x + m.x * q.y) / det;
}

// Screen pixels per layout pixel (geometric mean of the axis scales) used to scale SDF distances for AA.
public float uiAffinePixelScale(float4 m) {
    return max(sqrt(abs(m.x * m.w - m.y * m.z)), 1e-4);
}

public float2 uiToLayoutPoint(GpuUiPrimitive prim, float2 pixelPos) {
    return uiInverseAffine(prim.transform0, prim.transform1.zw, pixelPos);
}

public float uiPixelScale(GpuUiPrimitive prim) {
    return uiAffinePixelScale(prim.transform0);
}

// Layout point relative to the primitive's rect center (in [-halfSize, +halfSize] inside the rect).
public float2 uiToLocalPoint(GpuUiPrimitive prim, float2 pixelPos) {
    return uiToLayoutPoint(prim, pixelPos) - (prim.rect.xy + prim.rect.zw * 0.5);
}

// Corner radii used by the box SDF of a primitive (9-slice stores its slice insets in cornerRadii).
public float4 uiShapeRadii(GpuUiPrimitive prim) {
    return (prim.meta0.x == CYV_PRIM_NINE_SLICE) ? float4(0.0, 0.0, 0.0, 0.0) : prim.cornerRadii;
}

// Coverage terms of an SDF primitive at one pixel; the compositor decides what fills the shape.
public struct UiShapeCoverage {
    public float distance;     // signed distance to the shape, screen pixels (< 0 inside)
    public float fill;         // fill coverage [0, 1]
    public float border;       // inner border stroke coverage [0, 1]
    public float4 shadow;      // premultiplied drop shadow color
};

// Evaluates fill / border / soft shadow coverage for SDF primitives (RoundedRect, Circle, RadialGauge, Bezier,
// textured quads). `localP` is the layout point relative to the rect center, `pixelScale` = uiPixelScale(prim).
public UiShapeCoverage evalSdfShape(GpuUiPrimitive prim, float2 localP, float pixelScale) {
    float2 halfSize = prim.rect.zw * 0.5;
    float4 radii = uiShapeRadii(prim);
    uint kind = prim.meta0.x;
    bool premul = (prim.flags0.x & CYV_PRIM_FLAG_PREMULTIPLIED) != 0;

    float d = 1e6;
    if (kind == CYV_PRIM_CIRCLE) {
        d = sdCircle(localP, min(halfSize.x, halfSize.y));
    } else if (kind == CYV_PRIM_RADIAL_GAUGE) {
        d = sdRadialGauge(localP, min(halfSize.x, halfSize.y), prim.params1.y, prim.params1.z, prim.params1.w);
    } else if (kind == CYV_PRIM_BEZIER_CURVE) {
        // Control points are normalized to the rect: bring them to (isotropic) layout pixels first.
        float2 size = prim.rect.zw;
        float2 c0 = (prim.uvRect.xy - 0.5) * size;
        float2 c1 = (prim.uvRect.zw - 0.5) * size;
        float2 c2 = (prim.cornerRadii.xy - 0.5) * size;
        float2 c3 = (prim.cornerRadii.zw - 0.5) * size;
        d = sdCubicBezier(localP, c0, c1, c2, c3) - max(prim.params0.x, 2.0) * 0.5;
    } else {
        d = sdRoundedBox(localP, halfSize, radii);
    }

    UiShapeCoverage cov;
    cov.distance = d * pixelScale;
    cov.fill = uiSmoothCoverage(cov.distance, 1.0);
    cov.border = 0.0;
    cov.shadow = float4(0.0, 0.0, 0.0, 0.0);

    // Soft drop shadow (underneath). Its falloff is part of the shape, so it scales with the transform.
    if ((prim.flags0.x & CYV_PRIM_FLAG_HAS_SHADOW) != 0 && prim.params0.y > 0.01) {
        float2 shadowP = localP - prim.params0.zw;
        float sd = sdRoundedBox(shadowP, halfSize, radii);
        float shadowAlpha = 1.0 - smoothstep(-prim.params0.y * 0.25, prim.params0.y, sd);
        cov.shadow = uiToPremultiplied(prim.shadowColor, premul) * shadowAlpha;
    }

    // Crisp inner border stroke
    if ((prim.flags0.x & CYV_PRIM_FLAG_HAS_BORDER) != 0 && prim.params0.x > 0.01) {
        float innerCov = uiSmoothCoverage((d + prim.params0.x) * pixelScale, 1.0);
        cov.border = saturate(cov.fill - innerCov);
    }
    return cov;
}

// Composes shadow, an explicit premultiplied fill and the border of a shape (premultiplied result).
public float4 uiComposeShape(GpuUiPrimitive prim, UiShapeCoverage cov, float4 fillPremul) {
    bool premul = (prim.flags0.x & CYV_PRIM_FLAG_PREMULTIPLIED) != 0;
    float4 result = cov.shadow;
    result = uiOverPremultiplied(result, fillPremul * cov.fill);
    if (cov.border > 0.0) {
        result = uiOverPremultiplied(result, uiToPremultiplied(prim.borderColor, premul) * cov.border);
    }
    return result;
}

// Convenience evaluator: fill + border + soft shadow with the primitive's own fill color.
// Returns a STRAIGHT-alpha linear color (kept for shader-library users).
public float4 evalSdfPrimitive(GpuUiPrimitive prim, float2 pixelPos, out float outSdfDist) {
    float scale = uiPixelScale(prim);
    UiShapeCoverage cov = evalSdfShape(prim, uiToLocalPoint(prim, pixelPos), scale);
    outSdfDist = cov.distance;
    bool premul = (prim.flags0.x & CYV_PRIM_FLAG_PREMULTIPLIED) != 0;
    return uiUnpremultiply(uiComposeShape(prim, cov, uiToPremultiplied(prim.fillColor, premul)));
}
