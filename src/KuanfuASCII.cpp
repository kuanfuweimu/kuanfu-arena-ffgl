#include "KuanfuCommon.h"
using namespace ffglex;

class KuanfuASCII : public kuanfu::KuanfuBaseEffect {
public:
    KuanfuASCII() {
        pCharset   = AddOption("Charset", { "Minimal", "Blocks", "Code", "Orient", "Dense" }, 0);
        pCellSize  = AddRange("Cell Size", 14.0f, 6.0f, 48.0f, "px");
        pColorMode = AddOption("Color Mode", { "MiniMax", "Original", "Duotone", "Monochrome", "Cyan" }, 0);
        pContrast  = AddRange("Contrast", 1.22f, 0.4f, 2.4f);
        pBlend     = AddRange("Orig Blend", 0.14f, 0.0f, 1.0f);
        pWave      = AddRange("Wave Motion", 0.25f, 0.0f, 1.0f);
        pShimmer   = AddRange("Shimmer", 0.16f, 0.0f, 1.0f);
        pScan      = AddRange("Scan Pulse", 0.26f, 0.0f, 1.0f);
        pSpeed     = AddRange("Speed", 1.0f, 0.0f, 3.0f);
        pInvert    = AddBool("Invert", false);
        pInk       = AddRGB("Ink Color", 1.0f, 0.353f, 0.212f);
        pBg        = AddRGB("BG Color", 0.031f, 0.031f, 0.051f);
    }

    ~KuanfuASCII() override = default;

    FFResult InitGL(const FFGLViewportStruct* vp) override {
        static const char* FS = R"(#version 410 core
uniform sampler2D uInput;
uniform sampler2D uAtlas;
uniform vec2 MaxUV;
uniform vec2 uRes;
uniform float uTime;
uniform float uCell;
uniform float uGlyphCount;
uniform int uColorMode;
uniform float uContrast;
uniform float uBlend;
uniform float uWave;
uniform float uShimmer;
uniform float uScan;
uniform int uInvert;
uniform vec3 uInk;
uniform vec3 uBg;

in vec2 uv;
in vec2 rawUv;
out vec4 fragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

vec3 sampleStraight(vec2 nUv) {
    vec4 s = texture(uInput, clamp(nUv, 0.0, 1.0) * MaxUV);
    return s.a > 0.0001 ? clamp(s.rgb / s.a, 0.0, 1.0) : vec3(0.0);
}

void main() {
    float scale = max(uRes.y / 560.0, 0.5);
    float cell = uCell * scale;
    vec2 cellPx = vec2(max(cell * 0.72, 4.0), max(cell, 5.0));
    vec2 grid = max(floor(uRes / cellPx), vec2(8.0));
    vec2 cellId = floor(rawUv * grid);
    vec2 cellUv = fract(rawUv * grid);

    vec2 sampleUv = (cellId + 0.5) / grid;
    float waveOff = sin(sampleUv.y * 10.0 - uTime * 2.4 + sampleUv.x * 4.0) * 0.012 * uWave;
    vec3 srcCell = sampleStraight(sampleUv + vec2(waveOff, 0.0));
    vec4 exactRaw = texture(uInput, uv);
    vec3 srcExact = exactRaw.a > 0.0001 ? clamp(exactRaw.rgb / exactRaw.a, 0.0, 1.0) : vec3(0.0);

    float luma = dot(srcCell, vec3(0.2126, 0.7152, 0.0722));
    luma = clamp((luma - 0.5) * uContrast + 0.5, 0.0, 1.0);
    if (uInvert == 1) luma = 1.0 - luma;

    float sh = (hash21(cellId + floor(uTime * 8.0)) - 0.5) * 0.24 * uShimmer;
    float scanPos = fract(uTime * 0.22);
    float scanBand = exp(-pow((rawUv.x - scanPos) * 7.5, 2.0)) * uScan;
    float lvl = clamp(luma + sh + scanBand * 0.32, 0.0, 0.999);

    float idx = floor(lvl * uGlyphCount);
    float glyph = texture(uAtlas, vec2((idx + cellUv.x) / uGlyphCount, cellUv.y)).r;

    vec3 fg;
    if (uColorMode == 0) {
        vec3 c1 = vec3(0.32, 0.28, 0.96);
        vec3 c2 = vec3(1.0, 0.36, 0.21);
        vec3 c3 = vec3(0.98, 0.95, 0.90);
        fg = lvl < 0.55 ? mix(c1, c2, lvl / 0.55) : mix(c2, c3, (lvl - 0.55) / 0.45);
    } else if (uColorMode == 1) {
        fg = srcCell * (0.75 + 0.5 * lvl);
    } else if (uColorMode == 2) {
        fg = uInk;
    } else if (uColorMode == 3) {
        fg = vec3(0.95, 0.94, 0.92);
    } else {
        fg = mix(vec3(0.06, 0.72, 0.78), vec3(0.76, 1.0, 0.96), lvl);
    }

    vec3 bg = uColorMode == 1 ? srcCell * 0.14 : uBg;
    vec3 asciiCol = mix(bg, fg, glyph) + vec3(1.0, 0.48, 0.32) * scanBand * 0.22 * glyph;
    vec3 outCol = clamp(mix(asciiCol, srcExact, clamp(uBlend, 0.0, 1.0)), 0.0, 1.0);
    fragColor = vec4(outCol, 1.0);
}
)";
        if (!shader.Compile(kuanfu::QUAD_VS, FS)) { DeInitGL(); return FF_FAIL; }
        if (!quad.Initialise()) { DeInitGL(); return FF_FAIL; }

        const std::wstring charsets[5] = {
            L" .:-=+*#%@",
            L" \u2591\u2592\u2593\u2588",
            L" 01/\\|+=#@",
            L" \u00B7\u4E00\u4E28\u5341\u5315\u516B\u53E3\u56DE\u5668",
            L" .'`^\",:;Il!i><~+_-?][}{1)(|/tfjrxnuvczXYUJCLQ0OZmwqpdbkhao*#MW&8%B@$"
        };
        for (int i = 0; i < 5; ++i) {
            glyphCounts[i] = (int)charsets[i].size();
            bool isCJK = (i == 3);
            int fontPx = isCJK ? 42 : 48;
            atlases[i] = kuanfu::BakeGlyphStripTexture(charsets[i], isCJK, 48, 64, fontPx, true);
        }
        return CFFGLPlugin::InitGL(vp);
    }

    FFResult ProcessOpenGL(ProcessOpenGLStruct* pGL) override {
        if (pGL->numInputTextures < 1 || pGL->inputTextures[0] == nullptr) return FF_FAIL;

        float t = StepTime(values[pSpeed]);
        int cs = std::clamp((int)std::round(values[pCharset]), 0, 4);

        ScopedShaderBinding shaderBinding(shader.GetGLID());
        ScopedSamplerActivation act0(0);
        Scoped2DTextureBinding bind0(pGL->inputTextures[0]->Handle);
        ScopedSamplerActivation act1(1);
        Scoped2DTextureBinding bind1(atlases[cs]);

        FFGLTexCoords maxCoords = GetMaxGLTexCoords(*pGL->inputTextures[0]);
        shader.Set("uInput", 0);
        shader.Set("uAtlas", 1);
        shader.Set("MaxUV", maxCoords.s, maxCoords.t);
        shader.Set("uRes", (float)currentViewport.width, (float)currentViewport.height);
        shader.Set("uTime", t);
        shader.Set("uCell", values[pCellSize]);
        shader.Set("uGlyphCount", (float)glyphCounts[cs]);
        shader.Set("uColorMode", std::clamp((int)std::round(values[pColorMode]), 0, 4));
        shader.Set("uContrast", values[pContrast]);
        shader.Set("uBlend", values[pBlend]);
        shader.Set("uWave", values[pWave]);
        shader.Set("uShimmer", values[pShimmer]);
        shader.Set("uScan", values[pScan]);
        shader.Set("uInvert", values[pInvert] >= 0.5f ? 1 : 0);
        shader.Set("uInk", values[pInk], values[pInk + 1], values[pInk + 2]);
        shader.Set("uBg", values[pBg], values[pBg + 1], values[pBg + 2]);

        quad.Draw();
        return FF_SUCCESS;
    }

    FFResult DeInitGL() override {
        shader.FreeGLResources();
        quad.Release();
        for (int i = 0; i < 5; ++i) {
            if (atlases[i]) { glDeleteTextures(1, &atlases[i]); atlases[i] = 0; }
        }
        return FF_SUCCESS;
    }

private:
    FFGLShader shader;
    FFGLScreenQuad quad;
    GLuint atlases[5] = {};
    int glyphCounts[5] = {};
    unsigned int pCharset = 0, pCellSize = 0, pColorMode = 0, pContrast = 0, pBlend = 0;
    unsigned int pWave = 0, pShimmer = 0, pScan = 0, pSpeed = 0, pInvert = 0, pInk = 0, pBg = 0;
};

static CFFGLPluginInfo PluginInfo(
    PluginFactory<KuanfuASCII>,
    "KFAS",
    "KF ASCII Matrix",
    2, 2,
    1, 0,
    FF_EFFECT,
    "Animated ASCII & Orient glyph matrix effect for Resolume Arena",
    "Kuanfu Weimu FFGL"
);
