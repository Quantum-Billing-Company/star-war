#include "ui.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"
#include <cstring>

namespace ns {

static const char* kVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec4 aCol;
layout(location=3) in vec2 aUV;
uniform vec2 uScreen;
out vec2 vUV;
out vec4 vCol;
out vec3 vExtra;
flat out int vMode;
void main() {
    vUV = aUV;
    vCol = aCol;
    vExtra = aNrm;
    vMode = int(aPos.z + 0.5);
    gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0);
}
)";

static const char* kFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vCol;
in vec3 vExtra;
flat in int vMode;
uniform sampler2D uFont;
out vec4 fragColor;
void main() {
    if (vMode == 0) {
        fragColor = vCol;
    } else if (vMode == 1) {
        float d = texture(uFont, vUV).r;
        float w = max(fwidth(d), 0.02);
        float a = smoothstep(0.5 - w, 0.5 + w, d);
        fragColor = vec4(vCol.rgb, vCol.a * a);
    } else if (vMode == 2) {
        float d = length(vUV);
        float w = max(fwidth(d), 0.01) * 1.2;
        fragColor = vec4(vCol.rgb, vCol.a * (1.0 - smoothstep(1.0 - w, 1.0, d)));
    } else if (vMode == 4) {
        // Rounded rectangle; vUV is the pixel offset from the center.
        vec2 q = abs(vUV) - vExtra.xy + vExtra.z;
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vExtra.z;
        float a = 1.0 - smoothstep(-1.0, 1.0, d);
        fragColor = vec4(vCol.rgb, vCol.a * a);
    } else {
        float d = length(vUV);
        float w = max(fwidth(d), 0.01) * 1.2;
        float a = (1.0 - smoothstep(1.0 - w, 1.0, d)) * smoothstep(vExtra.x - w, vExtra.x, d);
        fragColor = vec4(vCol.rgb, vCol.a * a);
    }
}
)";

// ---------------- Ui ----------------
bool Ui::init(const std::vector<uint8_t>& ttf) {
    if (!prog_.build("ui", kVS, kFS)) return false;
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, nrm));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)offsetof(Vertex, col));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glBindVertexArray(0);

    stbtt_fontinfo font;
    if (ttf.empty() || !stbtt_InitFont(&font, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
        logInfo("font failed to load");
        return false;
    }
    const int A = 1024;
    std::vector<uint8_t> atlas(A * A, 0);
    float scale = stbtt_ScaleForPixelHeight(&font, bakeSize_);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&font, &asc, &desc, &gap);
    ascent_ = asc * scale;
    std::vector<uint32_t> cps;
    for (uint32_t c = 32; c < 127; ++c) cps.push_back(c);
    for (uint32_t c = 0xA0; c < 0x100; ++c) cps.push_back(c);
    for (uint32_t c = 0x600; c < 0x700; ++c) cps.push_back(c);
    for (uint32_t c = 0xFE70; c < 0xFF00; ++c) cps.push_back(c);
    for (uint32_t c : {0x2013u, 0x2014u, 0x2022u, 0x2026u, 0x2190u, 0x2191u, 0x2192u, 0x2193u, 0x25B2u, 0x25B6u, 0x25BCu,
                       0x25C0u, 0x2605u, 0x2606u, 0x00D7u, 0x2212u})
        cps.push_back(c);
    const int pad = 5;
    int x = 1, y = 1, rowH = 0;
    for (uint32_t cp : cps) {
        int gi = stbtt_FindGlyphIndex(&font, int(cp));
        if (gi == 0 && cp != ' ') continue;
        int adv, lsb;
        stbtt_GetGlyphHMetrics(&font, gi, &adv, &lsb);
        Glyph g{};
        g.advance = adv * scale;
        int w = 0, h = 0, xo = 0, yo = 0;
        unsigned char* sdf = stbtt_GetGlyphSDF(&font, scale, gi, pad, 128, 128.0f / pad, &w, &h, &xo, &yo);
        if (sdf && w > 0 && h > 0) {
            if (x + w + 1 >= A) { x = 1; y += rowH + 1; rowH = 0; }
            if (y + h + 1 >= A) { stbtt_FreeSDF(sdf, nullptr); break; }
            for (int r = 0; r < h; ++r) std::memcpy(&atlas[(y + r) * A + x], sdf + r * w, w);
            g.u0 = float(x) / A; g.v0 = float(y) / A;
            g.u1 = float(x + w) / A; g.v1 = float(y + h) / A;
            g.xoff = float(xo); g.yoff = float(yo); g.w = float(w); g.h = float(h);
            x += w + 1;
            rowH = std::max(rowH, h);
        }
        if (sdf) stbtt_FreeSDF(sdf, nullptr);
        glyphs_[cp] = g;
    }
    fontTex_ = createTextureR8(A, A, atlas.data(), false, false);
    return true;
}

void Ui::shutdown() {
    prog_.destroy();
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (fontTex_) glDeleteTextures(1, &fontTex_);
    vao_ = vbo_ = fontTex_ = 0;
}

void Ui::begin(int w, int h) {
    w_ = w; h_ = h;
    unit_ = std::min(h / 720.0f, w / 1280.0f * 1.15f);
    verts_.clear();
}

void Ui::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, vec4 c, float mode,
              vec3 extra) {
    Vertex v[4];
    float xs[4] = {x0, x1, x1, x0}, ys[4] = {y0, y0, y1, y1};
    float us[4] = {u0, u1, u1, u0}, vs[4] = {v0, v0, v1, v1};
    for (int i = 0; i < 4; ++i) {
        v[i].pos = {xs[i], ys[i], mode};
        v[i].nrm = extra;
        v[i].col[0] = uint8_t(saturate(c.x) * 255); v[i].col[1] = uint8_t(saturate(c.y) * 255);
        v[i].col[2] = uint8_t(saturate(c.z) * 255); v[i].col[3] = uint8_t(saturate(c.w) * 255);
        v[i].u = us[i]; v[i].v = vs[i];
    }
    verts_.insert(verts_.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
}

void Ui::rect(float x, float y, float w, float h, vec4 c) { quad(x, y, x + w, y + h, 0, 0, 0, 0, c, 0); }

void Ui::gradient(float x, float y, float w, float h, vec4 top, vec4 bottom) {
    quad(x, y, x + w, y + h, 0, 0, 0, 0, top, 0);
    // recolor the bottom two corners of the last quad
    auto setc = [&](Vertex& v, vec4 c) {
        v.col[0] = uint8_t(saturate(c.x) * 255); v.col[1] = uint8_t(saturate(c.y) * 255);
        v.col[2] = uint8_t(saturate(c.z) * 255); v.col[3] = uint8_t(saturate(c.w) * 255);
    };
    size_t n = verts_.size();
    setc(verts_[n - 4], bottom);  // v2
    setc(verts_[n - 2], bottom);  // v2
    setc(verts_[n - 1], bottom);  // v3
}

void Ui::hgradient(float x, float y, float w, float h, vec4 left, vec4 right) {
    quad(x, y, x + w, y + h, 0, 0, 0, 0, left, 0);
    auto setc = [&](Vertex& v, vec4 c) {
        v.col[0] = uint8_t(saturate(c.x) * 255); v.col[1] = uint8_t(saturate(c.y) * 255);
        v.col[2] = uint8_t(saturate(c.z) * 255); v.col[3] = uint8_t(saturate(c.w) * 255);
    };
    size_t n = verts_.size();
    setc(verts_[n - 5], right);  // v1
    setc(verts_[n - 4], right);  // v2
    setc(verts_[n - 2], right);  // v2
}

void Ui::panel(float x, float y, float w, float h, float radius, vec4 c) {
    float hw = w * 0.5f, hh = h * 0.5f;
    quad(x - 1, y - 1, x + w + 1, y + h + 1, -hw - 1, -hh - 1, hw + 1, hh + 1, c, 4, vec3(hw, hh, std::min(radius, std::min(hw, hh))));
}

void Ui::circle(float cx, float cy, float r, vec4 c) { quad(cx - r, cy - r, cx + r, cy + r, -1, -1, 1, 1, c, 2); }

void Ui::ring(float cx, float cy, float r, float thickness, vec4 c) {
    quad(cx - r, cy - r, cx + r, cy + r, -1, -1, 1, 1, c, 5, vec3(1.0f - thickness / r, 0, 0));
}

void Ui::line(float x0, float y0, float x1, float y1, float width, vec4 c) {
    vec2 d{x1 - x0, y1 - y0};
    float l = length(d);
    if (l < 1e-4f) return;
    vec2 n{-d.y / l * width * 0.5f, d.x / l * width * 0.5f};
    Vertex v[4];
    vec2 p[4] = {{x0 + n.x, y0 + n.y}, {x1 + n.x, y1 + n.y}, {x1 - n.x, y1 - n.y}, {x0 - n.x, y0 - n.y}};
    for (int i = 0; i < 4; ++i) {
        v[i].pos = {p[i].x, p[i].y, 0};
        v[i].nrm = {0, 0, 0};
        v[i].col[0] = uint8_t(saturate(c.x) * 255); v[i].col[1] = uint8_t(saturate(c.y) * 255);
        v[i].col[2] = uint8_t(saturate(c.z) * 255); v[i].col[3] = uint8_t(saturate(c.w) * 255);
        v[i].u = v[i].v = 0;
    }
    verts_.insert(verts_.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
}

void Ui::tri(vec2 a, vec2 b, vec2 c, vec4 col) {
    Vertex v[3];
    vec2 p[3] = {a, b, c};
    for (int i = 0; i < 3; ++i) {
        v[i].pos = {p[i].x, p[i].y, 0};
        v[i].nrm = {0, 0, 0};
        v[i].col[0] = uint8_t(saturate(col.x) * 255); v[i].col[1] = uint8_t(saturate(col.y) * 255);
        v[i].col[2] = uint8_t(saturate(col.z) * 255); v[i].col[3] = uint8_t(saturate(col.w) * 255);
        v[i].u = v[i].v = 0;
    }
    verts_.insert(verts_.end(), {v[0], v[1], v[2]});
}

const Ui::Shaped& Ui::shape(const std::string& s) {
    auto it = shapeCache_.find(s);
    if (it != shapeCache_.end()) return it->second;
    if (shapeCache_.size() > 2000) shapeCache_.clear();
    Shaped sh;
    sh.glyphs = shapeText(s);
    return shapeCache_[s] = sh;
}

float Ui::measure(const std::string& s, float size) {
    float k = size / bakeSize_;
    float w = 0;
    for (uint32_t c : shape(s).glyphs) {
        auto it = glyphs_.find(c);
        if (it != glyphs_.end()) w += it->second.advance * k;
        else w += bakeSize_ * 0.5f * k;
    }
    return w;
}

float Ui::text(const std::string& s, float x, float y, float size, vec4 c, Align a) {
    float k = size / bakeSize_;
    float w = measure(s, size);
    if (a == Align::Center) x -= w * 0.5f;
    else if (a == Align::Right) x -= w;
    // y is the vertical center of the text line.
    float base = y + ascent_ * k * 0.36f;
    for (uint32_t cp : shape(s).glyphs) {
        auto it = glyphs_.find(cp);
        if (it == glyphs_.end()) { x += bakeSize_ * 0.5f * k; continue; }
        const Glyph& g = it->second;
        if (g.w > 0) {
            float x0 = x + g.xoff * k, y0 = base + g.yoff * k;
            quad(x0, y0, x0 + g.w * k, y0 + g.h * k, g.u0, g.v0, g.u1, g.v1, c, 1);
        }
        x += g.advance * k;
    }
    return w;
}

float Ui::textShadow(const std::string& s, float x, float y, float size, vec4 c, Align a) {
    float o = std::max(1.0f, size * 0.06f);
    text(s, x + o, y + o, size, vec4(0, 0, 0, c.w * 0.55f), a);
    return text(s, x, y, size, c, a);
}

float Ui::paragraph(const std::string& s, float x, float y, float size, float maxWidth, vec4 c, Align a, float lineGap) {
    std::vector<std::string> words;
    std::string cur;
    for (char ch : s) {
        if (ch == ' ') { if (!cur.empty()) words.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    if (!cur.empty()) words.push_back(cur);
    std::vector<std::string> lines;
    std::string line;
    for (auto& w : words) {
        std::string trial = line.empty() ? w : line + " " + w;
        if (measure(trial, size) > maxWidth && !line.empty()) { lines.push_back(line); line = w; }
        else line = trial;
    }
    if (!line.empty()) lines.push_back(line);
    float lh = size * lineGap;
    for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x, y + lh * i, size, c, a);
    return lh * lines.size();
}

void Ui::flush() {
    if (verts_.empty()) return;
    prog_.use();
    prog_.set("uScreen", vec2(float(w_), float(h_)));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex_);
    prog_.set("uFont", 0);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, verts_.size() * sizeof(Vertex), verts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size()));
    verts_.clear();
}

void Ui::end() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w_, h_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    flush();
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

}  // namespace ns
