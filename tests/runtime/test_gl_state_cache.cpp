// The GL state cache (runtime/d3d9_gles/gl_state_cache.h) with the GL thread on: a draw that reads the caller's memory
// must take a copy of it. The GL functions here are stand-ins that keep the vertex state and read the vertices as the driver would.
#include "mini_test.h"
#include "gl_state_cache.h"
#include <atomic>
#include <cstring>
#include <vector>

namespace {
struct Attrib { bool on = false; GLint size = 0; GLsizei stride = 0; const void* ptr = nullptr; GLuint buffer = 0; };
Attrib g_attrib[16];
GLuint g_array = 0;
std::vector<float> g_read;   // first float of each vertex, attribute 0
}
#undef glEnableVertexAttribArray
#undef glDisableVertexAttribArray
#undef glVertexAttribPointer
#undef glBindBuffer
#undef glDrawArrays
extern "C" {
void glEnableVertexAttribArray(GLuint i) { g_attrib[i].on = true; }
void glDisableVertexAttribArray(GLuint i) { g_attrib[i].on = false; }
void glVertexAttribPointer(GLuint i, GLint size, GLenum, GLboolean, GLsizei stride, const void* p) { g_attrib[i] = Attrib{g_attrib[i].on, size, stride, p, g_array}; }
void glBindBuffer(GLenum target, GLuint b) { if (target == GL_ARRAY_BUFFER) g_array = b; }
void glDrawArrays(GLenum, GLint first, GLsizei count) {
    const Attrib& a = g_attrib[0];
    if (!a.on || a.buffer) return;
    for (GLsizei i = 0; i < count; ++i) { float v; std::memcpy(&v, static_cast<const uint8_t*>(a.ptr) + size_t(first + i) * a.stride, 4); g_read.push_back(v); }
}
}

struct Running {
    Running() { glsc::invalidate(); g_read.clear(); for (Attrib& a : g_attrib) a = Attrib{}; glq::start(1 << 16, [] { return true; }, [] {}); }
    ~Running() { glq::stop(); }
};

// Draws a triangle from `mem`, then overwrites `mem` before the GL thread gets to the draw, as the game does with its memory.
template <class Draw> static void drawThenReuse(std::vector<float>& mem, Draw draw) {
    std::atomic<bool> go{false};
    std::atomic<bool>* p = &go;
    glq::post([p] { while (!p->load()) std::this_thread::yield(); });
    glsc::BindBuffer(GL_ARRAY_BUFFER, 0);
    glsc::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, mem.data());
    draw();
    for (float& v : mem) v = -1.0f;
    go = true;
    glq::call([] {});
}
static bool readTheTriangle() { return g_read.size() == 3 && g_read[0] == 1.0f && g_read[1] == 4.0f && g_read[2] == 7.0f; }

MINI_TEST(GlStateCache, DrawFromCallerMemoryIsCopied) {
    Running r;
    std::vector<float> mem = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    glsc::EnableVertexAttribArray(0);
    drawThenReuse(mem, [] { glc::DrawArrays(GL_TRIANGLES, 0, 3); });
    EXPECT_TRUE(readTheTriangle());
}

// After each presented frame the cache is told to forget everything; the attribute is still on in the driver.
MINI_TEST(GlStateCache, DrawFromCallerMemoryIsCopiedAfterInvalidate) {
    Running r;
    std::vector<float> mem = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    glsc::EnableVertexAttribArray(0);
    glsc::invalidate();
    drawThenReuse(mem, [] { glc::DrawArrays(GL_TRIANGLES, 0, 3); });
    EXPECT_TRUE(readTheTriangle());
}

MINI_TEST_MAIN()
