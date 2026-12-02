/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "core/pymanager.hpp"

#include "modules/preprocessor/preprocessor.hpp"

#include <Windows.h>

#include <cstdio>
#include <cstdlib>
#include <print>
#include <string>

int main() {
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    std::println("Hello nlp from C++!");

    PyManager py;
    if (auto res = py.exec(R"(print("Hello nlp from Python!"))"); !res) {
        std::println(stderr, "Python error: {}", res.error());
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}