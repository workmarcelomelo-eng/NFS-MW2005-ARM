// Minimal test harness (no external dependency): TEST / EXPECT_* / ASSERT_* and a runner.
// Used by tests/runtime/*.cpp so the host unit tests build without GoogleTest.
#pragma once

#include <cstdio>
#include <vector>

namespace mini_test {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline int run_all() {
    int failed_tests = 0;
    for (const Case& c : registry()) {
        const int before = failures();
        c.fn();
        const bool ok = failures() == before;
        if (!ok) ++failed_tests;
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", c.name);
    }
    std::printf("%zu tests, %d failed\n", registry().size(), failed_tests);
    return failed_tests == 0 ? 0 : 1;
}

}  // namespace mini_test

#define MINI_TEST(suite, name)                                                          \
    static void suite##_##name##_body();                                                \
    static ::mini_test::Registrar suite##_##name##_registrar(#suite "." #name,          \
                                                             &suite##_##name##_body);   \
    static void suite##_##name##_body()

#define MINI_FAIL(what)                                                                 \
    do {                                                                                \
        std::fprintf(stderr, "  %s:%d: %s\n", __FILE__, __LINE__, what);                \
        ++::mini_test::failures();                                                      \
    } while (0)

#define EXPECT_TRUE(cond)  do { if (!(cond)) MINI_FAIL("EXPECT_TRUE(" #cond ")"); } while (0)
#define EXPECT_FALSE(cond) do { if (cond) MINI_FAIL("EXPECT_FALSE(" #cond ")"); } while (0)
#define EXPECT_EQ(a, b)    do { if (!((a) == (b))) MINI_FAIL("EXPECT_EQ(" #a ", " #b ")"); } while (0)
#define ASSERT_TRUE(cond)  do { if (!(cond)) { MINI_FAIL("ASSERT_TRUE(" #cond ")"); return; } } while (0)

#define MINI_TEST_MAIN() int main() { return ::mini_test::run_all(); }
