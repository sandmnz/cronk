// Mini marco de pruebas sin dependencias: TEST registra una función y CHECK cuenta fallos.
#pragma once

#include <exception>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace check {

struct Case {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failures() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline int run_all(const std::string& filter) {
    int ran = 0, failed_cases = 0;
    for (const auto& c : registry()) {
        if (!filter.empty() && c.name.find(filter) == std::string::npos) continue;
        ++ran;
        int before = failures();
        try {
            c.fn();
        } catch (const std::exception& e) {
            ++failures();
            std::cerr << "  excepción no esperada: " << e.what() << "\n";
        }
        bool ok = failures() == before;
        if (!ok) ++failed_cases;
        std::cout << (ok ? "[ ok ] " : "[FALLA] ") << c.name << "\n";
    }
    std::cout << "\n" << ran - failed_cases << " de " << ran << " pruebas pasaron.\n";
    return failed_cases == 0 ? 0 : 1;
}

}  // namespace check

#define CHECK_CONCAT2(a, b) a##b
#define CHECK_CONCAT(a, b) CHECK_CONCAT2(a, b)
#define TEST(name)                                                                       \
    static void CHECK_CONCAT(test_fn_, __LINE__)();                                      \
    static check::Registrar CHECK_CONCAT(test_reg_, __LINE__)(name, CHECK_CONCAT(test_fn_, __LINE__)); \
    static void CHECK_CONCAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            ++check::failures();                                                          \
            std::cerr << "  " << __FILE__ << ":" << __LINE__ << ": falla CHECK(" #cond ")\n"; \
        }                                                                                 \
    } while (0)

#define CHECK_THROWS(expr)                                                                \
    do {                                                                                  \
        bool threw_ = false;                                                              \
        try {                                                                             \
            (void)(expr);                                                                 \
        } catch (...) {                                                                   \
            threw_ = true;                                                                \
        }                                                                                 \
        if (!threw_) {                                                                    \
            ++check::failures();                                                          \
            std::cerr << "  " << __FILE__ << ":" << __LINE__ << ": no lanzó: " #expr "\n"; \
        }                                                                                 \
    } while (0)
