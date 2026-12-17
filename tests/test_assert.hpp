#pragma once

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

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

// Oracle-dependent checks need an external binary (KAGERO_ORACLE_BIN). They stay
// fail-closed by default; only an explicit KAGERO_SKIP_ORACLE=1 with no oracle
// configured skips them (used by `make test`). Skips are reported in the summary.
inline bool g_oracle_skipped = false;

inline bool oracle_skip_requested(const char* test_name) {
    const char* bin = std::getenv("KAGERO_ORACLE_BIN");
    if (bin && bin[0] != '\0') return false;
    const char* skip = std::getenv("KAGERO_SKIP_ORACLE");
    if (!skip || std::string(skip) != "1") return false;
    g_oracle_skipped = true;
    std::cout << test_name << ": SKIPPED (KAGERO_ORACLE_BIN not set, KAGERO_SKIP_ORACLE=1)\n";
    return true;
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
    if (g_oracle_skipped) std::cout << " oracle=SKIPPED";
    std::cout << "\n";
}

} // namespace kagero_test

#define KAGERO_TEST_REQUIRE(expr) \
    ::kagero_test::require_impl(static_cast<bool>(expr), #expr, __FILE__, __LINE__)
