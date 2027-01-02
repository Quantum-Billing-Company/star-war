// Draws space: the sky, ships, enemies, shots and effects with a perspective
// camera, then bloom and tone mapping. The HUD is drawn afterwards with Ui.
#pragma once
#include <vector>
#include "../game/space.h"
#include "../gfx/gfx.h"
#include "meshes.h"

namespace ns {

enum class Quality : int { Auto = 0, High = 1, Low = 2 };

class Renderer {
public:
    bool init();
    void shutdown();
    void resize(int w, int h);
    void setQuality(Quality q);
    bool low() const { return low_; }
    bool softwareGpu() const { return software_; }
    // The device is hot or struggling: on Auto, switch to low graphics.
    void setStrained(bool on);
    int width() const { return w_; }
    int height() const { return h_; }
    float aspect() const { return float(w_) / float(h_); }

    void begin(float time);
    void setCamera(vec3 eye, vec3 target, float fovy, float roll = 0);
    void sky(int scene);  // 0 battle, 1 hangar
    void space(const Space& s, float time, const vec3* accents);
    void ship(ShipKind k, vec3 pos, quat rot, vec3 accent, float engine, float hurt, float scale = 1.0f, float fade = 1.0f);
    void hangar(int pads, const float* padX, const vec3* padCol);
    void finish(vec4 flash);
    // World point to screen pixels; z < 0 when behind the camera.
    vec3 project(vec3 world) const;

private:
    void glowQuad(vec3 c, vec3 ax, vec3 ay, vec3 col, float intensity, int kind, float extra = 0);
    void billboard(vec3 c, float size, vec3 col, float intensity, int kind, float extra = 0);
    void streak(vec3 a, vec3 b, float width, vec3 col, float intensity, int kind);
    void flatRing(vec3 c, vec3 normal, float radius, vec3 col, float intensity, float width);
    void flushGlow();
    void drawMesh(const Mesh& m, const mat4& model, vec3 accent, vec3 engine, float hurt, float flash, float fade = 1.0f);
    void setMeshUniforms(Program& p);
    void dust(float speed, float travel);

    int w_ = 1, h_ = 1;
    bool low_ = false, software_ = false, strained_ = false;
    Quality quality_ = Quality::Auto;
    float time_ = 0;
    mat4 view_, proj_, viewProj_;
    vec3 eye_, camRight_, camUp_, camFwd_;
    Program sky_, mesh_, glow_, shield_, bright_, blur_, composite_;
    Mesh ships_[kShipKinds], shard_, diver_, mine_, rocks_[4], carrier_, missile_, sphere_, floor_;
    vec3 engineAt_[kShipKinds][3];
    int engines_[kShipKinds] = {0, 0, 0};
    float engineR_[kShipKinds] = {0.2f, 0.2f, 0.2f};
    GLuint noiseTex_ = 0;
    GLuint fsVao_ = 0, fsVbo_ = 0, dynVao_ = 0, dynVbo_ = 0;
    RenderTarget scene_, bloomA_, bloomB_, bloomC_, bloomD_;
    std::vector<Vertex> glow_v_;
    bool hdr_ = false;
    int skyScene_ = 0;
};

}  // namespace ns
