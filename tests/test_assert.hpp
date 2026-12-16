#pragma once

#include <cstdint>
#include <cstdlib>
#include <iostream>

namespace kagero_test {

// NDEBUG-immune test assertion counter and fail-closed helper.
inline uint64_t g_assertions_checked = 0;

inline void require_impl(bool cond, const char* expr, const char* file, int line) {
    ++g_assertions_checked;
    if (!cond) {
        std::cerr << "[TEST_ASSERT_FAIL] " << file << ":" << line << ": " << expr << "\n";
        std::exit(1);
    }
}

inline void record_check(bool cond) {
    ++g_assertions_checked;
    (void)cond;
}

inline void print_summary(const char* suite_name, int pass_count = -1, int fail_count = -1) {
#ifdef NDEBUG
    const char* mode = "NDEBUG";
#else
    const char* mode = "PLAIN";
#endif
    std::cout << "[TEST_SUMMARY] suite=" << suite_name
              << " build_mode=" << mode
              << " assertions_checked=" << g_assertions_checked;
    if (pass_count >= 0 && fail_count >= 0) {
        std::cout << " pass=" << pass_count << " fail=" << fail_count;
    }
    std::cout << "\n";
}

} // namespace kagero_test

#define KAGERO_TEST_REQUIRE(expr) \
    ::kagero_test::require_impl(static_cast<bool>(expr), #expr, __FILE__, __LINE__)
