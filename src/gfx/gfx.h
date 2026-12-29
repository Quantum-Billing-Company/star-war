// Thin helpers around OpenGL ES 3.0: shaders, meshes, textures and render targets.
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include "gl.h"
#include "../core/math.h"

namespace ns {

void logInfo(const char* fmt, ...);

class Program {
public:
    bool build(const char* name, const std::string& vs, const std::string& fs);
    void use() const { glUseProgram(id_); }
    GLint loc(const char* name);
    void set(const char* n, float v) { glUniform1f(loc(n), v); }
    void set(const char* n, int v) { glUniform1i(loc(n), v); }
    void set(const char* n, vec2 v) { glUniform2f(loc(n), v.x, v.y); }
    void set(const char* n, vec3 v) { glUniform3f(loc(n), v.x, v.y, v.z); }
    void set(const char* n, vec4 v) { glUniform4f(loc(n), v.x, v.y, v.z, v.w); }
    void set(const char* n, const mat4& m) { glUniformMatrix4fv(loc(n), 1, GL_FALSE, m.m); }
    GLuint id() const { return id_; }
    void destroy();

private:
    GLuint id_ = 0;
    std::unordered_map<std::string, GLint> locs_;
};

// Standard vertex: position, normal, RGBA color (alpha = material), uv.
struct Vertex {
    vec3 pos;
    vec3 nrm;
    uint8_t col[4];
    float u, v;
};

struct MeshData {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    void addTri(uint32_t a, uint32_t b, uint32_t c) { idx.push_back(a); idx.push_back(b); idx.push_back(c); }
    uint32_t add(vec3 p, vec3 n, vec4 c, float u = 0, float v = 0) {
        Vertex vx;
        vx.pos = p; vx.nrm = n;
        vx.col[0] = uint8_t(saturate(c.x) * 255.0f + 0.5f);
        vx.col[1] = uint8_t(saturate(c.y) * 255.0f + 0.5f);
        vx.col[2] = uint8_t(saturate(c.z) * 255.0f + 0.5f);
        vx.col[3] = uint8_t(saturate(c.w) * 255.0f + 0.5f);
        vx.u = u; vx.v = v;
        verts.push_back(vx);
        return uint32_t(verts.size() - 1);
    }
    void computeNormals();
    void append(const MeshData& o, const mat4& xf);
};

class Mesh {
public:
    void upload(const MeshData& d);
    void draw() const;
    void destroy();
    bool valid() const { return vao_ != 0; }
    int indexCount() const { return count_; }
    vec3 boundsMin, boundsMax;

private:
    GLuint vao_ = 0, vbo_ = 0, ibo_ = 0;
    int count_ = 0;
};

GLuint createTexture2D(int w, int h, const uint8_t* rgba, bool mips, bool repeat);
GLuint createTextureR8(int w, int h, const uint8_t* data, bool mips, bool repeat);

// Color + depth render target, optionally multisampled.
struct RenderTarget {
    GLuint fbo = 0, color = 0, depth = 0, msColor = 0, msFbo = 0;
    int w = 0, h = 0, samples = 0;
    GLenum format = GL_RGBA8;
    bool create(int width, int height, GLenum fmt, bool withDepth, int msaa);
    void destroy();
    void bindForDraw() const;
    void resolve() const;  // MSAA -> texture
};

}  // namespace ns
