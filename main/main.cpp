/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "core/pymanager.hpp"

#include <cstdlib>
#include <print>

int main() {
    std::println("Hello nlp from C++!");

    PyManager py;

    py.exec(R"(print("Hello nlp from Python!"))");

    return EXIT_SUCCESS;
}