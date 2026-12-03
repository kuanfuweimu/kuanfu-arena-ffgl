#pragma once

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <GL/glew.h>
    #include <windows.h>
#elif defined(__APPLE__)
    #ifndef GL_SILENCE_DEPRECATION
        #define GL_SILENCE_DEPRECATION
    #endif
    #include <CoreFoundation/CoreFoundation.h>
    #include <CoreGraphics/CoreGraphics.h>
    #include <CoreText/CoreText.h>
#endif

#include "FFGLSDK.h"
#include <vector>
#include <string>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <chrono>

namespace kuanfu {

// Shared full-screen quad vertex shader compatible with Resolume Arena 7 (OpenGL 4.1 core).
static const char* QUAD_VS = R"(#version 410 core
uniform vec2 MaxUV;
layout(location = 0) in vec4 vPosition;
layout(location = 1) in vec2 vUV;
out vec2 uv;
out vec2 rawUv;
void main() {
    gl_Position = vPosition;
    rawUv = vUV;
    uv = vUV * MaxUV;
}
)";

// Renders a horizontal Unicode glyph strip into an OpenGL RGBA8 texture (red channel = coverage).
// Uses native Windows GDI on Windows and CoreText/CoreGraphics on macOS — zero external font libs.
inline GLuint BakeGlyphStripTexture(const std::wstring& chars, bool isCJK, int cellW, int cellH, int fontPx, bool bold = true) {
    const int count = static_cast<int>(chars.size());
    if (count <= 0) return 0;
    const int W = cellW * count;
    const int H = cellH;

#if defined(_WIN32)
    const wchar_t* fontName = isCJK ? L"Microsoft YaHei" : L"Consolas";

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = H; // bottom-up DIB -> matches OpenGL bottom-left UV origin directly!
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP bmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(memDC, bmp);

    std::memset(bits, 0, static_cast<size_t>(W) * H * 4);

    HFONT font = CreateFontW(
        -fontPx, 0, 0, 0,
        bold ? FW_BOLD : FW_SEMIBOLD,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        fontName
    );
    HGDIOBJ oldFont = SelectObject(memDC, font);
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB(255, 255, 255));
    SetTextAlign(memDC, TA_CENTER | TA_TOP);

    TEXTMETRICW tm = {};
    GetTextMetricsW(memDC, &tm);
    int yTop = (cellH - tm.tmHeight) / 2;

    for (int i = 0; i < count; ++i) {
        wchar_t ch = chars[i];
        int cx = i * cellW + cellW / 2;
        TextOutW(memDC, cx, yTop, &ch, 1);
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    GLint prevTex = 0, prevAlign = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_BGRA, GL_UNSIGNED_BYTE, bits);
    glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));

    SelectObject(memDC, oldFont);
    DeleteObject(font);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);

    return tex;

#elif defined(__APPLE__)
    std::vector<uint8_t> raw(static_cast<size_t>(W) * H * 4, 0);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        raw.data(), W, H, 8, W * 4, colorSpace,
        static_cast<uint32_t>(kCGImageAlphaPremultipliedLast) | static_cast<uint32_t>(kCGBitmapByteOrder32Big)
    );
    CGColorSpaceRelease(colorSpace);
    if (!ctx) return 0;

    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextSetTextDrawingMode(ctx, kCGTextFill);

    CFStringRef primaryName = isCJK
        ? (bold ? CFSTR("PingFangSC-Semibold") : CFSTR("PingFangSC-Regular"))
        : (bold ? CFSTR("Menlo-Bold") : CFSTR("Menlo-Regular"));
    CTFontRef baseFont = CTFontCreateWithName(primaryName, static_cast<CGFloat>(fontPx), nullptr);
    if (!baseFont) {
        baseFont = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, static_cast<CGFloat>(fontPx), nullptr);
    }

    for (int i = 0; i < count; ++i) {
        UniChar uc = static_cast<UniChar>(chars[i]);
        CFStringRef str = CFStringCreateWithCharacters(kCFAllocatorDefault, &uc, 1);
        if (!str) continue;

        // Per-glyph fallback guarantees CJK and Unicode block characters render cleanly on every macOS install
        CTFontRef glyphFont = CTFontCreateForString(baseFont, str, CFRangeMake(0, 1));
        CTFontRef useFont = glyphFont ? glyphFont : baseFont;

        const void* keys[] = { kCTFontAttributeName, kCTForegroundColorFromContextAttributeName };
        const void* vals[] = { useFont, kCFBooleanTrue };
        CFDictionaryRef attrs = CFDictionaryCreate(
            kCFAllocatorDefault, keys, vals, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks
        );
        CFAttributedStringRef attrStr = CFAttributedStringCreate(kCFAllocatorDefault, str, attrs);
        CTLineRef line = CTLineCreateWithAttributedString(attrStr);

        CGFloat ascent = 0.0, descent = 0.0, leading = 0.0;
        double glyphW = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
        CGFloat drawX = static_cast<CGFloat>(i * cellW) + (static_cast<CGFloat>(cellW) - static_cast<CGFloat>(glyphW)) * 0.5;
        CGFloat baselineY = (static_cast<CGFloat>(cellH) - (ascent + descent)) * 0.5 + descent;

        CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
        CGContextSetTextPosition(ctx, drawX, baselineY);
        CTLineDraw(line, ctx);

        CFRelease(line);
        CFRelease(attrStr);
        CFRelease(attrs);
        if (glyphFont) CFRelease(glyphFont);
        CFRelease(str);
    }

    if (baseFont) CFRelease(baseFont);
    CGContextRelease(ctx);

    // CoreGraphics raw memory is top-down (row 0 = top); flip vertically to match OpenGL bottom-left UV origin.
    const size_t rowBytes = static_cast<size_t>(W) * 4;
    std::vector<uint8_t> flipped(static_cast<size_t>(H) * rowBytes, 0);
    for (int y = 0; y < H; ++y) {
        std::memcpy(
            flipped.data() + static_cast<size_t>(H - 1 - y) * rowBytes,
            raw.data() + static_cast<size_t>(y) * rowBytes,
            rowBytes
        );
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    GLint prevTex = 0, prevAlign = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));

    return tex;
#else
    (void)isCJK; (void)fontPx; (void)bold;
    return 0;
#endif
}

// Helper base class extending CFFGLPlugin with clean ranged/option/bool/RGB params and clock tracking.
class KuanfuBaseEffect : public CFFGLPlugin {
protected:
    struct ParamMeta {
        float minVal = 0.0f;
        float maxVal = 1.0f;
        bool isOption = false;
        bool isBool = false;
        std::vector<std::string> optionNames;
        std::string unit;
    };
    std::vector<ParamMeta> metas;
    std::vector<float> values;
    std::chrono::high_resolution_clock::time_point tStart;
    float simTime = 0.0f;
    float lastClock = 0.0f;
    bool hasExternalTime = false;
    float externalTime = 0.0f;

    KuanfuBaseEffect() {
        SetMinInputs(1);
        SetMaxInputs(1);
        SetTimeSupported(true);
        tStart = std::chrono::high_resolution_clock::now();
    }

    unsigned int AddRange(const char* name, float defVal, float minVal, float maxVal, const char* unit = "") {
        unsigned int id = static_cast<unsigned int>(values.size());
        float normDef = (maxVal > minVal) ? std::clamp((defVal - minVal) / (maxVal - minVal), 0.0f, 1.0f) : 0.0f;
        SetParamInfo(id, name, FF_TYPE_STANDARD, normDef);
        SetParamRange(id, minVal, maxVal);
        // Preserve actual ranged default value for FFGL 2.2 hosts (Resolume Arena 7)
        if (ParamInfo* pi = FindParamInfo(id)) {
            pi->defaultFloatVal = defVal;
        }
        ParamMeta m;
        m.minVal = minVal; m.maxVal = maxVal; m.unit = unit ? unit : "";
        metas.push_back(m);
        values.push_back(defVal);
        return id;
    }

    unsigned int AddOption(const char* name, const std::vector<std::string>& opts, int defaultIdx = 0) {
        unsigned int id = static_cast<unsigned int>(values.size());
        SetOptionParamInfo(id, name, static_cast<unsigned int>(opts.size()), static_cast<float>(defaultIdx));
        for (unsigned int i = 0; i < opts.size(); ++i) {
            SetParamElementInfo(id, i, opts[i].c_str(), static_cast<float>(i));
        }
        ParamMeta m;
        m.minVal = 0.0f; m.maxVal = static_cast<float>(opts.size() > 0 ? opts.size() - 1 : 0);
        m.isOption = true;
        m.optionNames = opts;
        metas.push_back(m);
        values.push_back(static_cast<float>(defaultIdx));
        return id;
    }

    unsigned int AddBool(const char* name, bool defVal) {
        unsigned int id = static_cast<unsigned int>(values.size());
        SetParamInfo(id, name, FF_TYPE_BOOLEAN, defVal);
        ParamMeta m;
        m.isBool = true;
        metas.push_back(m);
        values.push_back(defVal ? 1.0f : 0.0f);
        return id;
    }

    unsigned int AddRGB(const char* baseName, float r, float g, float b) {
        unsigned int idR = static_cast<unsigned int>(values.size());
        std::string nG = std::string(baseName) + "_Green";
        std::string nB = std::string(baseName) + "_Blue";
        SetParamInfo(idR, baseName, FF_TYPE_RED, r);
        SetParamInfo(idR + 1, nG.c_str(), FF_TYPE_GREEN, g);
        SetParamInfo(idR + 2, nB.c_str(), FF_TYPE_BLUE, b);
        for (int k = 0; k < 3; ++k) {
            ParamMeta m;
            m.minVal = 0.0f; m.maxVal = 1.0f;
            metas.push_back(m);
        }
        values.push_back(r);
        values.push_back(g);
        values.push_back(b);
        return idR;
    }

    float StepTime(float speed) {
        auto now = std::chrono::high_resolution_clock::now();
        float sec = std::chrono::duration<float>(now - tStart).count();
        float dt = std::clamp(sec - lastClock, 0.0f, 0.1f);
        lastClock = sec;
        simTime += dt * speed;
        return simTime;
    }

public:
    FFResult SetTime(double time) override {
        hasExternalTime = true;
        externalTime = static_cast<float>(time);
        return FF_SUCCESS;
    }

    FFResult SetFloatParameter(unsigned int dwIndex, float value) override {
        if (dwIndex >= values.size()) return FF_FAIL;
        values[dwIndex] = value;
        return FF_SUCCESS;
    }

    float GetFloatParameter(unsigned int index) override {
        if (index >= values.size()) return 0.0f;
        return values[index];
    }

    char* GetParameterDisplay(unsigned int index) override {
        if (index >= values.size()) return reinterpret_cast<char*>(static_cast<uintptr_t>(FF_FAIL));
        static char buf[32];
        const auto& m = metas[index];
        float v = values[index];
        if (m.isOption && !m.optionNames.empty()) {
            int oi = std::clamp(static_cast<int>(std::round(v)), 0, static_cast<int>(m.optionNames.size()) - 1);
            std::snprintf(buf, sizeof(buf), "%s", m.optionNames[oi].c_str());
        } else if (m.isBool) {
            std::snprintf(buf, sizeof(buf), "%s", v >= 0.5f ? "On" : "Off");
        } else if (!m.unit.empty()) {
            std::snprintf(buf, sizeof(buf), "%.2f %s", v, m.unit.c_str());
        } else {
            std::snprintf(buf, sizeof(buf), "%.2f", v);
        }
        return buf;
    }
};

} // namespace kuanfu
