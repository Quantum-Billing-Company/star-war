// 2D drawing for menus and the HUD: shapes, rounded panels and SDF text with
// Arabic shaping and right-to-left layout.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "../gfx/gfx.h"

namespace ns {

enum class Align { Left, Center, Right };

struct Glyph {
    float u0, v0, u1, v1;
    float xoff, yoff, w, h;  // in font pixels at the bake size
    float advance;
};

class Ui {
public:
    bool init(const std::vector<uint8_t>& ttf);
    void shutdown();
    void begin(int w, int h);
    void end();
    float unit() const { return unit_; }  // 1/720 of screen height
    int width() const { return w_; }
    int height() const { return h_; }

    void rect(float x, float y, float w, float h, vec4 c);
    void gradient(float x, float y, float w, float h, vec4 top, vec4 bottom);
    void hgradient(float x, float y, float w, float h, vec4 left, vec4 right);
    void panel(float x, float y, float w, float h, float radius, vec4 c);
    void circle(float cx, float cy, float r, vec4 c);
    void ring(float cx, float cy, float r, float thickness, vec4 c);
    void line(float x0, float y0, float x1, float y1, float width, vec4 c);
    void tri(vec2 a, vec2 b, vec2 c, vec4 col);
    // Text: size is the cap height scale in pixels. Returns the width.
    float text(const std::string& s, float x, float y, float size, vec4 c, Align a = Align::Left);
    float textShadow(const std::string& s, float x, float y, float size, vec4 c, Align a = Align::Left);
    float measure(const std::string& s, float size);
    // Wraps to maxWidth and draws lines; returns the total height.
    float paragraph(const std::string& s, float x, float y, float size, float maxWidth, vec4 c, Align a, float lineGap = 1.35f);

private:
    struct Shaped {
        std::vector<uint32_t> glyphs;  // visual order, left to right
    };
    const Shaped& shape(const std::string& s);
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, vec4 c, float mode,
              vec3 extra = vec3(0, 0, 0));
    void flush();

    Program prog_;
    GLuint vao_ = 0, vbo_ = 0, fontTex_ = 0;
    std::vector<Vertex> verts_;
    std::unordered_map<uint32_t, Glyph> glyphs_;
    std::unordered_map<std::string, Shaped> shapeCache_;
    float bakeSize_ = 40.0f, ascent_ = 30.0f;
    int w_ = 1, h_ = 1;
    float unit_ = 1;
};

// Converts logical UTF-8 to visual glyph order with Arabic contextual forms.
std::vector<uint32_t> shapeText(const std::string& utf8);

}  // namespace ns
