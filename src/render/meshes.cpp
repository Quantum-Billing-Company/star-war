#include "meshes.h"
#include <cmath>
#include "../core/noise.h"

namespace ns {

namespace {
vec4 C(vec3 c, int mat) { return vec4(c, float(mat) / 255.0f); }

const vec3 kHullC(0.74f, 0.76f, 0.80f);
const vec3 kHull2C(0.62f, 0.64f, 0.68f);
const vec3 kDarkC(0.06f, 0.065f, 0.08f);
const vec3 kGlassC(0.03f, 0.07f, 0.14f);
const vec3 kEngineC(1.0f, 0.6f, 0.22f);
const vec3 kLightC(0.35f, 0.8f, 1.0f);
const vec3 kCrystalC(0.07f, 0.035f, 0.09f);
const vec3 kCoreC(1.0f, 0.12f, 0.6f);

// Flat-shaded quad.
void quad(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d, vec4 col) {
    vec3 n = normalize(cross(b - a, d - a));
    uint32_t i = m.add(a, n, col), j = m.add(b, n, col), k = m.add(c, n, col), l = m.add(d, n, col);
    m.addTri(i, j, k);
    m.addTri(i, k, l);
}
void tri(MeshData& m, vec3 a, vec3 b, vec3 c, vec4 col) {
    vec3 n = normalize(cross(b - a, c - a));
    m.addTri(m.add(a, n, col), m.add(b, n, col), m.add(c, n, col));
}

// Any six-faced block from its 8 corners: 0-3 bottom (counter-clockwise seen
// from above), 4-7 top above them.
void block(MeshData& m, const vec3 p[8], vec4 col) {
    quad(m, p[0], p[3], p[2], p[1], col);  // bottom
    quad(m, p[4], p[5], p[6], p[7], col);  // top
    quad(m, p[0], p[1], p[5], p[4], col);
    quad(m, p[1], p[2], p[6], p[5], col);
    quad(m, p[2], p[3], p[7], p[6], col);
    quad(m, p[3], p[0], p[4], p[7], col);
}

void box(MeshData& m, vec3 c, vec3 h, quat r, vec4 col) {
    vec3 p[8];
    const float sx[4] = {-1, 1, 1, -1}, sz[4] = {1, 1, -1, -1};
    for (int i = 0; i < 4; ++i) {
        p[i] = c + r.rotate(vec3(sx[i] * h.x, -h.y, sz[i] * h.z));
        p[i + 4] = c + r.rotate(vec3(sx[i] * h.x, h.y, sz[i] * h.z));
    }
    block(m, p, col);
}

// A wing panel from the root (at the body) to the tip; chord along z.
void wing(MeshData& m, vec3 root, float rootChord, vec3 tip, float tipChord, float thick, vec4 col) {
    float t0 = thick * 0.5f, t1 = thick * 0.3f;
    vec3 p[8] = {
        root + vec3(0, -t0, rootChord * 0.5f), tip + vec3(0, -t1, tipChord * 0.5f), tip + vec3(0, -t1, -tipChord * 0.5f),
        root + vec3(0, -t0, -rootChord * 0.5f), root + vec3(0, t0, rootChord * 0.5f), tip + vec3(0, t1, tipChord * 0.5f),
        tip + vec3(0, t1, -tipChord * 0.5f), root + vec3(0, t0, -rootChord * 0.5f),
    };
    // keep the winding right for either side
    if (tip.x < root.x) {
        std::swap(p[0], p[1]); std::swap(p[2], p[3]); std::swap(p[4], p[5]); std::swap(p[6], p[7]);
    }
    block(m, p, col);
}

// Smooth ellipsoid.
void ellipsoid(MeshData& m, vec3 c, vec3 r, vec4 col, int slices = 20, int stacks = 12, float squashBack = 0) {
    uint32_t base = uint32_t(m.verts.size());
    for (int i = 0; i <= stacks; ++i) {
        float th = kPi * i / stacks;  // from +z (back) to -z (front)
        for (int j = 0; j <= slices; ++j) {
            float ph = kTau * j / slices;
            vec3 u(std::sin(th) * std::cos(ph), std::sin(th) * std::sin(ph), std::cos(th));
            if (squashBack > 0 && u.z > 0) u.z *= 1.0f - squashBack;
            vec3 p = c + vec3(u.x * r.x, u.y * r.y, u.z * r.z);
            vec3 n = normalize(vec3(u.x / r.x, u.y / r.y, u.z / r.z));
            m.add(p, n, col);
        }
    }
    for (int i = 0; i < stacks; ++i)
        for (int j = 0; j < slices; ++j) {
            uint32_t a = base + uint32_t(i * (slices + 1) + j), b = a + 1, cc = a + uint32_t(slices + 1), d = cc + 1;
            m.addTri(a, b, cc);
            m.addTri(b, d, cc);
        }
}

// Cylinder from a to b.
void cylinder(MeshData& m, vec3 a, vec3 b, float r, vec4 col, int seg = 14, bool caps = true, float r2 = -1) {
    if (r2 < 0) r2 = r;
    vec3 ax = normalize(b - a);
    vec3 t1 = normalize(cross(ax, std::fabs(ax.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(ax, t1);
    uint32_t base = uint32_t(m.verts.size());
    for (int j = 0; j <= seg; ++j) {
        float an = kTau * j / seg;
        vec3 d = t1 * std::cos(an) + t2 * std::sin(an);
        vec3 n = normalize(d + ax * ((r - r2) / std::max(0.01f, length(b - a))));
        m.add(a + d * r, n, col);
        m.add(b + d * r2, n, col);
    }
    for (int j = 0; j < seg; ++j) {
        uint32_t i = base + uint32_t(j * 2);
        m.addTri(i, i + 2, i + 1);
        m.addTri(i + 1, i + 2, i + 3);
    }
    if (!caps) return;
    for (int e = 0; e < 2; ++e) {
        vec3 c = e == 0 ? a : b;
        float rr = e == 0 ? r : r2;
        vec3 n = e == 0 ? -ax : ax;
        uint32_t ci = m.add(c, n, col);
        uint32_t b0 = uint32_t(m.verts.size());
        for (int j = 0; j <= seg; ++j) {
            float an = kTau * j / seg;
            m.add(c + (t1 * std::cos(an) + t2 * std::sin(an)) * rr, n, col);
        }
        for (int j = 0; j < seg; ++j) {
            if (e == 0) m.addTri(ci, b0 + uint32_t(j + 1), b0 + uint32_t(j));
            else m.addTri(ci, b0 + uint32_t(j), b0 + uint32_t(j + 1));
        }
    }
}

void disc(MeshData& m, vec3 c, vec3 normal, float r, vec4 col, int seg = 16) {
    vec3 t1 = normalize(cross(normal, std::fabs(normal.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(normal, t1);
    uint32_t ci = m.add(c, normal, col);
    uint32_t b0 = uint32_t(m.verts.size());
    for (int j = 0; j <= seg; ++j) {
        float an = kTau * j / seg;
        m.add(c + (t1 * std::cos(an) + t2 * std::sin(an)) * r, normal, col);
    }
    for (int j = 0; j < seg; ++j) m.addTri(ci, b0 + uint32_t(j), b0 + uint32_t(j + 1));
}

void cone(MeshData& m, vec3 base, vec3 tip, float r, vec4 col, int seg = 10) {
    vec3 ax = normalize(tip - base);
    vec3 t1 = normalize(cross(ax, std::fabs(ax.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(ax, t1);
    float len = length(tip - base);
    for (int j = 0; j < seg; ++j) {
        float a0 = kTau * j / seg, a1 = kTau * (j + 1) / seg;
        vec3 d0 = t1 * std::cos(a0) + t2 * std::sin(a0), d1 = t1 * std::cos(a1) + t2 * std::sin(a1);
        vec3 n0 = normalize(d0 * len + ax * r), n1 = normalize(d1 * len + ax * r);
        uint32_t i = m.add(base + d0 * r, n0, col), k = m.add(base + d1 * r, n1, col), t = m.add(tip, normalize(n0 + n1), col);
        m.addTri(i, k, t);
    }
}

void torus(MeshData& m, vec3 c, vec3 axis, float R, float r, vec4 col, float depthScale = 1.0f, int seg = 48, int sides = 10) {
    vec3 t1 = normalize(cross(axis, std::fabs(axis.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(axis, t1);
    uint32_t base = uint32_t(m.verts.size());
    for (int i = 0; i <= seg; ++i) {
        float u = kTau * i / seg;
        vec3 dir = t1 * std::cos(u) + t2 * std::sin(u);
        for (int j = 0; j <= sides; ++j) {
            float v = kTau * j / sides;
            vec3 n = dir * std::cos(v) + axis * std::sin(v);
            vec3 p = c + dir * (R + r * std::cos(v)) + axis * (r * std::sin(v) * depthScale);
            vec3 nn = normalize(dir * std::cos(v) + axis * (std::sin(v) / depthScale));
            (void)n;
            m.add(p, nn, col);
        }
    }
    for (int i = 0; i < seg; ++i)
        for (int j = 0; j < sides; ++j) {
            uint32_t a = base + uint32_t(i * (sides + 1) + j), b = a + uint32_t(sides + 1), cc = a + 1, d = b + 1;
            m.addTri(a, b, cc);
            m.addTri(cc, b, d);
        }
}

// Icosphere, flat shaded, with an optional bump per vertex.
void ico(MeshData& m, vec3 c, vec3 s, quat rot, vec4 col, int subdiv, uint32_t seed = 0, float rough = 0) {
    float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    std::vector<vec3> v = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
                           {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    std::vector<int> f = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                          3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (auto& p : v) p = normalize(p);
    for (int s2 = 0; s2 < subdiv; ++s2) {
        std::vector<int> nf;
        for (size_t i = 0; i < f.size(); i += 3) {
            int a = f[i], b = f[i + 1], cc = f[i + 2];
            v.push_back(normalize(v[size_t(a)] + v[size_t(b)]));
            int ab = int(v.size()) - 1;
            v.push_back(normalize(v[size_t(b)] + v[size_t(cc)]));
            int bc = int(v.size()) - 1;
            v.push_back(normalize(v[size_t(cc)] + v[size_t(a)]));
            int ca = int(v.size()) - 1;
            int add[12] = {a, ab, ca, b, bc, ab, cc, ca, bc, ab, bc, ca};
            nf.insert(nf.end(), add, add + 12);
        }
        f.swap(nf);
    }
    if (rough > 0)
        for (auto& p : v) {
            float n = noise2(p.x * 2.3f + p.z * 1.7f, p.y * 2.3f - p.z * 1.1f, seed) + 0.5f * noise2(p.x * 5.0f, p.y * 5.0f + p.z * 3.0f, seed + 9);
            p = p * (1.0f + n * rough);
        }
    for (size_t i = 0; i < f.size(); i += 3) {
        vec3 a = c + rot.rotate(v[size_t(f[i])] * s), b = c + rot.rotate(v[size_t(f[i + 1])] * s), cc = c + rot.rotate(v[size_t(f[i + 2])] * s);
        tri(m, a, b, cc, col);
    }
}

void engineBell(MeshData& m, vec3 front, vec3 back, float r) {
    cylinder(m, front, back, r, C(kDarkC, MDark), 16, false, r * 0.92f);
    disc(m, back - vec3(0, 0, 0.02f), vec3(0, 0, 1), r * 0.8f, C(kEngineC, MEngine), 16);
    torus(m, back, vec3(0, 0, 1), r * 0.88f, r * 0.08f, C(kHull2C, MDark), 1.0f, 16, 6);
}
}  // namespace

MeshData buildShip(ShipKind k) {
    MeshData m;
    vec4 hull = C(kHullC, MHull), hull2 = C(kHull2C, MHull), acc = C(vec3(1, 1, 1), MAccent), dark = C(kDarkC, MDark);
    vec4 glass = C(kGlassC, MGlass), light = C(kLightC, MLight);
    switch (k) {
        case ShipKind::Saqr: {
            ellipsoid(m, vec3(0, 0, 0), vec3(0.34f, 0.24f, 1.75f), hull, 20, 14, 0.4f);
            cone(m, vec3(0, -0.01f, -1.35f), vec3(0, -0.04f, -2.55f), 0.2f, hull2, 12);
            ellipsoid(m, vec3(0, 0.2f, -0.55f), vec3(0.2f, 0.14f, 0.7f), glass, 16, 10);
            box(m, vec3(0, 0.2f, 0.55f), vec3(0.1f, 0.06f, 0.75f), quat(), acc);
            for (int s = -1; s <= 1; s += 2) {
                float sx = float(s);
                wing(m, vec3(sx * 0.28f, -0.02f, 0.35f), 1.05f, vec3(sx * 2.35f, 0.08f, -0.45f), 0.48f, 0.1f, hull);
                wing(m, vec3(sx * 0.6f, 0.035f, 0.2f), 0.28f, vec3(sx * 2.2f, 0.115f, -0.48f), 0.12f, 0.05f, acc);
                cylinder(m, vec3(sx * 2.3f, 0.07f, 0.1f), vec3(sx * 2.3f, 0.07f, -1.5f), 0.075f, dark, 10);
                ellipsoid(m, vec3(sx * 2.3f, 0.07f, -1.52f), vec3(0.05f, 0.05f, 0.05f), light, 8, 6);
                engineBell(m, vec3(sx * 0.55f, -0.02f, 0.8f), vec3(sx * 0.55f, -0.02f, 1.95f), 0.24f);
                wing(m, vec3(sx * 0.3f, 0.15f, 1.35f), 0.6f, vec3(sx * 0.55f, 0.55f, 1.65f), 0.3f, 0.04f, acc);
            }
            break;
        }
        case ShipKind::Noor: {
            cylinder(m, vec3(0, 0, 1.85f), vec3(0, 0, -1.6f), 0.3f, hull, 8, true, 0.26f);
            cone(m, vec3(0, 0, -1.6f), vec3(0, 0, -2.6f), 0.26f, hull2, 8);
            ellipsoid(m, vec3(0, 0.24f, -0.75f), vec3(0.16f, 0.11f, 0.6f), glass, 14, 8);
            torus(m, vec3(0, 0, 0.85f), vec3(0, 0, 1), 1.38f, 0.1f, acc, 2.4f, 56, 10);
            torus(m, vec3(0, 0, 0.85f), vec3(0, 0, 1), 1.38f, 0.025f, light, 1.0f, 56, 6);
            for (int a = 0; a < 4; ++a) {
                float an = kPi * 0.25f + a * kPi * 0.5f;
                vec3 d(std::cos(an), std::sin(an), 0);
                box(m, d * 0.8f + vec3(0, 0, 0.85f), vec3(0.55f, 0.035f, 0.18f), quat::axisAngle(vec3(0, 0, 1), an), hull);
            }
            engineBell(m, vec3(0, 0, 1.5f), vec3(0, 0, 2.05f), 0.25f);
            box(m, vec3(0, 0.3f, 0.2f), vec3(0.05f, 0.05f, 0.9f), quat(), acc);
            break;
        }
        case ShipKind::Raad: {
            ellipsoid(m, vec3(0, 0, 0.1f), vec3(0.66f, 0.34f, 1.7f), hull, 22, 14, 0.5f);
            ellipsoid(m, vec3(0, -0.05f, -1.65f), vec3(0.42f, 0.22f, 0.7f), hull2, 16, 10);
            ellipsoid(m, vec3(0, 0.3f, -0.9f), vec3(0.3f, 0.14f, 0.5f), glass, 16, 10);
            box(m, vec3(0, 0.33f, 0.4f), vec3(0.42f, 0.05f, 0.85f), quat(), acc);
            for (int s = -1; s <= 1; s += 2) {
                float sx = float(s);
                wing(m, vec3(sx * 0.5f, 0, 0.35f), 1.4f, vec3(sx * 2.15f, 0, 0.25f), 1.1f, 0.12f, hull);
                box(m, vec3(sx * 1.45f, 0.075f, 0.3f), vec3(0.65f, 0.02f, 0.07f), quat(), acc);
                cylinder(m, vec3(sx * 2.4f, 0, 1.4f), vec3(sx * 2.4f, 0, -1.25f), 0.3f, dark, 16);
                cylinder(m, vec3(sx * 2.4f, 0, -1.25f), vec3(sx * 2.4f, 0, -1.9f), 0.07f, hull2, 8);
                ellipsoid(m, vec3(sx * 2.4f, 0.0f, -1.95f), vec3(0.05f, 0.05f, 0.05f), light, 8, 6);
                engineBell(m, vec3(sx * 2.4f, 0, 1.3f), vec3(sx * 2.4f, 0, 1.6f), 0.26f);
                box(m, vec3(sx * 2.4f, 0.34f, 0.3f), vec3(0.04f, 0.08f, 0.9f), quat(), acc);
            }
            engineBell(m, vec3(0, 0, 1.4f), vec3(0, 0, 1.82f), 0.36f);
            break;
        }
    }
    return m;
}

int shipEngines(ShipKind k, vec3* out, float* radius) {
    switch (k) {
        case ShipKind::Saqr: out[0] = vec3(-0.55f, -0.02f, 2.0f); out[1] = vec3(0.55f, -0.02f, 2.0f); *radius = 0.22f; return 2;
        case ShipKind::Noor: out[0] = vec3(0, 0, 2.1f); *radius = 0.24f; return 1;
        case ShipKind::Raad:
            out[0] = vec3(-2.4f, 0, 1.65f); out[1] = vec3(2.4f, 0, 1.65f); out[2] = vec3(0, 0, 1.87f); *radius = 0.28f; return 3;
    }
    return 0;
}

vec3 shipGun(ShipKind k, int side) {
    float sx = side == 0 ? -1.0f : 1.0f;
    switch (k) {
        case ShipKind::Saqr: return vec3(sx * 2.3f, 0.07f, -1.6f);
        case ShipKind::Noor: return vec3(sx * 1.2f, 0, -0.2f);
        case ShipKind::Raad: return vec3(sx * 2.4f, 0, -2.0f);
    }
    return vec3(0, 0, 0);
}

MeshData buildShard() {
    MeshData m;
    vec4 cr = C(kCrystalC, MCrystal), core = C(kCoreC, MCore);
    ico(m, vec3(0, 0, 0), vec3(0.75f, 0.55f, 1.25f), quat(), cr, 1);
    ico(m, vec3(0, 0, -0.25f), vec3(0.3f, 0.3f, 0.3f), quat(), core, 1);
    for (int i = 0; i < 6; ++i) {
        float a = i * kPi / 3 + 0.3f;
        vec3 d = normalize(vec3(std::cos(a), std::sin(a), -0.15f));
        cone(m, d * 0.5f, d * 1.9f, 0.13f, cr, 4);
    }
    ico(m, vec3(0, 0, -1.25f), vec3(0.1f), quat(), core, 0);
    return m;
}

MeshData buildDiver() {
    MeshData m;
    vec4 cr = C(kCrystalC, MCrystal), core = C(kCoreC, MCore);
    ico(m, vec3(0, 0, 0), vec3(0.45f, 0.3f, 1.7f), quat(), cr, 0);
    for (int s = -1; s <= 1; s += 2) {
        float sx = float(s);
        wing(m, vec3(sx * 0.2f, 0, 0.3f), 1.2f, vec3(sx * 1.5f, 0.0f, 1.2f), 0.3f, 0.06f, cr);
    }
    ico(m, vec3(0, 0, 0.9f), vec3(0.22f, 0.22f, 0.35f), quat(), core, 1);
    cone(m, vec3(0, 0.25f, 0.2f), vec3(0, 0.75f, 1.2f), 0.08f, cr, 4);
    return m;
}

MeshData buildMine() {
    MeshData m;
    ico(m, vec3(0, 0, 0), vec3(0.85f), quat(), C(vec3(0.16f, 0.15f, 0.17f), MDark), 2);
    torus(m, vec3(0, 0, 0), vec3(0, 1, 0), 0.86f, 0.07f, C(vec3(1.0f, 0.45f, 0.1f), MCore), 1.0f, 32, 6);
    for (int i = 0; i < 8; ++i) {
        float a = i * kPi / 4;
        vec3 d = normalize(vec3(std::cos(a), (i % 2 ? 0.5f : -0.5f), std::sin(a)));
        cone(m, d * 0.7f, d * 1.45f, 0.12f, C(vec3(0.3f, 0.3f, 0.32f), MDark), 6);
    }
    return m;
}

MeshData buildRock(uint32_t seed) {
    MeshData m;
    ico(m, vec3(0, 0, 0), vec3(1.0f, 0.85f, 0.95f), quat(), C(vec3(0.36f, 0.32f, 0.3f), MRock), 2, seed, 0.35f);
    return m;
}

MeshData buildCarrier() {
    MeshData m;
    vec4 hull = C(vec3(0.11f, 0.1f, 0.13f), MCarrier), lit = C(vec3(1.0f, 0.15f, 0.55f), MCarrierLight);
    cylinder(m, vec3(0, 0, -9.0f), vec3(0, 0, 8.0f), 2.3f, hull, 6, true, 2.0f);
    cone(m, vec3(0, 0, 8.0f), vec3(0, -0.4f, 12.5f), 2.0f, hull, 6);
    box(m, vec3(0, 2.0f, -1.0f), vec3(0.8f, 0.9f, 4.5f), quat(), hull);
    for (int s = -1; s <= 1; s += 2) {
        float sx = float(s);
        wing(m, vec3(sx * 2.0f, 0, -2.0f), 10.0f, vec3(sx * 7.5f, -0.6f, -4.5f), 4.0f, 0.8f, hull);
        cylinder(m, vec3(sx * 7.2f, -0.6f, -6.5f), vec3(sx * 7.2f, -0.6f, -1.5f), 0.7f, hull, 8);
        disc(m, vec3(sx * 7.2f, -0.6f, -6.55f), vec3(0, 0, -1), 0.55f, lit, 12);
        for (int k = 0; k < 7; ++k) box(m, vec3(sx * 2.25f, 0.6f, -6.0f + k * 2.1f), vec3(0.06f, 0.08f, 0.5f), quat(), lit);
        box(m, vec3(sx * 4.6f, -0.05f, -3.0f), vec3(2.0f, 0.06f, 0.08f), quat::axisAngle(vec3(0, 0, 1), sx * -0.1f), lit);
    }
    disc(m, vec3(0, 0, -9.05f), vec3(0, 0, -1), 1.7f, lit, 18);
    ico(m, vec3(0, -0.4f, 11.0f), vec3(0.5f), quat(), C(kCoreC, MCore), 1);
    return m;
}

MeshData buildMissile() {
    MeshData m;
    cylinder(m, vec3(0, 0, 0.5f), vec3(0, 0, -0.4f), 0.11f, C(vec3(0.8f, 0.8f, 0.82f), MHull), 8);
    cone(m, vec3(0, 0, -0.4f), vec3(0, 0, -0.8f), 0.11f, C(vec3(1.0f, 0.6f, 0.2f), MAccent), 8);
    for (int a = 0; a < 4; ++a) {
        float an = a * kPi * 0.5f;
        box(m, vec3(std::cos(an) * 0.16f, std::sin(an) * 0.16f, 0.4f), vec3(0.08f, 0.01f, 0.12f), quat::axisAngle(vec3(0, 0, 1), an), C(kDarkC, MDark));
    }
    return m;
}

MeshData buildSphere(int slices, int stacks) {
    MeshData m;
    ellipsoid(m, vec3(0, 0, 0), vec3(1.0f), vec4(1, 1, 1, 0), slices, stacks);
    return m;
}

MeshData buildDisc(int segs) {
    MeshData m;
    disc(m, vec3(0, 0, 0), vec3(0, 1, 0), 1.0f, C(vec3(0.05f, 0.06f, 0.09f), MFloor), segs);
    return m;
}

}  // namespace ns
