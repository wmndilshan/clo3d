#pragma once
#include <cstdio>
#include <cstdlib>

// CLO3D_CHECK: like assert(), but NEVER compiled out regardless of NDEBUG.
// The project's only real build configuration (CMakePresets.json "mingw",
// RelWithDebInfo) defines NDEBUG, which silently strips plain assert() —
// verified 2026-09: a CPU/GPU parity test printed errors 1000x+ over its
// own documented tolerance and still reported PASS. Test checks must fail
// loudly (non-zero process exit) in every build type.
#define CLO3D_CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::fprintf(stderr, "CLO3D_CHECK FAILED: %s\n  at %s:%d\n", #cond, __FILE__, __LINE__); \
            std::fflush(stderr); \
            std::abort(); \
        } \
    } while (0)
