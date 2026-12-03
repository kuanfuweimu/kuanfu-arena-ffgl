#define NOMINMAX
#include <GL/glew.h>
#include <GL/wglew.h>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cmath>
#include <string>
#include "ffgl/FFGL.h"

typedef FFMixed (__stdcall *PlugMainFn)(FFUInt32 functionCode, FFMixed inputValue, FFInstanceID instanceID);

static void SaveBMP(const char* path, int w, int h, const std::vector<uint8_t>& rgba) {
    FILE* f = fopen(path, "wb");
    if (!f) return;
    int rowStride = (w * 3 + 3) & ~3;
    int imgSize = rowStride * h;
    uint8_t hdr[54] = { 'B', 'M' };
    auto put32 = [&](int off, uint32_t v) { memcpy(hdr + off, &v, 4); };
    auto put16 = [&](int off, uint16_t v) { memcpy(hdr + off, &v, 2); };
    put32(2, 54 + imgSize);
    put32(10, 54);
    put32(14, 40);
    put32(18, (uint32_t)w);
    put32(22, (uint32_t)h); // bottom-up matches glReadPixels!
    put16(26, 1);
    put16(28, 24);
    put32(34, (uint32_t)imgSize);
    fwrite(hdr, 1, 54, f);
    std::vector<uint8_t> row(rowStride, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int si = (y * w + x) * 4;
            row[x * 3 + 0] = rgba[si + 2];
            row[x * 3 + 1] = rgba[si + 1];
            row[x * 3 + 2] = rgba[si + 0];
        }
        fwrite(row.data(), 1, rowStride, f);
    }
    fclose(f);
}

int main() {
    // 1. Create hidden Win32 OpenGL 4.1 Core Profile context (matching Resolume Arena 7)
    WNDCLASSA wc = {};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "FFGLHostTest";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "test", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    HDC dc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    int pf = ChoosePixelFormat(dc, &pfd);
    SetPixelFormat(dc, pf, &pfd);
    HGLRC tmpRc = wglCreateContext(dc);
    wglMakeCurrent(dc, tmpRc);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { printf("FAIL: glewInit\n"); return 1; }

    HGLRC rc = tmpRc;
    if (wglewIsSupported("WGL_ARB_create_context")) {
        int attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 4,
            WGL_CONTEXT_MINOR_VERSION_ARB, 1,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0
        };
        HGLRC coreRc = wglCreateContextAttribsARB(dc, nullptr, attribs);
        if (coreRc) {
            wglMakeCurrent(dc, coreRc);
            wglDeleteContext(tmpRc);
            rc = coreRc;
        }
    }
    printf("OpenGL Renderer: %s | Version: %s\n", (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));

    // 2. Build synthetic 960x320 glowing stage input texture (bright coral/cyan spots on dark bg)
    const int W = 960, H = 320;
    std::vector<uint8_t> inImg(W * H * 4, 0);
    struct Spot { float x, y, r, cr, cg, cb; };
    Spot spots[] = {
        { 0.18f, 0.62f, 0.08f, 1.0f, 0.45f, 0.25f },
        { 0.36f, 0.38f, 0.09f, 0.98f, 0.95f, 0.90f },
        { 0.54f, 0.68f, 0.07f, 0.35f, 0.55f, 1.0f },
        { 0.72f, 0.42f, 0.09f, 1.0f, 0.38f, 0.22f },
        { 0.86f, 0.60f, 0.07f, 0.95f, 0.94f, 0.92f }
    };
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float u = (float)x / W, v = (float)y / H;
            float r = 0.03f, g = 0.03f, b = 0.06f;
            for (const auto& s : spots) {
                float dx = (u - s.x) * 3.0f, dy = (v - s.y);
                float d = std::sqrt(dx * dx + dy * dy);
                float k = std::exp(-(d * d) / (s.r * s.r * 2.2f));
                r += s.cr * k; g += s.cg * k; b += s.cb * k;
            }
            int i = (y * W + x) * 4;
            inImg[i + 0] = (uint8_t)(std::min(1.0f, r) * 255.0f);
            inImg[i + 1] = (uint8_t)(std::min(1.0f, g) * 255.0f);
            inImg[i + 2] = (uint8_t)(std::min(1.0f, b) * 255.0f);
            inImg[i + 3] = 255;
        }
    }

    GLuint inTex = 0, outTex = 0, outFbo = 0;
    glGenTextures(1, &inTex);
    glBindTexture(GL_TEXTURE_2D, inTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, inImg.data());

    glGenTextures(1, &outTex);
    glBindTexture(GL_TEXTURE_2D, outTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glGenFramebuffers(1, &outFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, outFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outTex, 0);

    const char* plugins[] = { "KuanfuASCII", "KuanfuHalftone", "KuanfuBlobTrack", "KuanfuGradientMap" };
    char userProfile[MAX_PATH] = {};
    GetEnvironmentVariableA("USERPROFILE", userProfile, MAX_PATH);

    int failed = 0;
    for (const char* name : plugins) {
        std::string dllPath = std::string(userProfile) + "\\Documents\\Resolume Arena\\Extra Effects\\" + name + ".dll";
        HMODULE mod = LoadLibraryA(dllPath.c_str());
        if (!mod) { printf("FAIL: LoadLibrary %s\n", dllPath.c_str()); failed++; continue; }
        auto plugMain = (PlugMainFn)GetProcAddress(mod, "plugMain");
        if (!plugMain) { printf("FAIL: No plugMain export in %s\n", name); failed++; FreeLibrary(mod); continue; }

        FFMixed zero = {};
        FFMixed infoRes = plugMain(FF_GET_INFO, zero, nullptr);
        auto* pi = (PluginInfoStruct*)infoRes.PointerValue;
        char idStr[5] = {}; memcpy(idStr, pi->PluginUniqueID, 4);
        char nmStr[17] = {}; memcpy(nmStr, pi->PluginName, 16);
        printf("\n=== %s === ID=%s Name='%s' API=%u.%u Type=%u\n", name, idStr, nmStr, pi->APIMajorVersion, pi->APIMinorVersion, pi->PluginType);

        if (plugMain(FF_INITIALISE_V2, zero, nullptr).UIntValue != FF_SUCCESS) {
            printf("FAIL: FF_INITIALISE_V2 %s\n", name); failed++; FreeLibrary(mod); continue;
        }
        FFUInt32 numParams = plugMain(FF_GET_NUM_PARAMETERS, zero, nullptr).UIntValue;
        printf("  Params (%u):", numParams);
        for (FFUInt32 i = 0; i < numParams; ++i) {
            FFMixed idx = {}; idx.UIntValue = i;
            const char* pName = (const char*)plugMain(FF_GET_PARAMETER_NAME, idx, nullptr).PointerValue;
            char pBuf[17] = {}; if (pName) memcpy(pBuf, pName, 16);
            printf(" [%s]", pBuf);
        }
        printf("\n");

        FFGLViewportStruct vp = { 0, 0, (FFUInt32)W, (FFUInt32)H };
        FFMixed vpArg = {}; vpArg.PointerValue = &vp;
        FFInstanceID inst = plugMain(FF_INSTANTIATE_GL, vpArg, nullptr).PointerValue;
        if (!inst || inst == (FFInstanceID)FF_FAIL) {
            printf("FAIL: FF_INSTANTIATE_GL %s\n", name); failed++;
            plugMain(FF_DEINITIALISE, zero, nullptr);
            FreeLibrary(mod); continue;
        }

        FFGLTextureStruct texInfo = { (FFUInt32)W, (FFUInt32)H, (FFUInt32)W, (FFUInt32)H, inTex };
        FFGLTextureStruct* texPtrs[1] = { &texInfo };
        ProcessOpenGLStruct proc = { 1, texPtrs, outFbo };
        FFMixed procArg = {}; procArg.PointerValue = &proc;

        glBindFramebuffer(GL_FRAMEBUFFER, outFbo);
        glViewport(0, 0, W, H);
        // Run 6 frames with short sleeps so async PBO CV in BlobTrack populates tracks
        for (int f = 0; f < 6; ++f) {
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            FFResult r = plugMain(FF_PROCESS_OPENGL, procArg, inst).UIntValue;
            if (r != FF_SUCCESS) { printf("FAIL: FF_PROCESS_OPENGL %s frame %d\n", name, f); failed++; break; }
            glFinish();
            Sleep(60);
        }

        GLenum err = glGetError();
        std::vector<uint8_t> outPx(W * H * 4, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, outFbo);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, outPx.data());
        long long nonBlack = 0;
        for (int i = 0; i < W * H; ++i) {
            if (outPx[i * 4 + 0] > 20 || outPx[i * 4 + 1] > 20 || outPx[i * 4 + 2] > 20) nonBlack++;
        }
        std::string bmpPath = std::string("C:\\Users\\kuanf\\.gemini\\antigravity\\scratch\\kuanfu-arena-ffgl\\out\\verify_") + name + ".bmp";
        SaveBMP(bmpPath.c_str(), W, H, outPx);
        printf("  GL_ERROR=0x%X | nonBlackPixels=%lld/%d | saved=%s\n", err, nonBlack, W * H, bmpPath.c_str());
        if (err != GL_NO_ERROR || nonBlack < 1000) { printf("FAIL: Bad render output in %s\n", name); failed++; }

        plugMain(FF_DEINSTANTIATE_GL, zero, inst);
        plugMain(FF_DEINITIALISE, zero, nullptr);
        FreeLibrary(mod);
    }

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc);
    ReleaseDC(hwnd, dc);
    DestroyWindow(hwnd);
    printf("\nRESULT: %s\n", failed == 0 ? "ALL 4 FFGL 2.2 PLUGINS PASSED!" : "FAILED");
    return failed;
}
