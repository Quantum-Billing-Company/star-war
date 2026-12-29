#include "gfx.h"
#include <cstdarg>
#include <cstdio>

#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace ns {

void logInfo(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
#ifdef __ANDROID__
    __android_log_vprint(ANDROID_LOG_INFO, "wing", fmt, ap);
#else
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
#endif
    va_end(ap);
}

static GLuint compile(GLenum type, const std::string& source, const char* name) {
    std::string src = source;
#if defined(NS_DESKTOP_GL)
    // The shaders are written for OpenGL ES 3.0; GLSL 3.30 accepts the same code.
    size_t v = src.find("#version 300 es");
    if (v != std::string::npos) src.replace(v, 15, "#version 330 core");
#endif
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        logInfo("shader %s (%s) failed: %s", name, type == GL_VERTEX_SHADER ? "vs" : "fs", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool Program::build(const char* name, const std::string& vs, const std::string& fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs, name);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs, name);
    if (!v || !f) return false;
    id_ = glCreateProgram();
    glAttachShader(id_, v);
    glAttachShader(id_, f);
    glBindAttribLocation(id_, 0, "aPos");
    glBindAttribLocation(id_, 1, "aNrm");
    glBindAttribLocation(id_, 2, "aCol");
    glBindAttribLocation(id_, 3, "aUV");
    glLinkProgram(id_);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(id_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(id_, sizeof(log), nullptr, log);
        logInfo("program %s link failed: %s", name, log);
        return false;
    }
    locs_.clear();
    return true;
}

GLint Program::loc(const char* name) {
    auto it = locs_.find(name);
    if (it != locs_.end()) return it->second;
    GLint l = glGetUniformLocation(id_, name);
    locs_[name] = l;
    return l;
}

void Program::destroy() {
    if (id_) glDeleteProgram(id_);
    id_ = 0;
    locs_.clear();
}

void MeshData::computeNormals() {
    for (auto& v : verts) v.nrm = vec3(0, 0, 0);
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        Vertex &a = verts[idx[i]], &b = verts[idx[i + 1]], &c = verts[idx[i + 2]];
        vec3 n = cross(b.pos - a.pos, c.pos - a.pos);
        a.nrm += n; b.nrm += n; c.nrm += n;
    }
    for (auto& v : verts) v.nrm = normalize(v.nrm);
}

void MeshData::append(const MeshData& o, const mat4& xf) {
    uint32_t base = uint32_t(verts.size());
    mat4 nm = xf;  // assumes uniform scale
    nm.at(0, 3) = nm.at(1, 3) = nm.at(2, 3) = 0;
    for (auto v : o.verts) {
        v.pos = xf.transformPoint(v.pos);
        v.nrm = normalize(nm.transformPoint(v.nrm));
        verts.push_back(v);
    }
    for (auto i : o.idx) idx.push_back(base + i);
}

void Mesh::upload(const MeshData& d) {
    destroy();
    if (d.verts.empty()) return;
    boundsMin = boundsMax = d.verts[0].pos;
    for (auto& v : d.verts) { boundsMin = vmin(boundsMin, v.pos); boundsMax = vmax(boundsMax, v.pos); }
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, d.verts.size() * sizeof(Vertex), d.verts.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, d.idx.size() * 4, d.idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, nrm));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)offsetof(Vertex, col));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glBindVertexArray(0);
    count_ = int(d.idx.size());
}

void Mesh::draw() const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr);
}

void Mesh::destroy() {
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ibo_) glDeleteBuffers(1, &ibo_);
    vao_ = vbo_ = ibo_ = 0;
    count_ = 0;
}

static void texParams(bool mips, bool repeat) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
}

GLuint createTexture2D(int w, int h, const uint8_t* rgba, bool mips, bool repeat) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (mips) glGenerateMipmap(GL_TEXTURE_2D);
    texParams(mips, repeat);
    return t;
}

GLuint createTextureR8(int w, int h, const uint8_t* data, bool mips, bool repeat) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, data);
    if (mips) glGenerateMipmap(GL_TEXTURE_2D);
    texParams(mips, repeat);
    return t;
}

bool RenderTarget::create(int width, int height, GLenum fmt, bool withDepth, int msaa) {
    destroy();
    w = width; h = height; format = fmt; samples = msaa;
    GLenum type = fmt == GL_RGBA16F ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE;
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, GL_RGBA, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (msaa > 1) {
        glGenFramebuffers(1, &msFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
        glGenRenderbuffers(1, &msColor);
        glBindRenderbuffer(GL_RENDERBUFFER, msColor);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaa, fmt, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor);
    }
    if (withDepth) {
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        if (msaa > 1)
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaa, GL_DEPTH_COMPONENT24, w, h);
        else
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    }
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (msaa > 1) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) destroy();
    return ok;
}

void RenderTarget::destroy() {
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (msFbo) glDeleteFramebuffers(1, &msFbo);
    if (color) glDeleteTextures(1, &color);
    if (depth) glDeleteRenderbuffers(1, &depth);
    if (msColor) glDeleteRenderbuffers(1, &msColor);
    fbo = msFbo = color = depth = msColor = 0;
}

void RenderTarget::bindForDraw() const {
    glBindFramebuffer(GL_FRAMEBUFFER, samples > 1 ? msFbo : fbo);
    glViewport(0, 0, w, h);
}

void RenderTarget::resolve() const {
    if (samples <= 1) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

}  // namespace ns
