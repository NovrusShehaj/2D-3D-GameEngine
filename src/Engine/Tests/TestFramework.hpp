// TestFramework.hpp
// TEST-001: minimal deterministic test runner support. Failures set the
// process exit code regardless of NDEBUG; no third-party dependency.
#pragma once

#include <string>
#include <vector>

namespace EngineTest {

struct TestCase {
    const char *suite;
    const char *name;
    void (*fn)();
};

// Global registry; populated by REGISTER_TEST at static-init time.
std::vector<TestCase> &Registry();

// Failure bookkeeping (called by macros; counts + last failure message).
void ReportFailure(const char *file, int line, const std::string &message);
std::size_t FailureCount();

struct Registration {
    Registration(const char *suite, const char *name, void (*fn)()) {
        Registry().push_back(TestCase{suite, name, fn});
    }
};
} // namespace EngineTest

#define ENGINE_TEST(suite, name)                                                                   \
    static void engine_test_##suite##_##name();                                                    \
    static ::EngineTest::Registration engine_reg_##suite##_##name(#suite, #name,                   \
                                                                  &engine_test_##suite##_##name);  \
    static void engine_test_##suite##_##name()

// Soft failure: record and continue the test body.
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            ::EngineTest::ReportFailure(__FILE__, __LINE__, "CHECK failed: " #cond);               \
        }                                                                                          \
    } while (false)

// Hard failure: record and abort the test body (test functions return void).
#define REQUIRE(cond)                                                                              \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            ::EngineTest::ReportFailure(__FILE__, __LINE__, "REQUIRE failed: " #cond);             \
            return;                                                                                \
        }                                                                                          \
    } while (false)

// REQUIRE that the expression throws exactly the given exception type.
#define REQUIRE_THROWS_AS(expr, ExType)                                                            \
    do {                                                                                           \
        bool engine_thrown = false;                                                                \
        try {                                                                                      \
            (void)(expr);                                                                          \
        } catch (const ExType &) {                                                                 \
            engine_thrown = true;                                                                  \
        } catch (...) {                                                                            \
        }                                                                                          \
        if (!engine_thrown) {                                                                      \
            ::EngineTest::ReportFailure(__FILE__, __LINE__,                                        \
                                        "expected " #expr " to throw " #ExType);                   \
            return;                                                                                \
        }                                                                                          \
    } while (false)

// Soft no-throw check.
#define CHECK_NOTHROW(expr)                                                                        \
    do {                                                                                           \
        try {                                                                                      \
            (void)(expr);                                                                          \
        } catch (const std::exception &engine_e) {                                                 \
            ::EngineTest::ReportFailure(__FILE__, __LINE__,                                        \
                                        std::string("unexpected exception: ") + engine_e.what());  \
        } catch (...) {                                                                            \
            ::EngineTest::ReportFailure(__FILE__, __LINE__, "unexpected non-standard exception");  \
        }                                                                                          \
    } while (false)
