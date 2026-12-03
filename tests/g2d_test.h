// Minimal named-test harness for the d3graphics2d tests (no dependencies).
//   G2D_TEST(name) { G2D_CHECK(cond); G2D_NEAR(a, b, eps); }
// Run all: ./test_g2d     Run some: ./test_g2d name_substring
#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <vector>

namespace g2dtest {
struct Case {
    const char* name;
    void (*fn)();
};
inline std::vector<Case>& cases() {
    static std::vector<Case> c;
    return c;
}
inline int& failures() {
    static int f = 0;
    return f;
}
struct Reg {
    Reg(const char* n, void (*f)()) { cases().push_back({n, f}); }
};
inline int run_all(int argc, char** argv) {
    int ran = 0, failed = 0;
    for (auto& c : cases()) {
        bool want = argc < 2;
        for (int i = 1; i < argc; ++i) want |= std::strstr(c.name, argv[i]) != nullptr;
        if (!want) continue;
        int before = failures();
        c.fn();
        ++ran;
        bool ok = failures() == before;
        if (!ok) ++failed;
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", c.name);
        std::fflush(stdout);
    }
    std::printf("%d tests, %d failed\n", ran, failed);
    return failed ? 1 : 0;
}
}  // namespace g2dtest

#define G2D_TEST(name)                                       \
    static void name();                                      \
    static g2dtest::Reg reg_##name(#name, &name);            \
    static void name()
#define G2D_CHECK(cond)                                                                  \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::printf("  check failed: %s  (%s:%d)\n", #cond, __FILE__, __LINE__);     \
            ++g2dtest::failures();                                                       \
        }                                                                                \
    } while (0)
#define G2D_NEAR(a, b, eps)                                                                                      \
    do {                                                                                                         \
        double va_ = double(a), vb_ = double(b);                                                                 \
        if (!(std::fabs(va_ - vb_) <= double(eps))) {                                                            \
            std::printf("  near failed: %s = %.9g vs %s = %.9g (eps %g)  (%s:%d)\n", #a, va_, #b, vb_, double(eps), \
                        __FILE__, __LINE__);                                                                     \
            ++g2dtest::failures();                                                                               \
        }                                                                                                        \
    } while (0)
