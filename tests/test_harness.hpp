#pragma once

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace test {

using TestFunction = void (*)();

struct TestRecord {
    std::string name;
    TestFunction function;
};

std::vector<TestRecord>& registry();
void recordCheck();
void recordFailure(const char* file, int line, const std::string& expression,
                   const std::string& detail = {});

struct Registrar {
    Registrar(const char* name, TestFunction function) {
        registry().push_back(TestRecord{name, function});
    }
};

template <typename A, typename B>
void checkEqualImpl(const A& left, const B& right, const char* file, int line,
                    const std::string& expression) {
    recordCheck();
    if (!(left == right)) {
        recordFailure(file, line, expression, "values are not equal");
    }
}

}  // namespace test

#define TEST_CASE(name)                                                     \
    static void name();                                                     \
    static ::test::Registrar test_registrar_##name(#name, name);            \
    static void name()

#define CHECK(expression)                                                   \
    do {                                                                    \
        ::test::recordCheck();                                              \
        if (!(expression)) {                                                \
            ::test::recordFailure(__FILE__, __LINE__, #expression);         \
        }                                                                   \
    } while (false)

#define CHECK_EQ(left, right)                                               \
    ::test::checkEqualImpl((left), (right), __FILE__, __LINE__, #left " == " #right)

#define REQUIRE(expression)                                                 \
    do {                                                                    \
        ::test::recordCheck();                                              \
        if (!(expression)) {                                                \
            ::test::recordFailure(__FILE__, __LINE__, #expression);         \
            return;                                                         \
        }                                                                   \
    } while (false)

#define REQUIRE_EQ(left, right)                                             \
    do {                                                                    \
        ::test::recordCheck();                                              \
        if (!((left) == (right))) {                                         \
            ::test::recordFailure(__FILE__, __LINE__, #left " == " #right); \
            return;                                                         \
        }                                                                   \
    } while (false)
