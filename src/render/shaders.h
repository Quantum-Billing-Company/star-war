// GLSL ES 3.0 shaders for space: the sky (stars, nebula, planet), lit meshes,
// glowing billboards, the shield bubble and the bloom post process.
#pragma once

namespace ns {
namespace glsl {

// Shared: the tiling 3D noise volume (r smooth, g finer, b fine, a cells).
static const char* kCommon = R"(
precision highp float;
precision highp int;
uniform highp sampler3D uNoise;
float nz(vec3 p) { return texture(uNoise, p).r; }
float nz2(vec3 p) { return texture(uNoise, p).g; }
float nz3(vec3 p) { return texture(uNoise, p).b; }
float cells(vec3 p) { return texture(uNoise, p).a; }
float fbm(vec3 p) { return nz(p) * 0.55 + nz2(p * 2.03) * 0.3 + nz3(p * 4.01) * 0.15; }
float hash13(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}
)";

static const char* kFullscreenVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
out vec2 vUV;
out vec2 vNdc;
void main() {
    vUV = aPos.xy * 0.5 + 0.5;
    vNdc = aPos.xy;
    gl_Position = vec4(aPos.xy, 0.999, 1.0);
}
)";

// ---------------------------------------------------------------- sky
static const char* kSkyFS = R"(
in vec2 vUV;
in vec2 vNdc;
uniform mat4 uInvViewProj;
uniform vec3 uCamPos;
uniform float uTime;
uniform vec3 uSunDir;
uniform vec3 uPlanetDir;
uniform float uPlanetSize;
uniform vec3 uPlanetA;
uniform vec3 uPlanetB;
uniform vec3 uRim;
uniform vec3 uNebA;
uniform vec3 uNebB;
uniform vec3 uNebC;
uniform float uStars;
out vec4 fragColor;

float starLayer(vec3 d, float scale, float thresh) {
    vec3 p = d * scale;
    vec3 c = floor(p);
    float h = hash13(c);
    if (h < thresh) return 0.0;
    vec3 j = c + vec3(hash13(c + 7.1), hash13(c + 3.7), hash13(c + 11.3));
    float dist = length(p - j);
    float b = (h - thresh) / (1.0 - thresh);
    return b * b * smoothstep(0.22, 0.0, dist);
}

void main() {
    vec4 far = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCamPos);
    // nebula clouds
    float n = fbm(dir * 0.55 + vec3(0.13, 0.27, 0.41));
    float n2 = fbm(dir * 1.3 + vec3(0.7, 0.1, 0.3));
    vec3 neb = mix(uNebA, uNebC, smoothstep(0.35, 0.6, n));
    neb = mix(neb, uNebB, smoothstep(0.55, 0.78, n2) * 0.9);
    neb *= 0.6 + 0.8 * smoothstep(0.3, 0.7, n * n2 * 2.0);
    vec3 col = neb;
    // stars, three sizes, a few tinted
    float s = starLayer(dir, 160.0, 0.86) * 2.5 + starLayer(dir, 330.0, 0.9) * 1.6 + starLayer(dir, 620.0, 0.93) * 1.0;
    vec3 tint = mix(vec3(1.0, 0.85, 0.7), vec3(0.7, 0.85, 1.0), hash13(floor(dir * 160.0)));
    col += s * tint * uStars * (0.8 + 0.2 * sin(uTime * 3.0 + hash13(floor(dir * 330.0)) * 40.0));
    // a far sun glow
    float sd = max(dot(dir, uSunDir), 0.0);
    col += vec3(1.0, 0.85, 0.65) * (pow(sd, 900.0) * 6.0 + pow(sd, 60.0) * 0.12);
    // the planet: ray against a sphere far away
    vec3 c = uPlanetDir * 1000.0;
    float r = 1000.0 * uPlanetSize;
    float b = dot(dir, c);
    float h = b * b - dot(c, c) + r * r;
    float rimGlow = 0.0;
    if (h > 0.0) {
        float t = b - sqrt(h);
        vec3 p = dir * t;
        vec3 nrm = normalize(p - c);
        vec3 q = nrm;
        float ang = uTime * 0.01;
        q.xz = mat2(cos(ang), -sin(ang), sin(ang), cos(ang)) * q.xz;
        float bands = fbm(vec3(q.x * 1.5, q.y * 5.0 + fbm(q * 2.0) * 1.5, q.z * 1.5));
        vec3 surf = mix(uPlanetA, uPlanetB, smoothstep(0.3, 0.75, bands));
        float clouds = smoothstep(0.55, 0.75, fbm(q * 3.0 + vec3(ang * 3.0, 0.0, 0.0)));
        surf = mix(surf, vec3(0.85), clouds * 0.5);
        float lit = max(dot(nrm, uSunDir), 0.0);
        float fres = pow(1.0 - max(dot(nrm, -dir), 0.0), 3.0);
        col = surf * (lit * 1.1 + 0.03) + uRim * fres * (0.4 + lit * 1.6);
    } else {
        // atmosphere halo around the edge
        float edge = sqrt(max(0.0, dot(c, c) - b * b)) - r;
        rimGlow = exp(-max(edge, 0.0) / (r * 0.06)) * smoothstep(-0.3, 0.4, dot(normalize(dir - uPlanetDir * b / length(c)), uSunDir));
        col += uRim * rimGlow * 0.8;
    }
    fragColor = vec4(col, 1.0);
}
)";

// ---------------------------------------------------------------- meshes
static const char* kMeshVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec4 aCol;
layout(location=3) in vec2 aUV;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vPos;
out vec3 vN;
out vec4 vCol;
out vec3 vLocal;
void main() {
    vec4 w = uModel * vec4(aPos, 1.0);
    vPos = w.xyz;
    vLocal = aPos;
    vN = mat3(uModel) * aNrm;
    vCol = aCol;
    gl_Position = uViewProj * w;
}
)";

static const char* kMeshFS = R"(
in vec3 vPos;
in vec3 vN;
in vec4 vCol;
in vec3 vLocal;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunCol;
uniform vec3 uFillCol;
uniform vec3 uFillDir;
uniform float uTime;
uniform vec3 uAccent;
uniform vec3 uEngine;
uniform float uHurt;
uniform float uFlash;
uniform float uFade;
out vec4 fragColor;

vec3 env(vec3 r) {
    float t = r.y * 0.5 + 0.5;
    vec3 c = mix(vec3(0.02, 0.02, 0.05), vec3(0.12, 0.10, 0.22), t);
    c += uSunCol * pow(max(dot(r, uSunDir), 0.0), 40.0) * 2.0;
    c += uFillCol * pow(max(dot(r, uFillDir), 0.0), 6.0) * 0.6;
    return c;
}

vec3 lit(vec3 albedo, vec3 n, vec3 v, float metal, float gloss, float spec) {
    vec3 l = normalize(uSunDir);
    float ndl = max(dot(n, l), 0.0);
    vec3 h = normalize(l + v);
    float ndh = max(dot(n, h), 0.0);
    float ndv = max(dot(n, v), 0.0);
    float fres = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
    vec3 diff = albedo * (1.0 - metal * 0.7);
    vec3 specCol = mix(vec3(1.0), albedo, metal);
    vec3 col = diff * (ndl * uSunCol + max(dot(n, uFillDir), 0.0) * uFillCol * 0.8 + vec3(0.03, 0.03, 0.06));
    col += specCol * pow(ndh, gloss) * (gloss + 8.0) / 25.0 * spec * uSunCol * ndl;
    col += env(reflect(-v, n)) * specCol * (0.15 + 0.85 * fres) * spec * 0.8;
    // rim light, so ships read against space
    col += vec3(0.25, 0.4, 0.8) * pow(1.0 - ndv, 3.0) * 0.35;
    return col;
}

void main() {
    vec3 v = normalize(uCamPos - vPos);
    vec3 n = normalize(vN);
    if (dot(n, v) < 0.0) n = -n;
    int mat = int(vCol.a * 255.0 + 0.5);
    vec3 base = vCol.rgb;
    vec3 col;
    if (mat == 0 || mat == 9) {
        // painted metal with panel lines and a little wear
        vec3 q = vLocal * (mat == 9 ? 0.12 : 0.35);
        float cl = cells(q);
        float line = 1.0 - smoothstep(0.02, 0.07, fract(cl * 6.0));
        float panel = nz3(floor(vLocal * (mat == 9 ? 0.6 : 2.2)) * 0.13);
        vec3 a = base * (0.85 + 0.25 * panel) * (1.0 - 0.45 * line);
        float wear = smoothstep(0.6, 0.8, fbm(vLocal * 0.9));
        a = mix(a, a * 0.6, wear * 0.4);
        col = lit(a, n, v, mat == 9 ? 0.7 : 0.55, 60.0, mat == 9 ? 0.6 : 0.9);
    } else if (mat == 1) {
        col = lit(uAccent, n, v, 0.3, 40.0, 0.7);
    } else if (mat == 2) {
        col = lit(base, n, v, 0.8, 30.0, 0.6);
    } else if (mat == 3) {
        col = lit(base, n, v, 0.1, 160.0, 1.6) + vec3(0.05, 0.15, 0.3) * 0.3;
    } else if (mat == 4) {
        col = uEngine;
    } else if (mat == 5) {
        col = base * (2.5 + 1.5 * step(0.5, fract(uTime * 1.3)));
    } else if (mat == 6) {
        // dark crystal: sharp glints on the facets
        col = lit(base, n, v, 0.4, 120.0, 1.4);
        col += vec3(0.6, 0.1, 0.5) * pow(1.0 - max(dot(n, v), 0.0), 2.0) * 0.5;
    } else if (mat == 7) {
        col = base * (3.0 + 1.5 * sin(uTime * 6.0 + vLocal.x * 3.0));
    } else if (mat == 8) {
        float k = fbm(vLocal * 0.7);
        vec3 a = base * (0.6 + 0.6 * k) * mix(vec3(1.0), vec3(0.85, 0.75, 0.65), nz2(vLocal * 0.5));
        col = lit(a, n, v, 0.0, 10.0, 0.08);
    } else if (mat == 10) {
        col = base * (3.0 + 0.8 * sin(uTime * 3.0 + vLocal.z * 0.8));
    } else {
        // hangar floor: dark and glossy
        float grid = max(smoothstep(0.96, 1.0, fract(vLocal.x * 6.0)), smoothstep(0.96, 1.0, fract(vLocal.z * 6.0)));
        col = lit(base, n, v, 0.6, 200.0, 1.2) + vec3(0.1, 0.2, 0.35) * grid * 0.25;
    }
    col = mix(col, col * vec3(1.6, 0.5, 0.5) + vec3(0.4, 0.0, 0.0), uHurt);
    col += vec3(1.5, 1.2, 1.0) * uFlash;
    fragColor = vec4(col * uFade, 1.0);
}
)";

// ---------------------------------------------------------------- glows
// Vertex: pos = world position of a quad corner, nrm.xy = corner (-1..1),
// nrm.z = kind, col = color, uv.x = intensity, uv.y = extra.
static const char* kGlowVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec4 aCol;
layout(location=3) in vec2 aUV;
uniform mat4 uViewProj;
out vec2 vC;
out vec4 vCol;
out vec2 vP;
flat out int vKind;
void main() {
    vC = aNrm.xy;
    vKind = int(aNrm.z + 0.5);
    vCol = aCol;
    vP = aUV;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

static const char* kGlowFS = R"(#version 300 es
precision mediump float;
in vec2 vC;
in vec4 vCol;
in vec2 vP;
flat in int vKind;
out vec4 fragColor;
void main() {
    float r = length(vC);
    float a;
    vec3 col = vCol.rgb;
    if (vKind == 0) {          // soft dot / flash
        a = exp(-r * r * 4.0) + exp(-r * 14.0) * 0.6;
        a *= 1.0 - smoothstep(0.85, 1.0, r);
    } else if (vKind == 1) {   // bolt / spark: bright core, colored halo
        float y = abs(vC.y);
        float x = abs(vC.x);
        float core = smoothstep(0.35, 0.0, y) * smoothstep(1.0, 0.7, x);
        float halo = exp(-y * y * 6.0) * smoothstep(1.0, 0.4, x);
        col = mix(col, vec3(1.0), core * 0.7);
        a = core * 1.5 + halo * 0.6;
    } else if (vKind == 2) {   // ring
        float w = max(vP.y, 0.02);
        a = exp(-pow((r - 0.9) / w, 2.0)) * smoothstep(1.0, 0.95, r);
    } else if (vKind == 3) {   // smoke puff
        a = exp(-r * r * 3.0) * 0.35;
        a *= 1.0 - smoothstep(0.8, 1.0, r);
    } else if (vKind == 4) {   // dust streak
        a = exp(-vC.y * vC.y * 8.0) * (1.0 - abs(vC.x)) ;
    } else if (vKind == 5) {   // sweep blade: bright leading edge fading behind
        float edge = smoothstep(-1.0, 1.0, vC.x);
        a = pow(edge, 4.0) * exp(-vC.y * vC.y * 3.0) * 1.5;
        col = mix(col, vec3(1.0), pow(edge, 12.0) * 0.6);
    } else {                   // ribbon: soft across, fades along
        a = exp(-vC.y * vC.y * 4.0);
    }
    fragColor = vec4(col * a * vP.x, 1.0);
}
)";

static const char* kShieldFS = R"(
in vec3 vPos;
in vec3 vN;
in vec4 vCol;
in vec3 vLocal;
uniform vec3 uCamPos;
uniform vec3 uAccent;
uniform float uTime;
uniform float uFlash;
uniform float uFade;
out vec4 fragColor;
void main() {
    vec3 v = normalize(uCamPos - vPos);
    vec3 n = normalize(vN);
    float facing = abs(dot(n, v));
    float fres = pow(1.0 - facing, 2.5);
    float cl = cells(vLocal * 0.35 + vec3(0.0, uTime * 0.05, 0.0));
    float hex = smoothstep(0.08, 0.0, abs(fract(cl * 5.0) - 0.5) - 0.42);
    float wave = 0.5 + 0.5 * sin(vLocal.y * 6.0 - uTime * 8.0);
    float a = fres * 1.4 + hex * 0.18 * (0.5 + wave) + uFlash * (0.4 + fres);
    fragColor = vec4(uAccent * a * uFade, 1.0);
}
)";

// ---------------------------------------------------------------- post
static const char* kBrightFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uTexel;
out vec4 fragColor;
void main() {
    vec3 c = texture(uTex, vUV + uTexel * vec2(-1, -1)).rgb + texture(uTex, vUV + uTexel * vec2(1, -1)).rgb +
             texture(uTex, vUV + uTexel * vec2(-1, 1)).rgb + texture(uTex, vUV + uTexel * vec2(1, 1)).rgb;
    c *= 0.25;
    float l = max(max(c.r, c.g), c.b);
    c *= smoothstep(0.75, 1.8, l);
    fragColor = vec4(min(c, vec3(40.0)), 1.0);
}
)";

static const char* kBlurFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uDir;
out vec4 fragColor;
void main() {
    vec3 c = texture(uTex, vUV).rgb * 0.227;
    c += texture(uTex, vUV + uDir * 1.385).rgb * 0.316;
    c += texture(uTex, vUV - uDir * 1.385).rgb * 0.316;
    c += texture(uTex, vUV + uDir * 3.231).rgb * 0.070;
    c += texture(uTex, vUV - uDir * 3.231).rgb * 0.070;
    fragColor = vec4(c, 1.0);
}
)";

static const char* kCompositeFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform sampler2D uBloom2;
uniform float uBloomStrength;
uniform float uExposure;
uniform vec4 uFlash;
out vec4 fragColor;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec3 c = texture(uScene, vUV).rgb;
    vec3 b = texture(uBloom, vUV).rgb * 0.8 + texture(uBloom2, vUV).rgb * 1.0;
    c += b * uBloomStrength;
    c = aces(c * uExposure);
    vec2 q = vUV - 0.5;
    c *= 1.0 - dot(q, q) * 0.7;
    c = pow(c, vec3(1.0 / 2.2));
    c = mix(c, uFlash.rgb, uFlash.a);
    fragColor = vec4(c, 1.0);
}
)";

}  // namespace glsl
}  // namespace ns
