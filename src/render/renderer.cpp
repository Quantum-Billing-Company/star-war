#include "renderer.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "shaders.h"

namespace ns {

static std::string withCommon(const char* body) { return std::string("#version 300 es\n") + glsl::kCommon + body; }

namespace {
// Tiling 3D value noise in a 64^3 RGBA volume.
float latticeHash(int x, int y, int z, int period, uint32_t seed) {
    x = ((x % period) + period) % period;
    y = ((y % period) + period) % period;
    z = ((z % period) + period) % period;
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u ^ seed * 2654435761u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
float tileNoise(float x, float y, float z, int period, uint32_t seed) {
    int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    float fx = x - ix, fy = y - iy, fz = z - iz;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    float v = 0;
    for (int dz = 0; dz < 2; ++dz)
        for (int dy = 0; dy < 2; ++dy)
            for (int dx = 0; dx < 2; ++dx) {
                float w = (dx ? fx : 1 - fx) * (dy ? fy : 1 - fy) * (dz ? fz : 1 - fz);
                v += w * latticeHash(ix + dx, iy + dy, iz + dz, period, seed);
            }
    return v;
}
float tileCells(float x, float y, float z, int period, uint32_t seed) {
    int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    float best = 9;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                int cx = ix + dx, cy = iy + dy, cz = iz + dz;
                float px = cx + latticeHash(cx, cy, cz, period, seed);
                float py = cy + latticeHash(cx, cy, cz, period, seed + 7);
                float pz = cz + latticeHash(cx, cy, cz, period, seed + 13);
                float d = (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z);
                best = std::min(best, d);
            }
    return std::min(1.0f, std::sqrt(best));
}

GLuint makeNoise3D() {
    const int N = 64;
    std::vector<uint8_t> data(size_t(N) * N * N * 4);
    for (int z = 0; z < N; ++z)
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                float u = float(x) / N, v = float(y) / N, w = float(z) / N;
                float r = tileNoise(u * 4, v * 4, w * 4, 4, 1) * 0.65f + tileNoise(u * 8, v * 8, w * 8, 8, 2) * 0.35f;
                float g = tileNoise(u * 8, v * 8, w * 8, 8, 3) * 0.6f + tileNoise(u * 16, v * 16, w * 16, 16, 4) * 0.4f;
                float b = tileNoise(u * 16, v * 16, w * 16, 16, 5) * 0.6f + tileNoise(u * 32, v * 32, w * 32, 32, 6) * 0.4f;
                float a = tileCells(u * 6, v * 6, w * 6, 6, 9);
                uint8_t* p = &data[((size_t(z) * N + y) * N + x) * 4];
                p[0] = uint8_t(clampf(r, 0, 1) * 255);
                p[1] = uint8_t(clampf(g, 0, 1) * 255);
                p[2] = uint8_t(clampf(b, 0, 1) * 255);
                p[3] = uint8_t(clampf(a, 0, 1) * 255);
            }
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_3D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, N, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    glGenerateMipmap(GL_TEXTURE_3D);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
    return t;
}
}  // namespace

bool Renderer::init() {
    bool ok = true;
    ok &= sky_.build("sky", glsl::kFullscreenVS, withCommon(glsl::kSkyFS));
    ok &= mesh_.build("mesh", glsl::kMeshVS, withCommon(glsl::kMeshFS));
    ok &= glow_.build("glow", glsl::kGlowVS, glsl::kGlowFS);
    ok &= shield_.build("shield", glsl::kMeshVS, withCommon(glsl::kShieldFS));
    ok &= bright_.build("bright", glsl::kFullscreenVS, glsl::kBrightFS);
    ok &= blur_.build("blur", glsl::kFullscreenVS, glsl::kBlurFS);
    ok &= composite_.build("composite", glsl::kFullscreenVS, glsl::kCompositeFS);
    if (!ok) return false;
    const char* rend = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::string r = rend ? rend : "";
    software_ = r.find("llvmpipe") != std::string::npos || r.find("softpipe") != std::string::npos ||
                r.find("SwiftShader") != std::string::npos || r.find("Software") != std::string::npos ||
                r.find("Microsoft Basic") != std::string::npos;
    logInfo("graphics: %s%s", r.c_str(), software_ ? " (software, low graphics)" : "");
    low_ = software_;
    noiseTex_ = makeNoise3D();
    for (int k = 0; k < kShipKinds; ++k) {
        ships_[k].upload(buildShip(ShipKind(k)));
        engines_[k] = shipEngines(ShipKind(k), engineAt_[k], &engineR_[k]);
    }
    shard_.upload(buildShard());
    diver_.upload(buildDiver());
    mine_.upload(buildMine());
    for (int i = 0; i < 4; ++i) rocks_[i].upload(buildRock(uint32_t(17 + i * 31)));
    carrier_.upload(buildCarrier());
    missile_.upload(buildMissile());
    sphere_.upload(buildSphere(40, 24));
    floor_.upload(buildDisc(64));
    const float tri[] = {-1, -1, 0, 3, -1, 0, -1, 3, 0};
    glGenVertexArrays(1, &fsVao_);
    glBindVertexArray(fsVao_);
    glGenBuffers(1, &fsVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, fsVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glGenVertexArrays(1, &dynVao_);
    glBindVertexArray(dynVao_);
    glGenBuffers(1, &dynVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, nrm));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)offsetof(Vertex, col));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glBindVertexArray(0);
    return true;
}

void Renderer::shutdown() {
    for (Program* p : {&sky_, &mesh_, &glow_, &shield_, &bright_, &blur_, &composite_}) p->destroy();
    for (auto& m : ships_) m.destroy();
    for (auto& m : rocks_) m.destroy();
    shard_.destroy(); diver_.destroy(); mine_.destroy(); carrier_.destroy(); missile_.destroy(); sphere_.destroy(); floor_.destroy();
    if (noiseTex_) glDeleteTextures(1, &noiseTex_);
    noiseTex_ = 0;
    if (fsVao_) glDeleteVertexArrays(1, &fsVao_);
    if (fsVbo_) glDeleteBuffers(1, &fsVbo_);
    if (dynVao_) glDeleteVertexArrays(1, &dynVao_);
    if (dynVbo_) glDeleteBuffers(1, &dynVbo_);
    fsVao_ = fsVbo_ = dynVao_ = dynVbo_ = 0;
    scene_.destroy(); bloomA_.destroy(); bloomB_.destroy(); bloomC_.destroy(); bloomD_.destroy();
}

void Renderer::setQuality(Quality q) {
    quality_ = q;
    bool low = q == Quality::Low || (q == Quality::Auto && (software_ || strained_));
    if (low != low_) {
        low_ = low;
        resize(w_, h_);
    }
}

void Renderer::setStrained(bool on) {
    if (on == strained_) return;
    strained_ = on;
    logInfo("device strained: %d", int(on));
    setQuality(quality_);
}

void Renderer::resize(int w, int h) {
    w_ = std::max(1, w);
    h_ = std::max(1, h);
    scene_.destroy(); bloomA_.destroy(); bloomB_.destroy(); bloomC_.destroy(); bloomD_.destroy();
    float scale = low_ ? 0.6f : 1.0f;
#ifdef __ANDROID__
    // Phones have very dense screens: draw the 3D scene at about 1.1 megapixels
    // at most (the menus and HUD stay sharp), so the GPU has room left for the
    // body tracker and the phone doesn't heat up as fast.
    float budget = std::sqrt(1.1e6f / float(w_ * h_));
    scale = std::min(scale, std::min(1.0f, budget) * (low_ ? 0.75f : 1.0f));
#endif
    int sw = std::max(16, int(w_ * scale)), sh = std::max(16, int(h_ * scale));
    int msaa = low_ ? 0 : 4;
    hdr_ = scene_.create(sw, sh, GL_RGBA16F, true, msaa) || scene_.create(sw, sh, GL_RGBA16F, true, 0);
    if (!hdr_ && !scene_.create(sw, sh, GL_RGBA8, true, msaa)) scene_.create(sw, sh, GL_RGBA8, true, 0);
    GLenum bf = hdr_ ? GL_RGBA16F : GL_RGBA8;
    bloomA_.create(sw / 4, sh / 4, bf, false, 0);
    bloomB_.create(sw / 4, sh / 4, bf, false, 0);
    bloomC_.create(sw / 8, sh / 8, bf, false, 0);
    bloomD_.create(sw / 8, sh / 8, bf, false, 0);
    logInfo("renderer %dx%d scene %dx%d hdr=%d low=%d", w_, h_, sw, sh, int(hdr_), int(low_));
}

void Renderer::begin(float time) {
    time_ = time;
    glow_v_.clear();
    if (scene_.fbo) scene_.bindForDraw();
    else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, w_, h_);
    }
    glClearColor(0.0f, 0.0f, 0.01f, 1);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::setCamera(vec3 eye, vec3 target, float fovy, float roll) {
    vec3 f = normalize(target - eye);
    vec3 up = quat::axisAngle(f, roll).rotate(vec3(0, 1, 0));
    view_ = mat4::lookAt(eye, target, up);
    proj_ = mat4::perspective(fovy, aspect(), 0.3f, 3000.0f);
    viewProj_ = proj_ * view_;
    eye_ = eye;
    camRight_ = vec3(view_.at(0, 0), view_.at(0, 1), view_.at(0, 2));
    camUp_ = vec3(view_.at(1, 0), view_.at(1, 1), view_.at(1, 2));
    camFwd_ = f;
}

vec3 Renderer::project(vec3 p) const {
    vec4 c = viewProj_ * vec4(p, 1.0f);
    if (c.w <= 1e-4f) return vec3(0, 0, -1);
    float x = c.x / c.w, y = c.y / c.w;
    return vec3((x * 0.5f + 0.5f) * float(w_), (0.5f - y * 0.5f) * float(h_), c.w);
}

void Renderer::sky(int scene) {
    skyScene_ = scene;
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);
    sky_.use();
    sky_.set("uInvViewProj", viewProj_.inverse());
    sky_.set("uCamPos", eye_);
    sky_.set("uTime", time_);
    sky_.set("uSunDir", normalize(vec3(0.6f, 0.5f, 0.3f)));
    if (scene == 0) {
        sky_.set("uPlanetDir", normalize(vec3(0.6f, 0.36f, -1.0f)));
        sky_.set("uPlanetSize", 0.13f);
        sky_.set("uPlanetA", vec3(0.03f, 0.08f, 0.2f));
        sky_.set("uPlanetB", vec3(0.3f, 0.45f, 0.62f));
        sky_.set("uRim", vec3(0.25f, 0.55f, 1.0f));
        sky_.set("uNebA", vec3(0.002f, 0.003f, 0.012f));
        sky_.set("uNebB", vec3(0.05f, 0.01f, 0.06f));
        sky_.set("uNebC", vec3(0.006f, 0.022f, 0.04f));
    } else {
        sky_.set("uPlanetDir", normalize(vec3(0.75f, 0.12f, -1.0f)));
        sky_.set("uPlanetSize", 0.22f);
        sky_.set("uPlanetA", vec3(0.3f, 0.1f, 0.04f));
        sky_.set("uPlanetB", vec3(0.8f, 0.45f, 0.2f));
        sky_.set("uRim", vec3(1.0f, 0.5f, 0.2f));
        sky_.set("uNebA", vec3(0.003f, 0.004f, 0.015f));
        sky_.set("uNebB", vec3(0.08f, 0.02f, 0.05f));
        sky_.set("uNebC", vec3(0.01f, 0.025f, 0.07f));
    }
    sky_.set("uStars", 1.0f);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_3D, noiseTex_);
    sky_.set("uNoise", 5);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(fsVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
}

void Renderer::setMeshUniforms(Program& p) {
    p.use();
    p.set("uViewProj", viewProj_);
    p.set("uCamPos", eye_);
    p.set("uSunDir", normalize(vec3(0.6f, 0.5f, 0.3f)));
    p.set("uSunCol", vec3(1.0f, 0.92f, 0.82f) * 1.6f);
    p.set("uFillDir", normalize(vec3(-0.7f, -0.2f, 0.4f)));
    p.set("uFillCol", skyScene_ == 0 ? vec3(0.25f, 0.4f, 0.9f) : vec3(0.9f, 0.5f, 0.3f));
    p.set("uTime", time_);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_3D, noiseTex_);
    p.set("uNoise", 5);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::drawMesh(const Mesh& m, const mat4& model, vec3 accent, vec3 engine, float hurt, float flash, float fade) {
    mesh_.set("uModel", model);
    mesh_.set("uAccent", accent);
    mesh_.set("uEngine", engine);
    mesh_.set("uHurt", hurt);
    mesh_.set("uFlash", flash);
    mesh_.set("uFade", fade);
    m.draw();
}

void Renderer::glowQuad(vec3 c, vec3 ax, vec3 ay, vec3 col, float intensity, int kind, float extra) {
    const float cx[6] = {-1, 1, 1, -1, 1, -1}, cy[6] = {-1, -1, 1, -1, 1, 1};
    float mx = std::max(col.x, std::max(col.y, col.z));
    float scale = mx > 1.0f ? mx : 1.0f;  // colors over 1 go into the intensity
    for (int i = 0; i < 6; ++i) {
        Vertex v;
        v.pos = c + ax * cx[i] + ay * cy[i];
        v.nrm = vec3(cx[i], cy[i], float(kind));
        v.col[0] = uint8_t(saturate(col.x / scale) * 255);
        v.col[1] = uint8_t(saturate(col.y / scale) * 255);
        v.col[2] = uint8_t(saturate(col.z / scale) * 255);
        v.col[3] = 255;
        v.u = intensity * scale;
        v.v = extra;
        glow_v_.push_back(v);
    }
}

void Renderer::billboard(vec3 c, float size, vec3 col, float intensity, int kind, float extra) {
    glowQuad(c, camRight_ * size, camUp_ * size, col, intensity, kind, extra);
}

void Renderer::streak(vec3 a, vec3 b, float width, vec3 col, float intensity, int kind) {
    vec3 mid = (a + b) * 0.5f;
    vec3 along = (b - a) * 0.5f;
    vec3 toCam = normalize(eye_ - mid);
    vec3 side = cross(along, toCam);
    float l = length(side);
    if (l < 1e-5f) side = camUp_;
    else side = side / l;
    // a little longer than the segment so the rounded ends show
    vec3 ext = normalize(along) * width;
    glowQuad(mid, along + ext, side * width, col, intensity, kind);
}

void Renderer::flatRing(vec3 c, vec3 normal, float radius, vec3 col, float intensity, float width) {
    vec3 t1 = normalize(cross(normal, std::fabs(normal.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(normal, t1);
    glowQuad(c, t1 * radius, t2 * radius, col, intensity, 2, width);
}

void Renderer::flushGlow() {
    if (glow_v_.empty()) return;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glow_.use();
    glow_.set("uViewProj", viewProj_);
    glBindVertexArray(dynVao_);
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo_);
    glBufferData(GL_ARRAY_BUFFER, glow_v_.size() * sizeof(Vertex), glow_v_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(glow_v_.size()));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glow_v_.clear();
}

void Renderer::ship(ShipKind k, vec3 pos, quat rot, vec3 accent, float engine, float hurt, float scale, float fade) {
    int ki = int(k);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    setMeshUniforms(mesh_);
    vec3 eng = vec3(1.0f, 0.55f, 0.18f) * (3.0f + engine * 4.0f);
    drawMesh(ships_[ki], mat4::trs(pos, rot, vec3(scale)), accent, eng, hurt, 0, fade);
    for (int e = 0; e < engines_[ki]; ++e) {
        vec3 at = pos + rot.rotate(engineAt_[ki][e] * scale);
        float r = engineR_[ki] * scale;
        float flick = 0.85f + 0.15f * std::sin(time_ * 40.0f + e * 2.0f);
        billboard(at, r * (1.7f + engine * 0.8f), vec3(1.0f, 0.55f, 0.2f), (0.5f + engine * 0.5f) * flick * fade, 0);
        vec3 back = rot.rotate(vec3(0, 0, 1));
        streak(at, at + back * (1.2f + engine * 3.5f) * scale * flick, r * 0.8f, vec3(1.0f, 0.45f, 0.15f), (0.5f + engine) * fade, 1);
    }
}

void Renderer::dust(float speed, float travel) {
    int n = low_ ? 70 : 180;
    const float L = 300.0f;
    float len = std::max(0.6f, speed * 0.04f);
    for (int i = 0; i < n; ++i) {
        uint32_t h = uint32_t(i) * 2654435761u;
        auto r = [&](int k) { uint32_t x = h ^ (uint32_t(k) * 2246822519u); x = (x ^ (x >> 15)) * 2246822519u; return float((x ^ (x >> 13)) & 0xFFFF) / 65535.0f; };
        float x = (r(1) - 0.5f) * 90.0f, y = (r(2) - 0.5f) * 55.0f;
        if (std::fabs(x) < 3 && std::fabs(y) < 3) x += 6;
        float z = std::fmod(r(3) * L + travel, L) - L - 4.0f;
        float fade = saturate((z + L) / 60.0f) * saturate((-4.0f - z) / 14.0f);
        streak(vec3(x, y, z), vec3(x, y, z - len), 0.05f, vec3(0.6f, 0.75f, 1.0f), 0.5f * fade, 4);
    }
}

void Renderer::space(const Space& s, float time, const vec3* accents) {
    (void)time;
    dust(s.speed(), s.travel());
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    // enemies
    setMeshUniforms(mesh_);
    for (const auto& e : s.enemies()) {
        const Mesh* m = &shard_;
        float sc = 1.0f;
        switch (e.kind) {
            case EnemyKind::Shard: m = &shard_; sc = 2.1f; break;
            case EnemyKind::Diver: m = &diver_; sc = 1.9f; break;
            case EnemyKind::Mine: m = &mine_; sc = 1.9f; break;
            case EnemyKind::Rock: m = &rocks_[e.id % 4]; sc = e.size * 2.1f; break;
            case EnemyKind::Carrier: m = &carrier_; sc = 2.2f; break;
        }
        float fade = saturate((e.pos.z + 300.0f) / 60.0f);
        drawMesh(*m, mat4::trs(e.pos, e.rot, vec3(sc)), vec3(1, 1, 1), vec3(1), 0, e.flash, fade);
        if (e.kind == EnemyKind::Shard || e.kind == EnemyKind::Diver)
            billboard(e.pos + e.rot.rotate(vec3(0, 0, e.kind == EnemyKind::Diver ? 1.7f : -0.5f)), 2.0f, vec3(1.0f, 0.15f, 0.6f), 0.9f * fade, 0);
        if (e.kind == EnemyKind::Mine)
            billboard(e.pos, 3.6f, vec3(1.0f, 0.4f, 0.1f), (0.4f + 0.4f * std::sin(time_ * 8.0f + e.id)) * fade, 0);
        if (e.kind == EnemyKind::Carrier) {
            billboard(e.pos + e.rot.rotate(vec3(0, 0, -9.3f) * 2.2f), 8.0f, vec3(1.0f, 0.2f, 0.6f), 1.2f, 0);
            for (int sd = -1; sd <= 1; sd += 2) billboard(e.pos + e.rot.rotate(vec3(sd * 7.2f, -0.6f, -6.7f) * 2.2f), 3.8f, vec3(1.0f, 0.2f, 0.6f), 1.0f, 0);
        }
    }
    // missiles
    for (const auto& m : s.missiles()) {
        quat r = quatLookRotation(normalize(m.vel), vec3(0, 1, 0));
        drawMesh(missile_, mat4::trs(m.pos, r, vec3(1.6f)), vec3(1.0f, 0.6f, 0.2f), vec3(1), 0, 0);
    }
    // ships
    for (int i = 0; i < s.players(); ++i) {
        const Ship& sh = s.ship(i);
        if (!sh.active || !sh.alive) continue;
        bool blink = sh.invuln > 0 && sh.rollTime <= 0 && std::fmod(time_ * 10.0f, 1.0f) < 0.35f;
        quat rot = quat::axisAngle(vec3(0, 0, 1), sh.roll + sh.barrel) * quat::axisAngle(vec3(1, 0, 0), sh.pitch);
        ship(sh.kind, sh.pos, rot, accents[i], sh.boostGlow, sh.hurt, 1.0f, blink ? 0.35f : 1.0f);
    }
    // shields
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    setMeshUniforms(shield_);
    for (int i = 0; i < s.players(); ++i) {
        const Ship& sh = s.ship(i);
        if (!sh.alive || (!sh.shieldOn && sh.shieldHit <= 0)) continue;
        shield_.set("uModel", mat4::trs(sh.pos, quat(), vec3(3.4f, 2.2f, 3.2f)));
        shield_.set("uAccent", vec3(0.3f, 0.8f, 1.0f));
        shield_.set("uFlash", sh.shieldHit);
        shield_.set("uFade", sh.shieldOn ? 1.0f : sh.shieldHit);
        sphere_.draw();
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // shots
    for (const auto& b : s.bolts()) {
        vec3 tail = b.pos - normalize(b.vel) * (b.enemy ? 2.2f : 4.5f);
        vec3 col = b.enemy ? vec3(1.0f, 0.2f, 0.65f) : vec3(1.0f, 0.55f, 0.1f);
        streak(tail, b.pos, b.enemy ? 0.32f : 0.22f, col, 2.2f, 1);
        if (b.enemy) billboard(b.pos, 0.9f, col, 0.7f, 0);
    }
    for (const auto& m : s.missiles()) {
        for (int k = 1; k < m.trailN; ++k) {
            float a = float(k) / m.trailN;
            streak(m.trail[k - 1], m.trail[k], 0.25f + (1 - a) * 0.4f, vec3(0.85f, 0.9f, 1.0f), 0.5f * a, 6);
        }
        vec3 back = m.pos - normalize(m.vel) * 0.9f;
        billboard(back, 0.7f, vec3(1.0f, 0.7f, 0.3f), 1.1f, 0);
    }
    // ion sweep blade
    for (const auto& sw : s.sweeps()) {
        float t = std::min(sw.t, 1.0f);
        float x = sw.origin.x - sw.dir * kBoxX * 1.6f + sw.dir * t * kBoxX * 3.2f;
        float fade = sw.t > 1.0f ? 1.0f - (sw.t - 1.0f) / 0.3f : 1.0f;
        vec3 c(x, sw.origin.y, -62.0f);
        glowQuad(c, vec3(float(sw.dir) * 7.0f, 0, 0), vec3(0, 0, 58.0f), vec3(0.4f, 0.85f, 1.0f), 1.6f * fade, 5);
    }
    // particles
    for (const auto& p : s.particles()) {
        float k = p.life / p.maxLife;
        switch (p.kind) {
            case FxKind::Spark: streak(p.pos - p.vel * 0.04f, p.pos, p.size, p.col, k, 1); break;
            case FxKind::Flash: billboard(p.pos, p.size * (1.4f - k * 0.6f), p.col, k * k, 0); break;
            case FxKind::Smoke: billboard(p.pos, p.size * (1.6f - k * 0.6f), p.col, k * 0.6f, 3); break;
            case FxKind::Debris:
            case FxKind::Ember: billboard(p.pos, p.size * 0.6f, vec3(1.0f, 0.45f, 0.15f), k * 0.8f, 0); break;
        }
    }
    for (const auto& r : s.rings()) {
        float k = r.life / r.maxLife;
        if (r.flat) {
            float age = r.maxLife - r.life;
            flatRing(r.pos + vec3(0, 0, -age * 150.0f), vec3(0, 0, 1), r.radius + 4.0f, r.col, k * 1.5f, 0.06f);
            flatRing(r.pos + vec3(0, 0, -age * 120.0f), vec3(0, 0, 1), (r.radius + 4.0f) * 0.75f, vec3(1.0f, 0.7f, 0.3f), k, 0.04f);
        } else {
            billboard(r.pos, r.radius + 0.5f, r.col, k, 2, 0.08f);
        }
    }
    flushGlow();
}

void Renderer::hangar(int pads, const float* padX, const vec3* padCol) {
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    setMeshUniforms(mesh_);
    drawMesh(floor_, mat4::trs(vec3(0, -1.6f, 0), quat(), vec3(40.0f, 1.0f, 40.0f)), vec3(1), vec3(1), 0, 0, 0.5f);
    for (int i = 0; i < pads; ++i) {
        flatRing(vec3(padX[i], -1.5f, 0), vec3(0, 1, 0), 3.0f, padCol[i], 2.0f, 0.035f);
        flatRing(vec3(padX[i], -1.5f, 0), vec3(0, 1, 0), 2.6f, padCol[i], 0.5f, 0.02f);
        billboard(vec3(padX[i], -1.2f, 0), 3.5f, padCol[i], 0.18f, 0);
    }
    flushGlow();
}

void Renderer::finish(vec4 flash) {
    flushGlow();
    if (!scene_.fbo) return;
    scene_.resolve();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(fsVao_);
    bool bloom = bloomA_.fbo && bloomC_.fbo;
    auto pass = [&](Program& p, RenderTarget& dst, GLuint src) {
        glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
        glViewport(0, 0, dst.w, dst.h);
        p.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src);
        p.set("uTex", 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    if (bloom) {
        bright_.use();
        bright_.set("uTexel", vec2(1.0f / scene_.w, 1.0f / scene_.h));
        pass(bright_, bloomA_, scene_.color);
        blur_.use(); blur_.set("uDir", vec2(1.0f / bloomA_.w, 0));
        pass(blur_, bloomB_, bloomA_.color);
        blur_.use(); blur_.set("uDir", vec2(0, 1.0f / bloomA_.h));
        pass(blur_, bloomA_, bloomB_.color);
        blur_.use(); blur_.set("uDir", vec2(1.0f / bloomC_.w, 0));
        pass(blur_, bloomC_, bloomA_.color);
        blur_.use(); blur_.set("uDir", vec2(0, 1.0f / bloomC_.h));
        pass(blur_, bloomD_, bloomC_.color);
        blur_.use(); blur_.set("uDir", vec2(2.0f / bloomC_.w, 0));
        pass(blur_, bloomC_, bloomD_.color);
        blur_.use(); blur_.set("uDir", vec2(0, 2.0f / bloomC_.h));
        pass(blur_, bloomD_, bloomC_.color);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w_, h_);
    composite_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, scene_.color);
    composite_.set("uScene", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom ? bloomA_.color : scene_.color);
    composite_.set("uBloom", 1);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, bloom ? bloomD_.color : scene_.color);
    composite_.set("uBloom2", 2);
    glActiveTexture(GL_TEXTURE0);
    composite_.set("uBloomStrength", bloom ? 0.9f : 0.0f);
    composite_.set("uExposure", 1.0f);
    composite_.set("uFlash", flash);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

}  // namespace ns
