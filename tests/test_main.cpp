#include "test_harness.hpp"

#include <chrono>
#include <exception>
#include <iostream>

namespace test {
namespace {
int g_checks = 0;
int g_failures = 0;
std::vector<std::string> g_failureMessages;
}  // namespace

std::vector<TestRecord>& registry() {
    static std::vector<TestRecord> tests;
    return tests;
}

void recordCheck() { ++g_checks; }

void recordFailure(const char* file, int line, const std::string& expression,
                   const std::string& detail) {
    ++g_failures;
    std::ostringstream stream;
    stream << file << ":" << line << ": " << expression;
    if (!detail.empty()) {
        stream << " (" << detail << ")";
    }
    g_failureMessages.push_back(stream.str());
}
}  // namespace test

#ifdef MGRR_TEST_COMPILE_ONLY
int main() { return 0; }
#else
int main() {
    const auto& tests = test::registry();
    int passedTests = 0;
    int failedTests = 0;
    size_t selectedTests = 0;
#ifdef MGRR_TEST_FILTER
    const std::string filter = MGRR_TEST_FILTER;
#else
    const std::string filter;
#endif
    const auto start = std::chrono::steady_clock::now();
    for (const auto& test : tests) {
        if (!filter.empty() && test.name.find(filter) == std::string::npos) {
            continue;
        }
        ++selectedTests;
        const int failuresBefore = test::g_failures;
        const int checksBefore = test::g_checks;
        try {
            test.function();
        } catch (const std::exception& error) {
            test::recordFailure(__FILE__, __LINE__, test.name.c_str(),
                                std::string("uncaught exception: ") + error.what());
        } catch (...) {
            test::recordFailure(__FILE__, __LINE__, test.name.c_str(), "uncaught unknown exception");
        }
        const int newFailures = test::g_failures - failuresBefore;
        const int newChecks = test::g_checks - checksBefore;
        if (newFailures == 0) {
            ++passedTests;
            std::cout << "[PASS] " << test.name << " (" << newChecks << " checks)\n";
        } else {
            ++failedTests;
            std::cout << "[FAIL] " << test.name << " (" << newChecks << " checks, "
                      << newFailures << " failures)\n";
        }
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - start)
                             .count();
    if (!test::g_failureMessages.empty()) {
        std::cout << "\nFailure details:\n";
        for (const std::string& failure : test::g_failureMessages) {
            std::cout << "  " << failure << "\n";
        }
    }
    std::cout << "\nSummary: tests=" << tests.size() << " selected=" << selectedTests
              << " passed=" << passedTests << " failed=" << failedTests
              << " checks=" << test::g_checks
              << " check_failures=" << test::g_failures << " elapsed_ms=" << elapsed << "\n";
    return test::g_failures == 0 && failedTests == 0 ? 0 : 1;
}
#endif

