#pragma once
// Sharper vinyls. The game paints a whole car (colour, vinyl, stripes) into one 512x512 texture without smaller levels: a side
// of the car is some 260x60 pixels of it, blurred up close and flickering from afar. This redraws that finished texture four
// times as big (or twice) on the GPU, whatever the vinyl: the direction of the edges (structure tensor), the colour averaged along
// them so that steps become smooth curves, and then a firm transition across them. Soft fades stay soft.
// Done in strips, one per frame; until the last one the car wears the game's texture. Included by d3d9_gles.cpp.

namespace d3d9_gles { namespace vinyl {

constexpr int kSource = 512, kStrips = 16, kMargin = 8;
constexpr uint32_t kUnusedFrames = 600;        // a car not seen for this long gives its memory back

// What the game's car paint looks like: its only 512x512 textures with alpha and a single level that a car wears.
inline bool isPaint(const GLTextureObject& o, D3DFORMAT format) {
    return format == D3DFMT_A8R8G8B8 && o.width == kSource && o.height == kSource && o.d3dLevels == 1 && !o.renderTarget && !o.rgb565;
}
// Four times the size (21 MB) for the first cars, twice (5 MB) for the rest and for a picture of 480 lines, where more would not show.
inline int scaleFor(int bigOnes, int pictureLines) { return pictureLines > 480 && bigOnes < 4 ? 4 : 2; }

static const char* const kVertex = "#version 300 es\nlayout(location=0) in vec2 p; void main() { gl_Position = vec4(p, 0.0, 1.0); }\n";
static const char* const kHead = "#version 300 es\nprecision highp float; precision highp int; uniform highp sampler2D a, b; uniform vec4 u; out vec4 o;\n";
// Structure tensor of all four channels: xx - yy, 2 xy, xx + yy.
static const char* const kTensor =
    "vec4 q(int i, int j) { return texelFetch(a, (ivec2(gl_FragCoord.xy) + ivec2(i, j)) & 511, 0); }\n"
    "void main() {\n"
    "  vec4 A = q(-1,-1), B = q(0,-1), C = q(1,-1), D = q(-1,0), F = q(1,0), G = q(-1,1), H = q(0,1), I = q(1,1);\n"
    "  vec4 x = C + 2.0*F + I - A - 2.0*D - G, y = G + 2.0*H + I - A - 2.0*B - C;\n"
    "  float X = dot(x, x), Y = dot(y, y); o = vec4(X - Y, 2.0*dot(x, y), X + Y, 1.0);\n"
    "}\n";
static const char* const kBlur =   // u.xy: direction
    "void main() { vec3 s = vec3(0.0); float w = 0.0;\n"
    "  for (int i = -3; i <= 3; ++i) { float g = exp(-float(i*i) / 3.92); s += g * texelFetch(a, (ivec2(gl_FragCoord.xy) + i * ivec2(u.xy)) & 511, 0).xyz; w += g; }\n"
    "  o = vec4(s / w, 1.0); }\n";
// Along the edge. u: x scale, y first row of the strip.
static const char* const kAlong =
    "vec4 cubic(vec2 p) {\n"        // Catmull-Rom in five bilinear reads
    "  vec2 c = floor(p) + 0.5, f = p - floor(p);\n"
    "  c = floor(p - 0.5) + 0.5; f = p - c;\n"
    "  vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f)), w1 = 1.0 + f*f*(-2.5 + 1.5*f), w2 = f*(0.5 + f*(2.0 - 1.5*f)), w3 = f*f*(-0.5 + 0.5*f);\n"
    "  vec2 w12 = w1 + w2, t0 = (c - 1.0) / 512.0, t3 = (c + 2.0) / 512.0, t12 = (c + w2 / w12) / 512.0;\n"
    "  vec4 s = textureLod(a, t12, 0.0) * (w12.x*w12.y) + textureLod(a, vec2(t12.x, t0.y), 0.0) * (w12.x*w0.y) + textureLod(a, vec2(t0.x, t12.y), 0.0) * (w0.x*w12.y)\n"
    "         + textureLod(a, vec2(t3.x, t12.y), 0.0) * (w3.x*w12.y) + textureLod(a, vec2(t12.x, t3.y), 0.0) * (w12.x*w3.y);\n"
    "  return s / (w12.x*w12.y + w12.x*w0.y + w0.x*w12.y + w3.x*w12.y + w12.x*w3.y);\n"
    "}\n"
    "void main() {\n"
    "  vec2 p = vec2(gl_FragCoord.x, gl_FragCoord.y + u.y) / u.x;\n"
    "  vec3 t = textureLod(b, p / 512.0, 0.0).xyz;\n"
    "  if (t.z < 0.0005) { o = textureLod(a, p / 512.0, 0.0); return; }\n"
    "  float m = length(t.xy), len = 3.5 * clamp((m / t.z - 0.35) * 2.5, 0.0, 1.0);\n"
    "  if (len < 0.05) o = cubic(p);\n"
    "  else {\n"
    "    float an = 0.5 * atan(t.y, t.x); vec2 d = vec2(-sin(an), cos(an)); vec4 s = vec4(0.0); float w = 0.0;\n"
    "    for (int i = -4; i <= 4; ++i) { float k = float(i) * 0.25, g = exp(-2.0*k*k); s += g * cubic(p + d * (k * len)); w += g; }\n"
    "    o = s / w;\n"
    "  }\n"
    "  ivec2 n = ivec2(floor(p - 0.5)); vec4 lo = vec4(1.0), hi = vec4(0.0);\n"   // no colour that is not there
    "  for (int j = -1; j < 3; ++j) for (int i = -1; i < 3; ++i) {\n"
    "    if ((i == -1 || i == 2) && (j == -1 || j == 2)) continue;\n"
    "    vec4 c = texelFetch(a, (n + ivec2(i, j)) & 511, 0); lo = min(lo, c); hi = max(hi, c); }\n"
    "  o = clamp(o, lo, hi);\n"
    "}\n";
// Across the edge. u: x scale, y first row of the strip in a, zw 1 / size of a.
static const char* const kAcross =
    "void main() {\n"
    "  vec2 at = vec2(gl_FragCoord.x, gl_FragCoord.y - u.y); vec4 c = textureLod(a, at * u.zw, 0.0);\n"
    "  vec3 t = textureLod(b, gl_FragCoord.xy / (u.x * 512.0), 0.0).xyz; o = c;\n"
    "  if (t.z < 0.0005) return;\n"
    "  float an = 0.5 * atan(t.y, t.x); vec2 d = vec2(cos(an), sin(an)) * (1.1 * u.x / 3.0);\n"
    "  vec4 s[7]; vec4 lo = c, hi = c; float far = -1.0, most = -1.0;\n"
    "  for (int i = 0; i < 7; ++i) { s[i] = textureLod(a, (at + d * float(i - 3)) * u.zw, 0.0); vec4 e = s[i] - c; float q = dot(e, e); if (q > far) { far = q; lo = s[i]; } }\n"
    "  for (int i = 0; i < 7; ++i) { vec4 e = s[i] - lo; float q = dot(e, e); if (q > most) { most = q; hi = s[i]; } }\n"
    "  if (most < 0.0001) return;\n"
    "  vec4 axis = hi - lo; float x = dot(c - lo, axis) / most; vec4 off = c - lo - axis * x;\n"
    "  float y = clamp((x - 0.5) * 2.2 + 0.5, 0.0, 1.0); y = y*y*(3.0 - 2.0*y);\n"
    "  o = c + axis * ((y - x) * clamp(1.0 - 8.0 * dot(off, off) / most, 0.0, 1.0));\n"
    "}\n";

struct Pass { GLuint program = 0; GLint u = -1; };
struct Work {
    bool tried = false, ok = false, anisotropy = false;
    Pass tensor, blur, along, across;
    GLuint fbo = 0, edges[2] = {0, 0}, strip = 0;
    int stripScale = 0;
    std::vector<GLTextureObject*> queue, ready;
    GLTextureObject* job = nullptr;
    uint32_t uploads = 0;       // of the job's texture when it began
    int step = 0, scale = 4;
    GLuint out = 0;
};
inline Work& work() { static Work w; return w; }
inline int64_t bytes(int scale) { const int64_t side = kSource * scale; return side * side * 4 * 4 / 3; }

inline void release(GLTextureObject* o) {
    if (o->sharp) { glDeleteTextures(1, &o->sharp); g_texGLBytes -= bytes(o->sharpScale); }
    o->sharp = 0;
    auto& r = work().ready;
    r.erase(std::remove(r.begin(), r.end(), o), r.end());
}
inline void stopJob() {
    Work& w = work();
    if (w.out) glDeleteTextures(1, &w.out);
    w.out = 0; w.job = nullptr; w.step = 0;
}
// The texture is going away.
inline void forget(GLTextureObject* o) {
    Work& w = work();
    if (w.job == o) stopJob();
    w.queue.erase(std::remove(w.queue.begin(), w.queue.end(), o), w.queue.end());
    release(o);
}

inline GLuint makeTexture(int width, int height, GLenum internal, GLenum type) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, width, height, 0, GL_RGBA, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

inline bool prepare() {
    Work& w = work();
    if (w.tried) return w.ok;
    w.tried = true;
    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* all = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (!version || !std::strstr(version, "OpenGL ES 3") || !all || !std::strstr(all, "GL_EXT_color_buffer_half_float")) {
        std::printf("[NFSMW VINYL] this GPU cannot redraw the vinyls: the game's stay\n");
        return false;
    }
    w.anisotropy = std::strstr(all, "GL_EXT_texture_filter_anisotropic") != nullptr;
    GLuint vs = 0;
    if (!compileGLShader(GL_VERTEX_SHADER, kVertex, vs, "vinyl VS")) return false;
    const auto make = [&](const char* body, Pass& p) {
        GLuint fs = 0;
        if (!compileGLShader(GL_FRAGMENT_SHADER, std::string(kHead) + body, fs, "vinyl PS")) return false;
        p.program = glCreateProgram();
        glAttachShader(p.program, vs);
        glAttachShader(p.program, fs);
        glLinkProgram(p.program);
        GLint linked = 0;
        glGetProgramiv(p.program, GL_LINK_STATUS, &linked);
        if (!linked) return false;
        glUseProgram(p.program);
        p.u = glGetUniformLocation(p.program, "u");
        const GLint a = glGetUniformLocation(p.program, "a"), b = glGetUniformLocation(p.program, "b");
        if (a != -1) glUniform1i(a, 0);
        if (b != -1) glUniform1i(b, 1);
        return true;
    };
    if (!make(kTensor, w.tensor) || !make(kBlur, w.blur) || !make(kAlong, w.along) || !make(kAcross, w.across)) {
        std::printf("[NFSMW VINYL] shaders refused: the game's vinyls stay\n");
        return false;
    }
    glGenFramebuffers(1, &w.fbo);
    return w.ok = true;
}

inline void draw(const Pass& p, GLuint target, int y, int width, int height, GLuint a, GLuint b, float u0, float u1, float u2, float u3) {
    static const float corners[] = {-1, -1, 3, -1, -1, 3};
    glBindFramebuffer(GL_FRAMEBUFFER, work().fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    glViewport(0, y, width, height);
    glUseProgram(p.program);
    if (p.u != -1) glUniform4f(p.u, u0, u1, u2, u3);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, b);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, a);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, corners);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// Once per frame, between frames. True: GL state was touched.
inline bool step(uint32_t frame, int pictureLines) {
    Work& w = work();
    for (size_t i = 0; i < w.ready.size(); ++i) if (frame - w.ready[i]->sharpSeen > kUnusedFrames) { release(w.ready[i]); break; }
    if (!w.job) {
        if (w.queue.empty()) return false;
        w.job = w.queue.front();
        w.queue.erase(w.queue.begin());
        w.step = 0;
    }
    GLTextureObject* o = w.job;
    if (!prepare()) { w.job = nullptr; return true; }
    if (w.step && w.uploads != o->uploads) stopJob(), w.job = o;   // painted again meanwhile
    glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    for (GLuint i = 1; i < 16; ++i) glDisableVertexAttribArray(i);
    const GLuint source = o->name();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source);
    if (o->cache.minF != GL_LINEAR) { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); o->cache.minF = GL_LINEAR; }
    if (o->cache.magF != GL_LINEAR) { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); o->cache.magF = GL_LINEAR; }
    if (w.step == 0) {
        release(o);
        int big = 0;
        for (const GLTextureObject* r : w.ready) big += r->sharpScale == 4;
        w.scale = scaleFor(big, pictureLines);
        w.uploads = o->uploads;
        if (!w.edges[0]) for (GLuint& t : w.edges) t = makeTexture(kSource, kSource, 0x881A /* GL_RGBA16F */, 0x140B /* GL_HALF_FLOAT */);
        if (w.stripScale != w.scale) {
            if (w.strip) glDeleteTextures(1, &w.strip);
            w.strip = makeTexture(kSource * w.scale, kSource * w.scale / kStrips + 2 * kMargin, GL_RGBA, GL_UNSIGNED_BYTE);
            w.stripScale = w.scale;
        }
        w.out = makeTexture(kSource * w.scale, kSource * w.scale, GL_RGBA, GL_UNSIGNED_BYTE);
        draw(w.tensor, w.edges[0], 0, kSource, kSource, source, 0, 0, 0, 0, 0);
        draw(w.blur, w.edges[1], 0, kSource, kSource, w.edges[0], 0, 1, 0, 0, 0);
        draw(w.blur, w.edges[0], 0, kSource, kSource, w.edges[1], 0, 0, 1, 0, 0);
    } else if (w.step <= kStrips) {
        const int side = kSource * w.scale, rows = side / kStrips, first = (w.step - 1) * rows, tall = rows + 2 * kMargin;
        const float scale = static_cast<float>(w.scale), top = static_cast<float>(first - kMargin);
        draw(w.along, w.strip, 0, side, tall, source, w.edges[0], scale, top, 0, 0);
        draw(w.across, w.out, first, side, rows, w.strip, w.edges[0], scale, top, 1.0f / side, 1.0f / tall);
    } else {
        glBindTexture(GL_TEXTURE_2D, w.out);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        if (w.anisotropy) glTexParameteri(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, 8);   // roof and bonnet are seen at a slant
        o->sharp = w.out; o->sharpScale = w.scale; o->sharpOf = w.uploads; o->sharpSeen = frame;
        o->sharpWrapS = o->sharpWrapT = GL_CLAMP_TO_EDGE;
        g_texGLBytes += bytes(w.scale);
        w.ready.push_back(o);
        w.out = 0; w.job = nullptr;
        std::printf("[NFSMW VINYL] car paint redrawn at %dx%d (frame %u, %d in use)\n", kSource * w.scale, kSource * w.scale, frame, static_cast<int>(w.ready.size()));
    }
    glDisableVertexAttribArray(0);
    ++w.step;
    return true;
}

// The texture a car is about to wear: the redrawn one when it is ready, else 0 (and it is asked for).
inline GLuint wear(GLTextureObject* o, uint32_t frame) {
    Work& w = work();
    if (w.tried && !w.ok) return 0;
    if (o->sharp && o->sharpOf == o->uploads) { o->sharpSeen = frame; return o->sharp; }
    if (o->uploads && w.job != o && std::find(w.queue.begin(), w.queue.end(), o) == w.queue.end()) w.queue.push_back(o);
    return 0;
}

} }  // namespace d3d9_gles::vinyl
