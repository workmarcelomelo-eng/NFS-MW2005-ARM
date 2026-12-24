// Draws the enlargement shader (runtime/d3d9_gles/fsr1_glsl.h) off screen and compares it with the plain filter.
// Not in ctest: needs an EGL with OpenGL ES 3 (Mesa's software one is enough).
//   g++ -std=c++17 -Iruntime/d3d9_gles tests/fsr1_check.cpp -lEGL -lGLESv2 -o /tmp/fsr1 && EGL_PLATFORM=surfaceless /tmp/fsr1 [picture.ppm]
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "fsr1_glsl.h"
using Image = std::vector<unsigned char>;   // RGBA
static GLuint program(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    for (auto [type, src] : {std::pair<GLenum, const char*>{GL_VERTEX_SHADER, vs}, {GL_FRAGMENT_SHADER, fs}}) {
        GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
        GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        char log[4096] = ""; glGetShaderInfoLog(s, sizeof log, nullptr, log);
        if (!ok) { std::printf("compile: %s\n", log); std::exit(1); }
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, 0, "a_pos"); glBindAttribLocation(p, 1, "a_uv"); glLinkProgram(p);
    GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { std::printf("link failed\n"); std::exit(1); }
    return p;
}
static Image draw(GLuint prog, const Image& in, int iw, int ih, int ow, int oh) {
    GLuint t[2], fb; glGenTextures(2, t); glGenFramebuffers(1, &fb);
    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, t[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, i ? ow : iw, i ? oh : ih, 0, GL_RGBA, GL_UNSIGNED_BYTE, i ? nullptr : in.data());
        for (GLenum f : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, f, GL_LINEAR);
        for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, w, GL_CLAMP_TO_EDGE);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[1], 0);
    glViewport(0, 0, ow, oh); glUseProgram(prog); glBindTexture(GL_TEXTURE_2D, t[0]);
    glUniform1i(glGetUniformLocation(prog, "u_tex"), 0); glUniform2f(glGetUniformLocation(prog, "u_size"), iw, ih);
    const float q[] = {-1, -1, 0, 0, 1, -1, 1, 0, -1, 1, 0, 1, 1, 1, 1, 1};
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, q); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, q + 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    Image out(size_t(ow) * oh * 4); glReadPixels(0, 0, ow, oh, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    glDeleteTextures(2, t); glDeleteFramebuffers(1, &fb);
    return out;
}
static double error(const Image& a, const Image& b) {
    double s = 0; for (size_t i = 0; i < a.size(); ++i) if (i % 4 != 3) s += (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt(s / (a.size() * 3 / 4));
}
static void save(const char* path, const Image& p, int w, int h) {
    FILE* f = std::fopen(path, "wb"); std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (size_t i = 0; i < p.size(); i += 4) std::fwrite(&p[i], 1, 3, f); std::fclose(f);
}
int main(int argc, char** argv) {
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d, nullptr, nullptr); eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig c; EGLint n = 0; eglChooseConfig(d, ca, &c, 1, &n);
    EGLContext x = eglCreateContext(d, n ? c : nullptr, EGL_NO_CONTEXT, xa);
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x)) { std::printf("no EGL\n"); return 1; }
    const GLuint fsr = program(fsr1VertexSource(), fsr1FragmentSource());
    const GLuint plain = program(fsr1VertexSource(), "#version 300 es\nprecision mediump float; uniform sampler2D u_tex; uniform highp vec2 u_size; in highp vec2 v_uv; out vec4 c;"
                                                     "void main(){ c = vec4(texture(u_tex, v_uv).rgb, 1.0) + 0.0 * u_size.x; }");
    int w = 1280, h = 720; Image full(size_t(w) * h * 4, 255);
    if (argc > 1) {
        FILE* f = std::fopen(argv[1], "rb"); int m; if (!f || std::fscanf(f, "P6 %d %d %d", &w, &h, &m) != 3) return 1; std::fgetc(f);
        full.assign(size_t(w) * h * 4, 255); for (size_t i = 0; i < full.size(); i += 4) if (std::fread(&full[i], 1, 3, f) != 3) return 1;
        std::fclose(f);
    } else for (int y = 0; y < h; ++y) for (int xx = 0; xx < w; ++xx) {   // slanted edges and circles, smoothed over 16 samples
        int on = 0; for (int s = 0; s < 16; ++s) { double px = xx + (s % 4) / 4.0, py = y + (s / 4) / 4.0;
            on += (int(std::floor((px * 0.9 + py * 0.35) / 24)) & 1) ^ (std::hypot(px - 640, py - 360) < 220); }
        for (int k = 0; k < 3; ++k) full[(size_t(y) * w + xx) * 4 + k] = 20 + on * 13;
    }
    int bad = 0; auto check = [&](bool ok, const char* what) { std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; };
    const int sw = w * 3 / 4, sh = h * 3 / 4; const Image small = draw(plain, full, w, h, sw, sh);
    const Image a = draw(plain, small, sw, sh, w, h), b = draw(fsr, small, sw, sh, w, h);
    std::printf("error against the full picture: plain %.2f, FSR %.2f\n", error(a, full), error(b, full));
    check(error(b, full) < error(a, full), "closer to the full picture than the plain filter");
    const Image flat(640 * 360 * 4, 90); const Image f2 = draw(fsr, flat, 640, 360, 1280, 720); int off = 0;
    for (size_t i = 0; i < f2.size(); ++i) if (i % 4 != 3 && std::abs(f2[i] - 90) > 1) ++off;
    check(off == 0, "a flat colour stays the same");
    int lo = 255, hi = 0, l2 = 255, h2 = 0; for (size_t i = 0; i < small.size(); i += 4) { lo = std::min<int>(lo, small[i]); hi = std::max<int>(hi, small[i]); }
    for (size_t i = 0; i < b.size(); i += 4) { l2 = std::min<int>(l2, b[i]); h2 = std::max<int>(h2, b[i]); }
    check(l2 >= lo - 1 && h2 <= hi + 1, "no halo: nothing darker or brighter than the picture");
    save("/tmp/fsr_plain.ppm", a, w, h); save("/tmp/fsr_fsr.ppm", b, w, h); save("/tmp/fsr_full.ppm", full, w, h);
    return bad != 0;
}
