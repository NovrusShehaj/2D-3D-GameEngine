// TestMain.cpp
// TEST-001: deterministic headless runner. Usage:
//   EngineTests [--suite=NAME]... [--filter=SUBSTRING] [--list]
// Exit code 0 iff all selected tests passed and at least one test ran.
#include "CrtReports.hpp"
#include "TestFramework.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace EngineTest {
std::size_t s_FailureCount = 0;

std::vector<TestCase> &Registry() {
    static std::vector<TestCase> registry;
    return registry;
}

void ReportFailure(const char *file, int line, const std::string &message) {
    ++s_FailureCount;
    std::cerr << "  FAIL " << file << ":" << line << ": " << message << "\n";
}

std::size_t FailureCount() { return s_FailureCount; }
} // namespace EngineTest

int main(int argc, char **argv) {
    EngineTest::SendCrtReportsToStderr();
    std::vector<std::string> suites;
    std::string filter;
    bool listOnly = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.rfind("--suite=", 0) == 0) {
            suites.push_back(arg.substr(8));
        } else if (arg.rfind("--filter=", 0) == 0) {
            filter = arg.substr(9);
        } else if (arg == "--intentional-failure") {
            CHECK(false);
            return EngineTest::FailureCount() ? 1 : 0;
        } else if (arg == "--list") {
            listOnly = true;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n"
                      << "Usage: EngineTests [--suite=NAME]... [--filter=SUBSTRING] [--list]\n";
            return 2;
        }
    }

    // Deterministic order: suite name, then declaration order within suite.
    std::vector<EngineTest::TestCase> tests = EngineTest::Registry();
    std::stable_sort(tests.begin(), tests.end(),
                     [](const EngineTest::TestCase &a, const EngineTest::TestCase &b) {
                         return std::strcmp(a.suite, b.suite) < 0;
                     });

    std::vector<const EngineTest::TestCase *> selected;
    for (const auto &tc : tests) {
        if (!suites.empty() && std::find(suites.begin(), suites.end(), tc.suite) == suites.end()) {
            continue;
        }
        if (!filter.empty() && std::string(tc.name).find(filter) == std::string::npos) {
            continue;
        }
        selected.push_back(&tc);
    }

    if (listOnly) {
        for (const auto *tc : selected) {
            std::cout << tc->suite << "." << tc->name << "\n";
        }
        return 0;
    }

    if (selected.empty()) {
        // CI-001: zero discovered tests must fail, not silently pass.
        std::cerr << "No tests selected (suites:";
        for (const auto &s : suites)
            std::cerr << " " << s;
        std::cerr << ") — failing\n";
        return 3;
    }

    std::size_t passed = 0;
    std::size_t failed = 0;
    for (const auto *tc : selected) {
        const std::size_t before = EngineTest::FailureCount();
        std::cout << "[ RUN  ] " << tc->suite << "." << tc->name << "\n";
        try {
            tc->fn();
        } catch (const std::exception &e) {
            EngineTest::ReportFailure(tc->suite, 0,
                                      std::string("unhandled exception: ") + e.what());
        } catch (...) {
            EngineTest::ReportFailure(tc->suite, 0, "unhandled non-standard exception");
        }
        if (EngineTest::FailureCount() == before) {
            ++passed;
            std::cout << "[  OK  ] " << tc->suite << "." << tc->name << "\n";
        } else {
            ++failed;
        }
    }

    std::cout << "==== " << passed << " passed, " << failed << " failed ====";
    std::cout << " (" << selected.size() << " total)\n";
    return failed == 0 ? 0 : 1;
}
