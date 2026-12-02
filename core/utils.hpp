/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct ProblemRecord final {
    int id{};
    std::string topic;
    std::string text;
    double expected_value{};
    std::string expected_unit;
};

class ProblemBank final {
public:
    [[nodiscard]] static std::expected<std::vector<ProblemRecord>, std::string>
    load_xlsx(const std::filesystem::path& path);

    [[nodiscard]] static std::expected<void, std::string>
    save_xlsx(const std::filesystem::path& path, std::span<const ProblemRecord> records);

    [[nodiscard]] static std::vector<ProblemRecord> default_rhombus_problems();
};

[[nodiscard]] std::filesystem::path find_project_root();
[[nodiscard]] std::string format_number(double value);

[[nodiscard]] constexpr bool is_ascii_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}
[[nodiscard]] bool is_ascii_digits(std::string_view sv) noexcept;
[[nodiscard]] std::string to_lower_utf8(std::string_view sv);
[[nodiscard]] std::optional<double> parse_double(std::string_view sv) noexcept;
