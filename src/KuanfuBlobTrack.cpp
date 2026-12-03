#include "KuanfuCommon.h"
#include <deque>
using namespace ffglex;

class KuanfuBlobTrack : public kuanfu::KuanfuBaseEffect {
public:
    static constexpr int ANA_W = 132;
    static constexpr int ANA_H = 44;
    static constexpr int ANA_BYTES = ANA_W * ANA_H * 4;

    struct Track {
        int id = 0;
        float cx = 0, cy = 0, x = 0, y = 0, bw = 0, bh = 0;
        int area = 0;
        float life = 1.0f;
        bool seen = true;
        std::deque<std::pair<float, float>> trail;
    };

    struct VecVert {
        float x, y;     // pixel coords (origin bottom-left matching OpenGL)
        float u, v;     // glyph atlas UV (u < 0 means solid untextured color)
        float r, g, b, a;
    };

    KuanfuBlobTrack() {
        pDetect      = AddOption("Track Source", { "Highlights", "Motion Diff", "Chroma", "Dark" }, 0);
        pThreshold   = AddRange("Threshold", 0.56f, 0.10f, 0.94f);
        pMaxBlobs    = AddRange("Max Blobs", 14.0f, 3.0f, 32.0f);
        pStyle       = AddOption("Box Style", { "Corners", "Rect", "Crosshair", "Orbital Ring" }, 0);
        pConnect     = AddBool("Network Lines", true);
        pLinkDist    = AddRange("Link Distance", 0.28f, 0.04f, 1.0f);
        pLinkOpacity = AddRange("Link Opacity", 0.72f, 0.05f, 1.0f);
        pTrails      = AddBool("Motion Trails", true);
        pPulse       = AddBool("Signal Pulse", true);
        pLabels      = AddBool("Telemetry IDs", true);
        pMinArea     = AddRange("Min Area", 5.0f, 2.0f, 40.0f);
        pLineScale   = AddRange("Stroke Weight", 1.2f, 0.5f, 3.0f);
        pBackdrop    = AddOption("Backdrop", { "Dimmed", "Original", "Mono", "Alpha Only" }, 0);
        pBgDim       = AddRange("Backdrop Dim", 0.38f, 0.0f, 0.92f);
        pSpeed       = AddRange("Speed", 1.0f, 0.0f, 3.0f);
        pStroke      = AddRGB("Stroke Color", 0.957f, 0.945f, 0.918f);
        pAccent      = AddRGB("Accent Color", 1.0f, 0.353f, 0.212f);

        anaPixels.resize(ANA_BYTES, 0);
        prevLuma.resize(ANA_W * ANA_H, 0.0f);
    }

    ~KuanfuBlobTrack() override = default;

    FFResult InitGL(const FFGLViewportStruct* vp) override {
        static const char* PASS_FS = R"(#version 410 core
uniform sampler2D uInput;
in vec2 uv;
out vec4 fragColor;
void main() {
    vec4 s = texture(uInput, uv);
    vec3 rgb = s.a > 0.0001 ? clamp(s.rgb / s.a, 0.0, 1.0) : vec3(0.0);
    fragColor = vec4(rgb, 1.0);
}
)";
        static const char* BG_FS = R"(#version 410 core
uniform sampler2D uInput;
uniform int uBackdrop;
uniform float uBgDim;
in vec2 uv;
out vec4 fragColor;
void main() {
    if (uBackdrop == 3) {
        fragColor = vec4(0.0);
        return;
    }
    vec4 s = texture(uInput, uv);
    vec3 rgb = s.a > 0.0001 ? clamp(s.rgb / s.a, 0.0, 1.0) : vec3(0.0);
    if (uBackdrop == 0) {
        rgb *= (1.0 - uBgDim);
    } else if (uBackdrop == 2) {
        float l = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
        rgb = vec3(l * (1.0 - uBgDim * 0.8));
    }
    fragColor = vec4(rgb * s.a, s.a);
}
)";
        static const char* VEC_VS = R"(#version 410 core
uniform vec2 uRes;
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aCol;
out vec2 vUv;
out vec4 vCol;
void main() {
    vec2 ndc = (aPos / max(uRes, vec2(1.0))) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUv = aUv;
    vCol = aCol;
}
)";
        static const char* VEC_FS = R"(#version 410 core
uniform sampler2D uFont;
in vec2 vUv;
in vec4 vCol;
out vec4 fragColor;
void main() {
    float cov = vUv.x < 0.0 ? 1.0 : texture(uFont, vUv).r;
    float a = clamp(vCol.a * cov, 0.0, 1.0);
    // Output premultiplied RGBA for Resolume Arena compositor
    fragColor = vec4(vCol.rgb * a, a);
}
)";
        if (!passShader.Compile(kuanfu::QUAD_VS, PASS_FS)) { DeInitGL(); return FF_FAIL; }
        if (!bgShader.Compile(kuanfu::QUAD_VS, BG_FS)) { DeInitGL(); return FF_FAIL; }
        if (!vecShader.Compile(VEC_VS, VEC_FS)) { DeInitGL(); return FF_FAIL; }
        if (!quad.Initialise()) { DeInitGL(); return FF_FAIL; }

        // Save current GL bindings before allocating FBO/PBO/VAO
        GLint prevFbo = 0, prevTex = 0, prevVao = 0, prevVbo = 0, prevPbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPbo);

        // Downsample FBO (132x44)
        glGenTextures(1, &anaTex);
        glBindTexture(GL_TEXTURE_2D, anaTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ANA_W, ANA_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

        glGenFramebuffers(1, &anaFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, anaFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, anaTex, 0);

        // Async double-buffered PBOs (zero GPU stall)
        glGenBuffers(2, pbos);
        for (int i = 0; i < 2; ++i) {
            glBindBuffer(GL_PIXEL_PACK_BUFFER, pbos[i]);
            glBufferData(GL_PIXEL_PACK_BUFFER, ANA_BYTES, nullptr, GL_STREAM_READ);
        }

        // Dynamic GPU vector VAO/VBO
        glGenVertexArrays(1, &vecVao);
        glGenBuffers(1, &vecVbo);
        glBindVertexArray(vecVao);
        glBindBuffer(GL_ARRAY_BUFFER, vecVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(VecVert), (void*)offsetof(VecVert, x));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(VecVert), (void*)offsetof(VecVert, u));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(VecVert), (void*)offsetof(VecVert, r));

        // Bake crisp monospace telemetry glyph strip: "0123456789ID_[], "
        fontChars = L"0123456789ID_[], ";
        fontTex = kuanfu::BakeGlyphStripTexture(fontChars, false, 28, 40, 28, true);

        glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)prevPbo);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevVbo);
        glBindVertexArray((GLuint)prevVao);
        glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);

        return CFFGLPlugin::InitGL(vp);
    }

    FFResult ProcessOpenGL(ProcessOpenGLStruct* pGL) override {
        if (pGL->numInputTextures < 1 || pGL->inputTextures[0] == nullptr) return FF_FAIL;

        float t = StepTime(values[pSpeed]);
        float W = (float)currentViewport.width;
        float H = (float)currentViewport.height;
        FFGLTexCoords maxCoords = GetMaxGLTexCoords(*pGL->inputTextures[0]);

        // Save host OpenGL state thoroughly
        GLint hostFbo = 0, hostVp[4] = { 0, 0, 0, 0 }, hostPbo = 0, hostVao = 0, hostVbo = 0;
        GLboolean hostBlend = glIsEnabled(GL_BLEND);
        GLint hostSrcRgb = 0, hostDstRgb = 0, hostSrcA = 0, hostDstA = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &hostFbo);
        glGetIntegerv(GL_VIEWPORT, hostVp);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &hostPbo);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &hostVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &hostVbo);
        glGetIntegerv(GL_BLEND_SRC_RGB, &hostSrcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &hostDstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &hostSrcA);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &hostDstA);

        // 1. Poll previous async PBO fence (0.00ms GPU stall!)
        if (pboSync != nullptr) {
            GLenum status = glClientWaitSync(pboSync, 0, 0);
            if (status == GL_ALREADY_SIGNALED || status == GL_CONDITION_SATISFIED) {
                glBindBuffer(GL_PIXEL_PACK_BUFFER, pbos[pendingPbo]);
                const void* mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, ANA_BYTES, GL_MAP_READ_BIT);
                if (mapped) {
                    memcpy(anaPixels.data(), mapped, ANA_BYTES);
                    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
                    RunConnectedComponents();
                }
                glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
                glDeleteSync(pboSync);
                pboSync = nullptr;
                pendingPbo = -1;
            }
        }

        // 2. Schedule next async 132x44 PBO readback at ~20Hz
        auto now = std::chrono::high_resolution_clock::now();
        float msSinceCv = std::chrono::duration<float, std::milli>(now - lastCvTime).count();
        if (pboSync == nullptr && (msSinceCv >= 48.0f || !hasPrev)) {
            lastCvTime = now;
            glBindFramebuffer(GL_FRAMEBUFFER, anaFbo);
            glViewport(0, 0, ANA_W, ANA_H);
            {
                ScopedShaderBinding sb(passShader.GetGLID());
                ScopedSamplerActivation act0(0);
                Scoped2DTextureBinding bind0(pGL->inputTextures[0]->Handle);
                passShader.Set("uInput", 0);
                passShader.Set("MaxUV", maxCoords.s, maxCoords.t);
                quad.Draw();
            }
            glBindBuffer(GL_PIXEL_PACK_BUFFER, pbos[pboIdx]);
            glReadPixels(0, 0, ANA_W, ANA_H, GL_RGBA, GL_UNSIGNED_BYTE, 0);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            pboSync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            pendingPbo = pboIdx;
            pboIdx = 1 - pboIdx;
            // Restore host FBO & viewport immediately
            glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)hostFbo);
            glViewport(hostVp[0], hostVp[1], hostVp[2], hostVp[3]);
        }

        // 3. Draw Backdrop pass into host FBO
        glDisable(GL_BLEND);
        {
            ScopedShaderBinding sb(bgShader.GetGLID());
            ScopedSamplerActivation act0(0);
            Scoped2DTextureBinding bind0(pGL->inputTextures[0]->Handle);
            bgShader.Set("uInput", 0);
            bgShader.Set("MaxUV", maxCoords.s, maxCoords.t);
            bgShader.Set("uBackdrop", std::clamp((int)std::round(values[pBackdrop]), 0, 3));
            bgShader.Set("uBgDim", values[pBgDim]);
            quad.Draw();
        }

        // 4. Build & draw pure-GPU batched vector overlay (boxes, constellation lines, pulses, trails, ID tags)
        verts.clear();
        BuildVectorGeometry(W, H, t);

        if (!verts.empty()) {
            glEnable(GL_BLEND);
            // Premultiplied alpha-over blending (matches Resolume Arena's premultiplied pipeline!)
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

            ScopedShaderBinding sb(vecShader.GetGLID());
            ScopedSamplerActivation act0(0);
            Scoped2DTextureBinding bindFont(fontTex);
            vecShader.Set("uRes", W, H);
            vecShader.Set("uFont", 0);

            glBindVertexArray(vecVao);
            glBindBuffer(GL_ARRAY_BUFFER, vecVbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(VecVert)), verts.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size());
        }

        // 5. Restore all modified host GL state
        glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)hostPbo);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)hostVbo);
        glBindVertexArray((GLuint)hostVao);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)hostFbo);
        glViewport(hostVp[0], hostVp[1], hostVp[2], hostVp[3]);
        glBlendFuncSeparate((GLenum)hostSrcRgb, (GLenum)hostDstRgb, (GLenum)hostSrcA, (GLenum)hostDstA);
        if (hostBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);

        return FF_SUCCESS;
    }

    FFResult DeInitGL() override {
        passShader.FreeGLResources();
        bgShader.FreeGLResources();
        vecShader.FreeGLResources();
        quad.Release();
        if (pboSync) { glDeleteSync(pboSync); pboSync = nullptr; }
        if (pbos[0] || pbos[1]) { glDeleteBuffers(2, pbos); pbos[0] = pbos[1] = 0; }
        if (anaFbo) { glDeleteFramebuffers(1, &anaFbo); anaFbo = 0; }
        if (anaTex) { glDeleteTextures(1, &anaTex); anaTex = 0; }
        if (fontTex) { glDeleteTextures(1, &fontTex); fontTex = 0; }
        if (vecVbo) { glDeleteBuffers(1, &vecVbo); vecVbo = 0; }
        if (vecVao) { glDeleteVertexArrays(1, &vecVao); vecVao = 0; }
        return FF_SUCCESS;
    }

private:
    void RunConnectedComponents() {
        const int n = ANA_W * ANA_H;
        std::vector<uint8_t> mask(n, 0);
        std::vector<float> lumaBuf(n, 0.0f);
        float th = values[pThreshold];
        int mode = std::clamp((int)std::round(values[pDetect]), 0, 3);

        // OpenGL readPixels has row 0 at bottom -> coordinates stay bottom-left natively!
        for (int i = 0; i < n; ++i) {
            float r = anaPixels[i * 4 + 0] / 255.0f;
            float g = anaPixels[i * 4 + 1] / 255.0f;
            float b = anaPixels[i * 4 + 2] / 255.0f;
            float l = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            lumaBuf[i] = l;
            float v = l;
            if (mode == 1) v = hasPrev ? std::fabs(l - prevLuma[i]) * 4.2f : 0.0f;
            else if (mode == 2) v = std::max({ r, g, b }) - std::min({ r, g, b });
            else if (mode == 3) v = 1.0f - l;
            if (v >= th) mask[i] = 1;
        }
        prevLuma.swap(lumaBuf);
        hasPrev = true;

        std::vector<uint8_t> visited(n, 0);
        std::vector<int> q(n);
        struct RawBlob { float cx, cy, x, y, bw, bh; int area; };
        std::vector<RawBlob> raw;
        int minArea = std::max(2, (int)std::round(values[pMinArea]));

        for (int i = 0; i < n; ++i) {
            if (!mask[i] || visited[i]) continue;
            int head = 0, tail = 0;
            q[tail++] = i;
            visited[i] = 1;
            int minX = ANA_W, maxX = 0, minY = ANA_H, maxY = 0, area = 0;
            float sumX = 0.0f, sumY = 0.0f;
            while (head < tail) {
                int cur = q[head++];
                int cx = cur % ANA_W, cy = cur / ANA_W;
                if (cx < minX) minX = cx;
                if (cx > maxX) maxX = cx;
                if (cy < minY) minY = cy;
                if (cy > maxY) maxY = cy;
                sumX += (float)cx; sumY += (float)cy; ++area;
                if (cx > 0 && mask[cur - 1] && !visited[cur - 1]) { visited[cur - 1] = 1; q[tail++] = cur - 1; }
                if (cx + 1 < ANA_W && mask[cur + 1] && !visited[cur + 1]) { visited[cur + 1] = 1; q[tail++] = cur + 1; }
                if (cy > 0 && mask[cur - ANA_W] && !visited[cur - ANA_W]) { visited[cur - ANA_W] = 1; q[tail++] = cur - ANA_W; }
                if (cy + 1 < ANA_H && mask[cur + ANA_W] && !visited[cur + ANA_W]) { visited[cur + ANA_W] = 1; q[tail++] = cur + ANA_W; }
            }
            if (area >= minArea) {
                raw.push_back({
                    (sumX / area + 0.5f) / ANA_W,
                    (sumY / area + 0.5f) / ANA_H,
                    (float)minX / ANA_W,
                    (float)minY / ANA_H,
                    (float)(maxX - minX + 1) / ANA_W,
                    (float)(maxY - minY + 1) / ANA_H,
                    area
                });
            }
        }

        std::sort(raw.begin(), raw.end(), [](const RawBlob& a, const RawBlob& b) { return a.area > b.area; });
        int maxB = std::max(1, (int)std::round(values[pMaxBlobs]));
        if ((int)raw.size() > maxB) raw.resize(maxB);

        for (auto& trk : tracks) trk.seen = false;
        std::vector<uint8_t> matched(tracks.size(), 0);
        const float alpha = 0.36f;

        for (const auto& b : raw) {
            int bestIdx = -1;
            float bestD = 0.14f;
            for (int ti = 0; ti < (int)tracks.size(); ++ti) {
                if (matched[ti]) continue;
                float d = std::hypot(tracks[ti].cx - b.cx, tracks[ti].cy - b.cy);
                if (d < bestD) { bestD = d; bestIdx = ti; }
            }
            if (bestIdx >= 0) {
                matched[bestIdx] = 1;
                auto& trk = tracks[bestIdx];
                trk.cx += (b.cx - trk.cx) * alpha;
                trk.cy += (b.cy - trk.cy) * alpha;
                trk.x  += (b.x  - trk.x)  * alpha;
                trk.y  += (b.y  - trk.y)  * alpha;
                trk.bw += (b.bw - trk.bw) * alpha;
                trk.bh += (b.bh - trk.bh) * alpha;
                trk.area = b.area;
                trk.life = 1.0f;
                trk.seen = true;
                trk.trail.push_back({ trk.cx, trk.cy });
                if (trk.trail.size() > 22) trk.trail.pop_front();
            } else {
                Track nt;
                nt.id = nextTrackId++;
                nt.cx = b.cx; nt.cy = b.cy; nt.x = b.x; nt.y = b.y; nt.bw = b.bw; nt.bh = b.bh;
                nt.area = b.area; nt.life = 1.0f; nt.seen = true;
                nt.trail.push_back({ b.cx, b.cy });
                tracks.push_back(std::move(nt));
                matched.push_back(1);
            }
        }

        tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](Track& trk) {
            if (!trk.seen) trk.life -= 0.14f;
            return trk.life <= 0.05f;
        }), tracks.end());
    }

    void PushQuad(float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
        VecVert v0{ x0, y0, -1.0f, 0.0f, r, g, b, a };
        VecVert v1{ x1, y0, -1.0f, 0.0f, r, g, b, a };
        VecVert v2{ x1, y1, -1.0f, 0.0f, r, g, b, a };
        VecVert v3{ x0, y1, -1.0f, 0.0f, r, g, b, a };
        verts.push_back(v0); verts.push_back(v1); verts.push_back(v2);
        verts.push_back(v0); verts.push_back(v2); verts.push_back(v3);
    }

    void PushLine(float x0, float y0, float x1, float y1, float thick, float r, float g, float b, float a) {
        float dx = x1 - x0, dy = y1 - y0;
        float len = std::hypot(dx, dy);
        if (len < 0.001f) return;
        float nx = (-dy / len) * (thick * 0.5f);
        float ny = ( dx / len) * (thick * 0.5f);
        VecVert v0{ x0 + nx, y0 + ny, -1.0f, 0.0f, r, g, b, a };
        VecVert v1{ x1 + nx, y1 + ny, -1.0f, 0.0f, r, g, b, a };
        VecVert v2{ x1 - nx, y1 - ny, -1.0f, 0.0f, r, g, b, a };
        VecVert v3{ x0 - nx, y0 - ny, -1.0f, 0.0f, r, g, b, a };
        verts.push_back(v0); verts.push_back(v1); verts.push_back(v2);
        verts.push_back(v0); verts.push_back(v2); verts.push_back(v3);
    }

    void PushCircleFill(float cx, float cy, float rad, float r, float g, float b, float a, int segs = 12) {
        for (int i = 0; i < segs; ++i) {
            float a0 = (float)i * (6.2831853f / segs);
            float a1 = (float)(i + 1) * (6.2831853f / segs);
            verts.push_back({ cx, cy, -1.0f, 0.0f, r, g, b, a });
            verts.push_back({ cx + std::cos(a0) * rad, cy + std::sin(a0) * rad, -1.0f, 0.0f, r, g, b, a });
            verts.push_back({ cx + std::cos(a1) * rad, cy + std::sin(a1) * rad, -1.0f, 0.0f, r, g, b, a });
        }
    }

    void PushCircleRing(float cx, float cy, float rad, float thick, float r, float g, float b, float a, int segs = 28) {
        for (int i = 0; i < segs; ++i) {
            float a0 = (float)i * (6.2831853f / segs);
            float a1 = (float)(i + 1) * (6.2831853f / segs);
            PushLine(
                cx + std::cos(a0) * rad, cy + std::sin(a0) * rad,
                cx + std::cos(a1) * rad, cy + std::sin(a1) * rad,
                thick, r, g, b, a
            );
        }
    }

    void PushText(const std::string& text, float x, float yBottom, float charH, float r, float g, float b, float a) {
        float charW = charH * 0.68f;
        float pad = charH * 0.22f;
        float totalW = charW * (float)text.size() + pad * 2.0f;
        PushQuad(x, yBottom, x + totalW, yBottom + charH + pad, 0.04f, 0.04f, 0.06f, 0.72f * a);

        float cx = x + pad;
        float cy = yBottom + pad * 0.5f;
        int nGlyphs = (int)fontChars.size();
        for (char c : text) {
            size_t idx = fontChars.find((wchar_t)c);
            if (idx != std::wstring::npos && nGlyphs > 0) {
                float u0 = (float)idx / (float)nGlyphs;
                float u1 = (float)(idx + 1) / (float)nGlyphs;
                VecVert v0{ cx,         cy,         u0, 0.0f, r, g, b, a };
                VecVert v1{ cx + charW, cy,         u1, 0.0f, r, g, b, a };
                VecVert v2{ cx + charW, cy + charH, u1, 1.0f, r, g, b, a };
                VecVert v3{ cx,         cy + charH, u0, 1.0f, r, g, b, a };
                verts.push_back(v0); verts.push_back(v1); verts.push_back(v2);
                verts.push_back(v0); verts.push_back(v2); verts.push_back(v3);
            }
            cx += charW;
        }
    }

    void BuildVectorGeometry(float W, float H, float t) {
        float scale = std::max(1.0f, H / 560.0f) * values[pLineScale];
        float sr = values[pStroke], sg = values[pStroke + 1], sb = values[pStroke + 2];
        float ar = values[pAccent], ag = values[pAccent + 1], ab = values[pAccent + 2];
        bool doConnect = values[pConnect] >= 0.5f;
        bool doTrails  = values[pTrails] >= 0.5f;
        bool doPulse   = values[pPulse] >= 0.5f;
        bool doLabels  = values[pLabels] >= 0.5f;
        int style      = std::clamp((int)std::round(values[pStyle]), 0, 3);

        // 1. Constellation network lines (independent Link Distance + Link Opacity!)
        if (doConnect && tracks.size() > 1) {
            float maxD = values[pLinkDist] * std::hypot(W, H);
            float linkAlpha = values[pLinkOpacity];
            float lw = 1.15f * scale;
            for (size_t i = 0; i < tracks.size(); ++i) {
                for (size_t j = i + 1; j < tracks.size(); ++j) {
                    const auto& a = tracks[i];
                    const auto& b = tracks[j];
                    float ax = a.cx * W, ay = a.cy * H;
                    float bx = b.cx * W, by = b.cy * H;
                    float dist = std::hypot(ax - bx, ay - by);
                    if (dist > maxD) continue;
                    float edgeFade = std::min(1.0f, (maxD - dist) / std::max(1.0f, maxD * 0.22f));
                    float vis = edgeFade * std::min(a.life, b.life);
                    PushLine(ax, ay, bx, by, lw, sr, sg, sb, vis * linkAlpha);

                    if (doPulse) {
                        float pt = std::fmod(t * 0.65f + (float)i * 0.19f + (float)j * 0.31f, 1.0f);
                        if (pt < 0.0f) pt += 1.0f;
                        PushCircleFill(ax + (bx - ax) * pt, ay + (by - ay) * pt, 2.5f * scale, ar, ag, ab, vis * std::min(1.0f, linkAlpha + 0.2f));
                    }
                }
            }
        }

        // 2. Motion trails
        if (doTrails) {
            float lw = 1.45f * scale;
            for (const auto& trk : tracks) {
                if (trk.trail.size() < 2) continue;
                for (size_t i = 1; i < trk.trail.size(); ++i) {
                    float frac = (float)i / (float)trk.trail.size();
                    PushLine(
                        trk.trail[i - 1].first * W, trk.trail[i - 1].second * H,
                        trk.trail[i].first * W, trk.trail[i].second * H,
                        lw * (0.4f + 0.6f * frac), ar, ag, ab, frac * 0.65f * trk.life
                    );
                }
            }
        }

        // 3. Bounding boxes, reticles & telemetry IDs
        float boxLw = 1.5f * scale;
        float fontH = 12.0f * scale;
        for (const auto& trk : tracks) {
            float bw = std::max(20.0f * scale, trk.bw * W);
            float bh = std::max(20.0f * scale, trk.bh * H);
            float cx = trk.cx * W, cy = trk.cy * H;
            float x0 = cx - bw * 0.5f, y0 = cy - bh * 0.5f;
            float x1 = x0 + bw, y1 = y0 + bh;
            float la = std::min(1.0f, trk.life);

            if (style == 0) {
                float cLen = std::min(bw, bh) * 0.28f;
                // Bottom-left
                PushLine(x0, y0, x0 + cLen, y0, boxLw, sr, sg, sb, la);
                PushLine(x0, y0, x0, y0 + cLen, boxLw, sr, sg, sb, la);
                // Bottom-right
                PushLine(x1, y0, x1 - cLen, y0, boxLw, sr, sg, sb, la);
                PushLine(x1, y0, x1, y0 + cLen, boxLw, sr, sg, sb, la);
                // Top-left
                PushLine(x0, y1, x0 + cLen, y1, boxLw, sr, sg, sb, la);
                PushLine(x0, y1, x0, y1 - cLen, boxLw, sr, sg, sb, la);
                // Top-right
                PushLine(x1, y1, x1 - cLen, y1, boxLw, sr, sg, sb, la);
                PushLine(x1, y1, x1, y1 - cLen, boxLw, sr, sg, sb, la);
            } else if (style == 1) {
                PushLine(x0, y0, x1, y0, boxLw, sr, sg, sb, la);
                PushLine(x1, y0, x1, y1, boxLw, sr, sg, sb, la);
                PushLine(x1, y1, x0, y1, boxLw, sr, sg, sb, la);
                PushLine(x0, y1, x0, y0, boxLw, sr, sg, sb, la);
            } else if (style == 2) {
                float arm = std::max(bw, bh) * 0.45f;
                PushLine(cx - arm, cy, cx + arm, cy, boxLw, sr, sg, sb, la);
                PushLine(cx, cy - arm, cx, cy + arm, boxLw, sr, sg, sb, la);
            } else {
                PushCircleRing(cx, cy, std::max(bw, bh) * 0.52f, boxLw, sr, sg, sb, la);
            }

            PushCircleFill(cx, cy, 2.7f * scale, ar, ag, ab, la);

            if (doLabels) {
                char tag[48];
                int topY = (int)std::round((1.0f - trk.cy) * 100.0f);
                std::snprintf(tag, sizeof(tag), "ID_%02d [%d,%d]", trk.id % 100, (int)std::round(trk.cx * 100.0f), topY);
                float ty = std::min(H - fontH - 4.0f * scale, y1 + 3.0f * scale);
                PushText(tag, std::max(2.0f, x0), ty, fontH, sr, sg, sb, la);
            }
        }
    }

    FFGLShader passShader, bgShader, vecShader;
    FFGLScreenQuad quad;
    GLuint anaFbo = 0, anaTex = 0, pbos[2] = {}, fontTex = 0, vecVao = 0, vecVbo = 0;
    GLsync pboSync = nullptr;
    int pboIdx = 0, pendingPbo = -1;
    std::chrono::high_resolution_clock::time_point lastCvTime;
    std::vector<uint8_t> anaPixels;
    std::vector<float> prevLuma;
    bool hasPrev = false;
    std::vector<Track> tracks;
    int nextTrackId = 1;
    std::wstring fontChars;
    std::vector<VecVert> verts;

    unsigned int pDetect = 0, pThreshold = 0, pMaxBlobs = 0, pStyle = 0, pConnect = 0;
    unsigned int pLinkDist = 0, pLinkOpacity = 0, pTrails = 0, pPulse = 0, pLabels = 0;
    unsigned int pMinArea = 0, pLineScale = 0, pBackdrop = 0, pBgDim = 0, pSpeed = 0;
    unsigned int pStroke = 0, pAccent = 0;
};

static CFFGLPluginInfo PluginInfo(
    PluginFactory<KuanfuBlobTrack>,
    "KFBT",
    "KF Blob Track",
    2, 2,
    1, 0,
    FF_EFFECT,
    "Real-time GPU-accelerated CV Blob Tracking with constellation lines, trails & telemetry for Resolume Arena",
    "Kuanfu Weimu FFGL"
);
