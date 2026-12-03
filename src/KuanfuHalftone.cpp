#include "KuanfuCommon.h"
using namespace ffglex;

class KuanfuHalftone : public kuanfu::KuanfuBaseEffect {
public:
    KuanfuHalftone() {
        pShape     = AddOption("Pattern", { "Circle", "Square", "Diamond", "Line", "Cross", "Ring" }, 0);
        pDotSize   = AddRange("Dot Size", 11.0f, 4.0f, 40.0f, "px");
        pAngle     = AddRange("Angle", 28.0f, 0.0f, 180.0f, "deg");
        pColorMode = AddOption("Color Mode", { "MiniMax", "Original", "CMYK", "Duotone", "Monochrome" }, 0);
        pContrast  = AddRange("Contrast", 1.18f, 0.4f, 2.4f);
        pBlend     = AddRange("Orig Blend", 0.12f, 0.0f, 1.0f);
        pRipple    = AddRange("Wave Ripple", 0.24f, 0.0f, 1.0f);
        pSpin      = AddRange("Angle Drift", 0.18f, 0.0f, 1.0f);
        pPulse     = AddRange("Breath Pulse", 0.20f, 0.0f, 1.0f);
        pGrain     = AddRange("Print Grain", 0.06f, 0.0f, 0.35f);
        pSpeed     = AddRange("Speed", 1.0f, 0.0f, 3.0f);
        pInvert    = AddBool("Invert", false);
        pInk       = AddRGB("Ink Color", 1.0f, 0.353f, 0.212f);
        pBg        = AddRGB("Paper BG", 0.039f, 0.039f, 0.059f);
    }

    ~KuanfuHalftone() override = default;

    FFResult InitGL(const FFGLViewportStruct* vp) override {
        static const char* FS = R"(#version 410 core
uniform sampler2D uInput;
uniform vec2 MaxUV;
uniform vec2 uRes;
uniform float uTime;
uniform int uShape;
uniform float uDotSize;
uniform float uAngle;
uniform int uColorMode;
uniform float uContrast;
uniform float uBlend;
uniform float uRipple;
uniform float uSpin;
uniform float uPulse;
uniform float uGrain;
uniform int uInvert;
uniform vec3 uInk;
uniform vec3 uBg;

in vec2 uv;
in vec2 rawUv;
out vec4 fragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(234.34, 435.345));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

vec3 sampleStraight(vec2 nUv) {
    vec4 s = texture(uInput, clamp(nUv, 0.0, 1.0) * MaxUV);
    return s.a > 0.0001 ? clamp(s.rgb / s.a, 0.0, 1.0) : vec3(0.0);
}

float shapeField(vec2 p, float r, int shape) {
    if (shape == 0) return length(p) - r;
    if (shape == 1) return max(abs(p.x), abs(p.y)) - r * 0.92;
    if (shape == 2) return (abs(p.x) + abs(p.y)) * 0.74 - r;
    if (shape == 3) return abs(p.y) - r * 0.85;
    if (shape == 4) {
        float h = max(abs(p.x) - r * 1.05, abs(p.y) - r * 0.34);
        float v = max(abs(p.y) - r * 1.05, abs(p.x) - r * 0.34);
        return min(h, v);
    }
    return abs(length(p) - r * 0.78) - max(0.08, r * 0.22);
}

float screenMask(vec2 px, float angleDeg, float cellSize, float val) {
    float a = radians(angleDeg);
    mat2 rot = mat2(cos(a), -sin(a), sin(a), cos(a));
    vec2 rp = rot * px;
    vec2 cell = floor(rp / cellSize);
    vec2 local = fract(rp / cellSize) - 0.5;
    float pulse = 1.0 + sin(uTime * 3.1 + cell.x * 0.35 + cell.y * 0.25) * 0.14 * uPulse;
    float radius = clamp(sqrt(max(val, 0.0)) * 0.54 * pulse, 0.0, 0.68);
    return 1.0 - smoothstep(-0.04, 0.04, shapeField(local, radius, uShape));
}

void main() {
    float scale = max(uRes.y / 560.0, 0.5);
    float cell = max(uDotSize * scale, 3.0);
    vec2 px = rawUv * uRes;
    float rip = sin(rawUv.x * 16.0 - uTime * 2.6 + cos(rawUv.y * 8.0 + uTime) * 1.2) * cell * 0.65 * uRipple;
    vec3 src = sampleStraight((px + vec2(rip, -rip * 0.5)) / max(uRes, vec2(1.0)));
    vec4 exactRaw = texture(uInput, uv);
    vec3 srcExact = exactRaw.a > 0.0001 ? clamp(exactRaw.rgb / exactRaw.a, 0.0, 1.0) : vec3(0.0);

    float baseAngle = uAngle + uTime * 18.0 * uSpin;
    vec3 col;

    if (uColorMode == 2) {
        vec3 cmy = 1.0 - clamp((src - 0.5) * uContrast + 0.5, 0.0, 1.0);
        float k = min(cmy.r, min(cmy.g, cmy.b));
        vec3 cmyPure = (cmy - k) / max(1.0 - k, 0.001);
        col = vec3(0.95, 0.93, 0.89);
        col *= mix(vec3(1.0), vec3(0.12, 0.76, 0.94), screenMask(px, baseAngle + 15.0, cell, cmyPure.r));
        col *= mix(vec3(1.0), vec3(0.96, 0.24, 0.58), screenMask(px, baseAngle + 75.0, cell, cmyPure.g));
        col *= mix(vec3(1.0), vec3(0.98, 0.86, 0.14), screenMask(px, baseAngle + 0.0, cell, cmyPure.b));
        col *= mix(vec3(1.0), vec3(0.08, 0.08, 0.12), screenMask(px, baseAngle + 45.0, cell, k));
    } else {
        float luma = clamp((dot(src, vec3(0.2126, 0.7152, 0.0722)) - 0.5) * uContrast + 0.5, 0.0, 1.0);
        if (uInvert == 1) luma = 1.0 - luma;
        float m = screenMask(px, baseAngle, cell, luma);
        vec3 fg;
        if (uColorMode == 0) {
            fg = mix(vec3(0.24, 0.36, 0.98), vec3(1.0, 0.36, 0.21), smoothstep(0.18, 0.78, luma));
            fg = mix(fg, vec3(0.98, 0.95, 0.90), smoothstep(0.78, 1.0, luma));
        } else if (uColorMode == 1) {
            fg = src * 1.15;
        } else if (uColorMode == 3) {
            fg = uInk;
        } else {
            fg = vec3(0.95, 0.94, 0.91);
        }
        col = mix(uBg, fg, m);
    }

    float g = (hash21(floor(px) + fract(uTime * 13.0)) - 0.5) * uGrain;
    vec3 outCol = clamp(mix(clamp(col + g, 0.0, 1.0), srcExact, clamp(uBlend, 0.0, 1.0)), 0.0, 1.0);
    fragColor = vec4(outCol, 1.0);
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
        shader.Set("uShape", std::clamp((int)std::round(values[pShape]), 0, 5));
        shader.Set("uDotSize", values[pDotSize]);
        shader.Set("uAngle", values[pAngle]);
        shader.Set("uColorMode", std::clamp((int)std::round(values[pColorMode]), 0, 4));
        shader.Set("uContrast", values[pContrast]);
        shader.Set("uBlend", values[pBlend]);
        shader.Set("uRipple", values[pRipple]);
        shader.Set("uSpin", values[pSpin]);
        shader.Set("uPulse", values[pPulse]);
        shader.Set("uGrain", values[pGrain]);
        shader.Set("uInvert", values[pInvert] >= 0.5f ? 1 : 0);
        shader.Set("uInk", values[pInk], values[pInk + 1], values[pInk + 2]);
        shader.Set("uBg", values[pBg], values[pBg + 1], values[pBg + 2]);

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
    unsigned int pShape = 0, pDotSize = 0, pAngle = 0, pColorMode = 0, pContrast = 0, pBlend = 0;
    unsigned int pRipple = 0, pSpin = 0, pPulse = 0, pGrain = 0, pSpeed = 0, pInvert = 0, pInk = 0, pBg = 0;
};

static CFFGLPluginInfo PluginInfo(
    PluginFactory<KuanfuHalftone>,
    "KFHT",
    "KF Halftone",
    2, 2,
    1, 0,
    FF_EFFECT,
    "Animated Halftone dot, line, and CMYK separation screen for Resolume Arena",
    "Kuanfu Weimu FFGL"
);
