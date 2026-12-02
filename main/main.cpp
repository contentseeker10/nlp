/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "core/pymanager.hpp"

#include "modules/preprocessor/preprocessor.hpp"

#include <Windows.h>

#include <cstdlib>
#include <print>
#include <string>

int main() {
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    std::println("Hello nlp from C++!");

    PyManager py;
    py.exec(R"(print("Hello nlp from Python!"))");

    

    return EXIT_SUCCESS;
}