/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include <pybind11/embed.h>

#include <string_view>

namespace py = pybind11;

class PyManager final {
public:
    PyManager()  = default;
    ~PyManager() = default;

    PyManager(const PyManager&)            = delete;
    PyManager& operator=(const PyManager&) = delete;
    PyManager(PyManager&&)                 = delete;
    PyManager& operator=(PyManager&&)      = delete;

    void exec(std::string_view code) { py::exec(code); };
private:
    py::scoped_interpreter _intpr{};
};