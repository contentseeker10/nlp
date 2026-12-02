/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "utils.hpp"

#include <OpenXLSX/OpenXLSX.hpp>
#include <uni_algo/case.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <string_view>

namespace
{
    [[nodiscard]] std::string path_to_utf8(const std::filesystem::path& path) {
        const auto u8 = path.u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }

    [[nodiscard]] std::expected<double, std::string>
    read_numeric_cell(const OpenXLSX::XLCellValueProxy& cell) {
        switch (cell.type()) {
            case OpenXLSX::XLValueType::Integer:
                return static_cast<double>(cell.get<std::int64_t>());
            case OpenXLSX::XLValueType::Float:
                return cell.get<double>();
            case OpenXLSX::XLValueType::String: {
                std::string s = cell.get<std::string>();
                for (char& ch : s) {
                    if (ch == ',') ch = '.';
                }
                double val{};
                const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
                if (ec != std::errc{} || ptr != s.data() + s.size()) {
                    return std::unexpected("Invalid numeric cell string: '" + s + "'");
                }
                return val;
            }
            default:
                return std::unexpected(std::string("Expected numeric value in Excel cell"));
        }
    }

    [[nodiscard]] int read_int_cell(const OpenXLSX::XLCellValueProxy& cell, int fallback) {
        if (cell.type() == OpenXLSX::XLValueType::Integer) {
            return static_cast<int>(cell.get<std::int64_t>());
        }
        if (cell.type() == OpenXLSX::XLValueType::Float) {
            return static_cast<int>(std::llround(cell.get<double>()));
        }
        return fallback;
    }

    [[nodiscard]] std::string read_string_cell(const OpenXLSX::XLCellValueProxy& cell) {
        if (cell.type() == OpenXLSX::XLValueType::String) {
            return cell.get<std::string>();
        }
        if (cell.type() == OpenXLSX::XLValueType::Integer) {
            return std::to_string(cell.get<std::int64_t>());
        }
        if (cell.type() == OpenXLSX::XLValueType::Float) {
            return format_number(cell.get<double>());
        }
        return {};
    }
} // namespace

std::expected<std::vector<ProblemRecord>, std::string>
ProblemBank::load_xlsx(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return std::unexpected("Excel file does not exist: " + path_to_utf8(path));
    }

    try {
        OpenXLSX::XLDocument doc;
        doc.open(path_to_utf8(path));

        auto wb = doc.workbook();
        const auto names = wb.worksheetNames();
        if (names.empty()) {
            return std::unexpected(std::string("Excel workbook contains no worksheets"));
        }

        auto sheet = wb.worksheet(names.front());
        const auto rows = sheet.rowCount();

        std::vector<ProblemRecord> records;
        for (std::uint32_t r = 2; r <= rows; ++r) {
            const std::string text = read_string_cell(sheet.cell(r, 3).value());
            if (text.empty()) {
                continue;
            }

            auto expected_val = read_numeric_cell(sheet.cell(r, 4).value());
            if (!expected_val) {
                return std::unexpected(std::format(
                    "Row {}: {}", r, expected_val.error()));
            }

            records.push_back(ProblemRecord{
                .id = read_int_cell(sheet.cell(r, 1).value(), static_cast<int>(r - 1)),
                .topic = read_string_cell(sheet.cell(r, 2).value()),
                .text = text,
                .expected_value = *expected_val,
                .expected_unit = read_string_cell(sheet.cell(r, 5).value())
            });
        }

        doc.close();
        return records;
    } catch (const std::exception& e) {
        return std::unexpected(std::string("OpenXLSX load error: ") + e.what());
    }
}

std::expected<void, std::string>
ProblemBank::save_xlsx(const std::filesystem::path& path,
                       std::span<const ProblemRecord> records) {
    try {
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }

        OpenXLSX::XLDocument doc;
        doc.create(path_to_utf8(path));

        auto wb = doc.workbook();
        const auto names = wb.worksheetNames();
        auto sheet = wb.worksheet(names.front());
        sheet.setName("RhombusProblems");

        sheet.cell(1, 1).value() = "ID";
        sheet.cell(1, 2).value() = "Topic";
        sheet.cell(1, 3).value() = "ProblemText";
        sheet.cell(1, 4).value() = "ExpectedValue";
        sheet.cell(1, 5).value() = "Unit";

        for (std::size_t i = 0; i < records.size(); ++i) {
            const auto row = static_cast<std::uint32_t>(i + 2);
            const auto& rec = records[i];
            sheet.cell(row, 1).value() = rec.id;
            sheet.cell(row, 2).value() = rec.topic;
            sheet.cell(row, 3).value() = rec.text;
            sheet.cell(row, 4).value() = rec.expected_value;
            sheet.cell(row, 5).value() = rec.expected_unit;
        }

        doc.save();
        doc.close();
        return {};
    } catch (const std::exception& e) {
        return std::unexpected(std::string("OpenXLSX save error: ") + e.what());
    }
}

std::vector<ProblemRecord> ProblemBank::default_rhombus_problems() {
    return {
        {1,  "Периметр і сторона",
             "Периметр ромба дорівнює 36 см. Знайдіть сторону ромба.",
             9.0, "см"},
        {2,  "Площа за стороною і висотою",
             "Сторона ромба ABCD дорівнює 8,5 см, а його висота — 4 см. Знайдіть площу ромба.",
             34.0, "см²"},
        {3,  "Сторона за діагоналями",
             "Діагоналі ромба дорівнюють 12 см і 16 см. Знайдіть сторону ромба.",
             10.0, "см"},
        {4,  "Площа за діагоналями",
             "Діагоналі ромба дорівнюють 6 см і 8 см. Знайдіть площу ромба.",
             24.0, "см²"},
        {5,  "Діагональ за площею і діагоналлю",
             "Площа ромба дорівнює 48 см², а одна з діагоналей — 8 см. Чому дорівнює друга діагональ ромба?",
             12.0, "см"},
        {6,  "Діагональ за периметром і діагоналлю",
             "Периметр ромба дорівнює 52 см, а одна з його діагоналей — 10 см. Знайдіть другу діагональ ромба.",
             24.0, "см"},
        {7,  "Радіус вписаного кола за висотою",
             "Висота ромба дорівнює 14 см. Знайдіть радіус кола, вписаного в ромб.",
             7.0, "см"},
        {8,  "Площа за радіусом вписаного кола і стороною",
             "Радіус кола, вписаного в ромб, дорівнює 3,5 см, а сторона ромба — 10 см. Знайдіть площу ромба.",
             70.0, "см²"},
        {9,  "Висота за стороною і гострим кутом",
             "Сторона ромба дорівнює 12 см, а один із кутів — 30°. Знайдіть висоту ромба.",
             6.0, "см"},
        {10, "Площа за стороною і кутом",
             "Сторона ромба дорівнює 10 см, а гострий кут — 30°. Знайдіть площу ромба.",
             50.0, "см²"},
        {11, "Тупий кут за кутом між діагоналлю і стороною",
             "Діагональ ромба утворює зі стороною кут 25°. Знайдіть тупий кут ромба.",
             130.0, "°"},
        {12, "Гострий кут за різницею кутів",
             "Один із кутів ромба на 40° більший за інший. Знайдіть гострий кут ромба.",
             70.0, "°"},
        {13, "Гострий кут за відношенням кутів",
             "Один із кутів ромба вдвічі більший за інший. Знайдіть гострий кут ромба.",
             60.0, "°"},
        {14, "Діагональ за відношенням діагоналей і периметром",
             "Діагоналі ромба відносяться як 3 : 4, а його периметр дорівнює 100 см. Знайдіть більшу діагональ ромба.",
             40.0, "см"},
        {15, "Периметр за середньою лінією",
             "Середня лінія ромба дорівнює 9 см. Знайдіть периметр ромба.",
             36.0, "см"},
        {16, "Діаметр вписаного кола і конвертація одиниць",
             "Сторона ромба дорівнює 1 дм, а гострий кут — 30°. Знайдіть діаметр вписаного в ромб кола.",
             5.0, "см"}
    };
}

std::filesystem::path find_project_root() {
    auto cur = std::filesystem::current_path();
    while (!cur.empty()) {
        if (std::filesystem::exists(cur / "CMakeLists.txt")
            && std::filesystem::exists(cur / "python" / "udpipe_bridge.py")) {
            return cur;
        }
        if (cur == cur.parent_path()) {
            break;
        }
        cur = cur.parent_path();
    }
    return std::filesystem::current_path();
}

std::string format_number(double value) {
    if (std::abs(value - std::round(value)) < 1e-6) {
        return std::format("{:.0f}", std::round(value));
    }
    std::string formatted = std::format("{:.4f}", value);
    while (!formatted.empty() && formatted.back() == '0') {
        formatted.pop_back();
    }
    if (!formatted.empty() && formatted.back() == '.') {
        formatted.pop_back();
    }
    return formatted;
}

bool is_ascii_digits(std::string_view sv) noexcept {
    return !sv.empty() && std::ranges::all_of(sv, is_ascii_digit);
}

std::string to_lower_utf8(std::string_view sv) {
    return una::cases::to_lowercase_utf8(sv);
}

std::optional<double> parse_double(std::string_view sv) noexcept {
    double value{};
    const auto* begin = sv.data();
    const auto* end = sv.data() + sv.size();
    const auto [ptr, ec] = std::from_chars(begin, end, value);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return value;
}
