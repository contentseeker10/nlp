/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

class PyManager final {
public:
    struct Config final {
        std::filesystem::path scripts_dir{};
        std::filesystem::path venv_site_packages{};
    };

    PyManager();
    explicit PyManager(Config config);
    ~PyManager();

    PyManager(const PyManager&)            = delete;
    PyManager& operator=(const PyManager&) = delete;
    PyManager(PyManager&&)                 = delete;
    PyManager& operator=(PyManager&&)      = delete;

    [[nodiscard]] std::expected<void, std::string>
    exec(std::string_view code);

    [[nodiscard]] std::expected<void, std::string>
    add_search_path(const std::filesystem::path& path);

    [[nodiscard]] std::expected<std::string, std::string>
    call_str(std::string_view module_name, std::string_view func_name, std::string_view arg);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
