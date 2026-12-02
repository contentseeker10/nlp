/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "pymanager.hpp"

#include <pybind11/embed.h>

#include <atomic>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace
{
    namespace py = pybind11;

    std::atomic<bool> g_interpreter_initialized{false};

    struct TransparentStringHash final {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(std::string_view sv) const noexcept {
            return std::hash<std::string_view>{}(sv);
        }

        [[nodiscard]] std::size_t operator()(const std::string& s) const noexcept {
            return std::hash<std::string_view>{}(s);
        }
    };

    [[nodiscard]] std::string path_to_utf8(const std::filesystem::path& path) {
        const auto u8 = path.u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }

    struct Utf8PreInit final {
        Utf8PreInit() {
            PyPreConfig preconfig;
            PyPreConfig_InitPythonConfig(&preconfig);
            preconfig.utf8_mode = 1;

            const PyStatus status = Py_PreInitialize(&preconfig);
            if (PyStatus_Exception(status) != 0) {
                throw std::runtime_error(
                    PyStatus_IsError(status) != 0 && status.err_msg != nullptr
                        ? status.err_msg
                        : "Py_PreInitialize failed");
            }
        }
    };

    template <typename Fn>
    auto invoke_python(Fn&& fn) -> decltype(fn()) {
        try {
            return std::forward<Fn>(fn)();
        } catch (const py::error_already_set& e) {
            return std::unexpected(std::string(e.what()));
        } catch (const std::exception& e) {
            return std::unexpected(std::string(e.what()));
        }
    }
} // namespace

struct PyManager::Impl final {
    // Destruction order matters: modules MUST be destroyed before scoped_interpreter calls Py_Finalize().
    Utf8PreInit pre_init{};
    py::scoped_interpreter guard{};
    std::unordered_map<std::string, py::module_, TransparentStringHash, std::equal_to<>> modules{};

    py::module_& get_or_import(std::string_view module_name) {
        if (auto it = modules.find(module_name); it != modules.end()) {
            return it->second;
        }
        std::string key(module_name);
        auto imported = py::module_::import(key.c_str());
        auto [it, _] = modules.emplace(std::move(key), std::move(imported));
        return it->second;
    }
};

PyManager::PyManager() : PyManager(Config{}) {}

PyManager::PyManager(Config config) {
    bool expected = false;
    if (!g_interpreter_initialized.compare_exchange_strong(expected, true)) {
        throw std::logic_error(
            "PyManager: embedded Python interpreter can only be initialized once per process");
    }

    try {
        _impl = std::make_unique<Impl>();
    } catch (...) {
        if (Py_IsInitialized() == 0) {
            g_interpreter_initialized.store(false);
        }
        throw;
    }

    if (!config.venv_site_packages.empty()) {
        if (auto res = add_search_path(config.venv_site_packages); !res) {
            throw std::runtime_error(res.error());
        }
    }
    if (!config.scripts_dir.empty()) {
        if (auto res = add_search_path(config.scripts_dir); !res) {
            throw std::runtime_error(res.error());
        }
    }
}

PyManager::~PyManager() = default;

std::expected<void, std::string> PyManager::exec(std::string_view code) {
    return invoke_python([code]() -> std::expected<void, std::string> {
        py::exec(py::str(code.data(), code.size()));
        return {};
    });
}

std::expected<void, std::string> PyManager::add_search_path(const std::filesystem::path& path) {
    if (path.empty()) {
        return std::unexpected(std::string("Python search path is empty"));
    }
    if (!std::filesystem::exists(path)) {
        return std::unexpected("Python search path does not exist: " + path_to_utf8(path));
    }

    const auto canonical = std::filesystem::weakly_canonical(path);
    const std::string utf8_path = path_to_utf8(canonical);

    return invoke_python([&utf8_path]() -> std::expected<void, std::string> {
        py::list sys_path = py::module_::import("sys").attr("path");
        py::str py_path(utf8_path);
        if (!sys_path.contains(py_path)) {
            sys_path.attr("insert")(0, py_path);
        }
        return {};
    });
}

std::expected<std::string, std::string> PyManager::call_str(
    std::string_view module_name,
    std::string_view func_name,
    std::string_view arg) {
    return invoke_python([this, module_name, func_name, arg]()
                             -> std::expected<std::string, std::string> {
        py::module_& mod = _impl->get_or_import(module_name);
        const std::string attr_name(func_name);
        py::object fn = mod.attr(attr_name.c_str());
        py::object result = fn(py::str(arg.data(), arg.size()));
        return result.cast<std::string>();
    });
}
