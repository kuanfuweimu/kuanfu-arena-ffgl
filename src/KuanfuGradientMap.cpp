#include "KuanfuCommon.h"
using namespace ffglex;

class KuanfuGradientMap : public kuanfu::KuanfuBaseEffect {
public:
    KuanfuGradientMap() {
        pPreset    = AddOption("Preset", {
            "Custom 4-Stop",
            "Thermal",
            "Cyber Acid",
            "MiniMax",
            "Chrome",
            "Vaporwave",
            "Infrared",
            "Toxic",
            "Cobalt Gold"
        }, 0);
        pSource    = AddOption("Source", { "Luminance", "Avg RGB", "Max RGB", "Saturation", "Hue" }, 0);
        pCurve     = AddOption("Curve", { "Smooth", "Linear", "Stepped", "Hard Bands" }, 0);
        pBlackPt   = AddRange("Black Point", 0.0f, 0.0f, 0.95f);
        pWhitePt   = AddRange("White Point", 1.0f, 0.05f, 1.0f);
        pGamma     = AddRange("Gamma", 1.0f, 0.25f, 3.0f);
        pContrast  = AddRange("Contrast", 1.0f, 0.2f, 2.5f);
        pRepeat    = AddRange("Repeat", 1.0f, 1.0f, 8.0f, "x");
        pPhase     = AddRange("Phase", 0.0f, 0.0f, 1.0f);
        pSpeed     = AddRange("Flow Speed", 0.0f, -2.0f, 2.0f);
        pSteps     = AddRange("Steps", 6.0f, 2.0f, 24.0f);
        pMirror    = AddBool("Mirror Wrap", false);
        pReverse   = AddBool("Reverse", false);
        pDither    = AddRange("Dither", 0.20f, 0.0f, 1.0f);
        pBlendMode = AddOption("Blend Mode", { "Normal", "Keep Luma", "Screen", "Overlay", "Multiply", "Add" }, 0);
        pMix       = AddRange("Mix", 1.0f, 0.0f, 1.0f);

        // Default Custom 4-Stop palette: deep indigo -> electric blue -> coral orange -> warm ivory
        pStop0     = AddRGB("Shadow",    0.04f, 0.03f, 0.12f);
        pStop1     = AddRGB("Mid Low",   0.18f, 0.28f, 0.96f);
        pStop2     = AddRGB("Mid High",  1.00f, 0.34f, 0.18f);
        pStop3     = AddRGB("Highlight", 0.99f, 0.96f, 0.88f);
        pMid1Pos   = AddRange("Mid Low Pos",  0.33f, 0.05f, 0.90f);
        pMid2Pos   = AddRange("Mid High Pos", 0.67f, 0.10f, 0.95f);
    }

    ~KuanfuGradientMap() override = default;

    FFResult InitGL(const FFGLViewportStruct* vp) override {
        static const char* FS = R"(#version 410 core
uniform sampler2D uInput;
uniform vec2 uRes;
uniform float uTime;
uniform int uPreset;
uniform int uSource;
uniform int uCurve;
uniform float uBlackPt;
uniform float uWhitePt;
uniform float uGamma;
uniform float uContrast;
uniform float uRepeat;
uniform float uPhase;
uniform float uSteps;
uniform int uMirror;
uniform int uReverse;
uniform float uDither;
uniform int uBlendMode;
uniform float uMix;
uniform vec3 uStop0;
uniform vec3 uStop1;
uniform vec3 uStop2;
uniform vec3 uStop3;
uniform float uMid1Pos;
uniform float uMid2Pos;

in vec2 uv;
in vec2 rawUv;
out vec4 fragColor;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 rgbToHsv(vec3 c) {
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    float d = q.x - min(q.w, q.y);
    float e = 1.0e-5;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

float extractSource(vec3 c, int mode) {
    if (mode == 0) return dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (mode == 1) return (c.r + c.g + c.b) / 3.0;
    if (mode == 2) return max(c.r, max(c.g, c.b));
    vec3 hsv = rgbToHsv(c);
    if (mode == 3) return hsv.y;
    return hsv.x;
}

vec3 mixColor(vec3 a, vec3 b, float t, bool linearLight) {
    t = clamp(t, 0.0, 1.0);
    if (!linearLight) return mix(a, b, t);
    vec3 la = pow(max(a, vec3(0.0)), vec3(2.2));
    vec3 lb = pow(max(b, vec3(0.0)), vec3(2.2));
    return pow(max(mix(la, lb, t), vec3(0.0)), vec3(1.0 / 2.2));
}

void getPalette(int preset, out vec3 c0, out vec3 c1, out vec3 c2, out vec3 c3, out float p1, out float p2) {
    p1 = 0.33;
    p2 = 0.67;
    if (preset == 0) {
        c0 = uStop0; c1 = uStop1; c2 = uStop2; c3 = uStop3;
        p1 = clamp(uMid1Pos, 0.02, 0.94);
        p2 = clamp(max(uMid2Pos, p1 + 0.04), 0.06, 0.98);
    } else if (preset == 1) {
        // Thermal
        c0 = vec3(0.04, 0.02, 0.22);
        c1 = vec3(0.68, 0.06, 0.48);
        c2 = vec3(0.99, 0.46, 0.04);
        c3 = vec3(1.00, 0.98, 0.76);
        p1 = 0.32; p2 = 0.68;
    } else if (preset == 2) {
        // Cyber Acid
        c0 = vec3(0.04, 0.02, 0.10);
        c1 = vec3(0.10, 0.28, 0.98);
        c2 = vec3(0.02, 0.92, 0.78);
        c3 = vec3(0.88, 1.00, 0.18);
        p1 = 0.34; p2 = 0.68;
    } else if (preset == 3) {
        // MiniMax
        c0 = vec3(0.03, 0.03, 0.08);
        c1 = vec3(0.24, 0.36, 0.98);
        c2 = vec3(1.00, 0.36, 0.21);
        c3 = vec3(0.98, 0.95, 0.90);
        p1 = 0.30; p2 = 0.72;
    } else if (preset == 4) {
        // Chrome Iridescent
        c0 = vec3(0.05, 0.06, 0.09);
        c1 = vec3(0.42, 0.56, 0.76);
        c2 = vec3(0.92, 0.32, 0.74);
        c3 = vec3(0.97, 0.98, 1.00);
        p1 = 0.36; p2 = 0.66;
    } else if (preset == 5) {
        // Vaporwave Sunset
        c0 = vec3(0.08, 0.02, 0.20);
        c1 = vec3(0.84, 0.14, 0.52);
        c2 = vec3(1.00, 0.62, 0.24);
        c3 = vec3(1.00, 0.93, 0.84);
        p1 = 0.35; p2 = 0.70;
    } else if (preset == 6) {
        // Infrared
        c0 = vec3(0.02, 0.01, 0.02);
        c1 = vec3(0.45, 0.02, 0.08);
        c2 = vec3(0.98, 0.16, 0.12);
        c3 = vec3(1.00, 0.97, 0.96);
        p1 = 0.30; p2 = 0.66;
    } else if (preset == 7) {
        // Toxic Emerald
        c0 = vec3(0.02, 0.04, 0.03);
        c1 = vec3(0.04, 0.38, 0.24);
        c2 = vec3(0.18, 0.95, 0.42);
        c3 = vec3(0.88, 1.00, 0.90);
        p1 = 0.32; p2 = 0.68;
    } else {
        // Cobalt Gold
        c0 = vec3(0.02, 0.04, 0.16);
        c1 = vec3(0.04, 0.24, 0.88);
        c2 = vec3(0.96, 0.74, 0.22);
        c3 = vec3(1.00, 0.98, 0.90);
        p1 = 0.36; p2 = 0.70;
    }
}

vec3 sampleGradient(float t, vec3 c0, vec3 c1, vec3 c2, vec3 c3, float p1, float p2, int curve, float steps) {
    float x = clamp(t, 0.0, 1.0);
    if (curve == 2) {
        float s = max(floor(steps + 0.5), 2.0);
        x = floor(x * s) / max(s - 1.0, 1.0);
        x = clamp(x, 0.0, 1.0);
    } else if (curve == 3) {
        float b1 = p1 * 0.5;
        float b2 = (p1 + p2) * 0.5;
        float b3 = (p2 + 1.0) * 0.5;
        vec3 col = mix(c0, c1, smoothstep(b1 - 0.008, b1 + 0.008, x));
        col = mix(col, c2, smoothstep(b2 - 0.008, b2 + 0.008, x));
        col = mix(col, c3, smoothstep(b3 - 0.008, b3 + 0.008, x));
        return col;
    }

    bool smoothMode = (curve == 0);
    if (x < p1) {
        float k = x / max(p1, 0.001);
        if (smoothMode) k = smoothstep(0.0, 1.0, k);
        return mixColor(c0, c1, k, smoothMode);
    } else if (x < p2) {
        float k = (x - p1) / max(p2 - p1, 0.001);
        if (smoothMode) k = smoothstep(0.0, 1.0, k);
        return mixColor(c1, c2, k, smoothMode);
    } else {
        float k = (x - p2) / max(1.0 - p2, 0.001);
        if (smoothMode) k = smoothstep(0.0, 1.0, k);
        return mixColor(c2, c3, k, smoothMode);
    }
}

vec3 applyBlend(vec3 base, vec3 mapped, int mode) {
    if (mode == 0) return mapped;
    if (mode == 1) {
        // Keep Luma (YCbCr chroma transfer)
        float origY = dot(base, vec3(0.2126, 0.7152, 0.0722));
        float mapY  = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
        return clamp(vec3(origY) + (mapped - vec3(mapY)), 0.0, 1.0);
    }
    if (mode == 2) return 1.0 - (1.0 - base) * (1.0 - mapped); // Screen
    if (mode == 3) {
        // Overlay
        vec3 lo = 2.0 * base * mapped;
        vec3 hi = 1.0 - 2.0 * (1.0 - base) * (1.0 - mapped);
        return mix(lo, hi, step(0.5, base));
    }
    if (mode == 4) return base * mapped; // Multiply
    return clamp(base + mapped, 0.0, 1.0); // Add
}

void main() {
    vec4 raw = texture(uInput, uv);
    float alpha = clamp(raw.a, 0.0, 1.0);
    vec3 src = alpha > 0.0001 ? clamp(raw.rgb / alpha, 0.0, 1.0) : vec3(0.0);

    float v = extractSource(src, uSource);

    // Input levels (Black/White Point), Contrast, Gamma
    float lo = min(uBlackPt, uWhitePt - 0.01);
    float hi = max(uWhitePt, lo + 0.01);
    v = clamp((v - lo) / (hi - lo), 0.0, 1.0);
    v = clamp((v - 0.5) * uContrast + 0.5, 0.0, 1.0);
    v = pow(max(v, 0.0), 1.0 / max(uGamma, 0.05));

    // Repeat + Phase + Flow animation
    float t = v * max(uRepeat, 1.0) + uPhase + uTime * 0.25;
    if (uMirror == 1) {
        float f = fract(t * 0.5) * 2.0;
        t = (f > 1.0) ? (2.0 - f) : f;
    } else {
        if (uRepeat > 1.0001 || abs(uPhase) > 0.0001 || abs(uTime) > 0.0001) {
            t = fract(t);
        } else {
            t = clamp(t, 0.0, 1.0);
        }
    }

    if (uReverse == 1) t = 1.0 - t;

    vec3 c0, c1, c2, c3;
    float p1, p2;
    getPalette(uPreset, c0, c1, c2, c3, p1, p2);

    vec3 mapped = sampleGradient(t, c0, c1, c2, c3, p1, p2, uCurve, uSteps);

    // Subtle triangular dither to eliminate 8-bit banding on stage LED walls
    if (uDither > 0.001) {
        vec2 px = floor(rawUv * max(uRes, vec2(1.0)));
        float n = hash12(px) + hash12(px + vec2(17.3, 41.7)) - 1.0;
        mapped = clamp(mapped + n * (uDither * 0.018), 0.0, 1.0);
    }

    vec3 blended = applyBlend(src, mapped, uBlendMode);
    vec3 outCol = clamp(mix(src, blended, clamp(uMix, 0.0, 1.0)), 0.0, 1.0);

    // Output premultiplied RGBA to preserve Resolume Arena 7 alpha compositing cleanly
    fragColor = vec4(outCol * alpha, alpha);
}
)";
        if (!shader.Compile(kuanfu::QUAD_VS, FS)) { DeInitGL(); return FF_FAIL; }
        if (!quad.Initialise()) { DeInitGL(); return FF_FAIL; }
        return CFFGLPlugin::InitGL(vp);
    }

    FFResult ProcessOpenGL(ProcessOpenGLStruct* pGL) override {
        if (pGL->numInputTextures < 1 || pGL->inputTextures[0] == nullptr) return FF_FAIL;

        float t = StepTime(values[pSpeed]);
        ScopedShaderBinding shaderBinding(shader.GetGLID());
        ScopedSamplerActivation act0(0);
        Scoped2DTextureBinding bind0(pGL->inputTextures[0]->Handle);

        FFGLTexCoords maxCoords = GetMaxGLTexCoords(*pGL->inputTextures[0]);
        shader.Set("uInput", 0);
        shader.Set("MaxUV", maxCoords.s, maxCoords.t);
        shader.Set("uRes", (float)currentViewport.width, (float)currentViewport.height);
        shader.Set("uTime", t);
        shader.Set("uPreset", std::clamp((int)std::round(values[pPreset]), 0, 8));
        shader.Set("uSource", std::clamp((int)std::round(values[pSource]), 0, 4));
        shader.Set("uCurve", std::clamp((int)std::round(values[pCurve]), 0, 3));
        shader.Set("uBlackPt", values[pBlackPt]);
        shader.Set("uWhitePt", values[pWhitePt]);
        shader.Set("uGamma", values[pGamma]);
        shader.Set("uContrast", values[pContrast]);
        shader.Set("uRepeat", values[pRepeat]);
        shader.Set("uPhase", values[pPhase]);
        shader.Set("uSteps", values[pSteps]);
        shader.Set("uMirror", values[pMirror] >= 0.5f ? 1 : 0);
        shader.Set("uReverse", values[pReverse] >= 0.5f ? 1 : 0);
        shader.Set("uDither", values[pDither]);
        shader.Set("uBlendMode", std::clamp((int)std::round(values[pBlendMode]), 0, 5));
        shader.Set("uMix", values[pMix]);
        shader.Set("uStop0", values[pStop0], values[pStop0 + 1], values[pStop0 + 2]);
        shader.Set("uStop1", values[pStop1], values[pStop1 + 1], values[pStop1 + 2]);
        shader.Set("uStop2", values[pStop2], values[pStop2 + 1], values[pStop2 + 2]);
        shader.Set("uStop3", values[pStop3], values[pStop3 + 1], values[pStop3 + 2]);
        shader.Set("uMid1Pos", values[pMid1Pos]);
        shader.Set("uMid2Pos", values[pMid2Pos]);

        quad.Draw();
        return FF_SUCCESS;
    }

    FFResult DeInitGL() override {
        shader.FreeGLResources();
        quad.Release();
        return FF_SUCCESS;
    }

private:
    FFGLShader shader;
    FFGLScreenQuad quad;
    unsigned int pPreset = 0, pSource = 0, pCurve = 0, pBlackPt = 0, pWhitePt = 0;
    unsigned int pGamma = 0, pContrast = 0, pRepeat = 0, pPhase = 0, pSpeed = 0;
    unsigned int pSteps = 0, pMirror = 0, pReverse = 0, pDither = 0, pBlendMode = 0, pMix = 0;
    unsigned int pStop0 = 0, pStop1 = 0, pStop2 = 0, pStop3 = 0, pMid1Pos = 0, pMid2Pos = 0;
};

static CFFGLPluginInfo PluginInfo(
    PluginFactory<KuanfuGradientMap>,
    "KFGM",
    "KF Gradient Map",
    2, 2,
    1, 0,
    FF_EFFECT,
    "4-stop Gradient Map with stage presets, phase flow, posterize steps & alpha-safe blending for Resolume Arena",
    "Kuanfu Weimu FFGL"
);
