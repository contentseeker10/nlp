/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "core/pymanager.hpp"
#include "core/utils.hpp"
#include "modules/analyzer/analyzer.hpp"
#include "modules/extractor/extractor.hpp"
#include "modules/preprocessor/preprocessor.hpp"
#include "modules/solver/solver.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    [[nodiscard]] std::vector<std::string> get_utf8_args() {
        int argc_w = 0;
        std::unique_ptr<LPWSTR[], decltype(&LocalFree)> argv_w(
            CommandLineToArgvW(GetCommandLineW(), &argc_w),
            &LocalFree);

        std::vector<std::string> args;
        if (!argv_w || argc_w <= 0) {
            return args;
        }

        args.reserve(static_cast<std::size_t>(argc_w));
        for (int i = 0; i < argc_w; ++i) {
            const int len = WideCharToMultiByte(
                CP_UTF8, 0, argv_w[i], -1, nullptr, 0, nullptr, nullptr);
            if (len <= 1) {
                args.emplace_back();
                continue;
            }
            std::string utf8(static_cast<std::size_t>(len - 1), '\0');
            WideCharToMultiByte(
                CP_UTF8, 0, argv_w[i], -1, utf8.data(), len, nullptr, nullptr);
            args.push_back(std::move(utf8));
        }
        return args;
    }

    struct PipelineOutput final {
        std::string prepared;
        QueryTarget target;
        ExtractedProblem extracted;
        Solution solution;
    };

    template <UdpipeClient Client>
    [[nodiscard]] std::expected<PipelineOutput, std::string>
    run_pipeline(const Preprocessor& preprocessor,
                 const Analyzer<Client>& analyzer,
                 const Extractor& extractor,
                 const Solver& solver,
                 std::string_view raw_text) {
        std::string prepared = preprocessor.prepare(std::string(raw_text));

        auto analysis = analyzer.analyze(prepared);
        if (!analysis) {
            return std::unexpected("Analyzer: " + analysis.error());
        }

        auto extracted = extractor.extract(*analysis);
        if (!extracted) {
            return std::unexpected("Extractor: " + extracted.error());
        }

        auto solution = solver.solve(*extracted, analysis->target);
        if (!solution) {
            return std::unexpected("Solver: " + solution.error());
        }

        return PipelineOutput{
            .prepared = std::move(prepared),
            .target = analysis->target,
            .extracted = std::move(*extracted),
            .solution = std::move(*solution)
        };
    }

    template <UdpipeClient Client>
    [[nodiscard]] int run_bank(const std::filesystem::path& xlsx_path,
                               const Preprocessor& preprocessor,
                               const Analyzer<Client>& analyzer,
                               const Extractor& extractor,
                               const Solver& solver) {
        if (!std::filesystem::exists(xlsx_path)) {
            if (auto saved = ProblemBank::save_xlsx(xlsx_path, ProblemBank::default_rhombus_problems()); !saved) {
                std::println(stderr, "Failed to create problem bank: {}", saved.error());
                return EXIT_FAILURE;
            }
        }

        auto records = ProblemBank::load_xlsx(xlsx_path);
        if (!records) {
            std::println(stderr, "{}", records.error());
            return EXIT_FAILURE;
        }

        int passed = 0;
        for (const auto& rec : *records) {
            auto result = run_pipeline(preprocessor, analyzer, extractor, solver, rec.text);
            if (!result) {
                std::println("[FAIL] #{}: {}", rec.id, result.error());
                continue;
            }

            const double tol = 1e-2 * std::max(1.0, std::abs(rec.expected_value));
            const bool value_ok = std::abs(result->solution.value - rec.expected_value) <= tol;
            const bool unit_ok = result->solution.unit == rec.expected_unit;

            if (value_ok && unit_ok) {
                ++passed;
                std::println("[OK]   #{:<2} ({}) -> {} {}",
                             rec.id, rec.topic,
                             format_number(result->solution.value), result->solution.unit);
            } else {
                std::println("[FAIL] #{:<2} expected {} {}, got {} {}",
                             rec.id,
                             format_number(rec.expected_value), rec.expected_unit,
                             format_number(result->solution.value), result->solution.unit);
            }
        }

        std::println("\nSummary: {}/{} passed", passed, records->size());
        return passed == static_cast<int>(records->size()) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
}

int main() {
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    const std::vector<std::string> args = get_utf8_args();
    const std::filesystem::path root = find_project_root();
    const std::filesystem::path default_xlsx = root / "data" / "rhombus_problems.xlsx";

    if (args.size() >= 2 && args[1] == "--generate-bank") {
        const auto target_path = args.size() >= 3 ? std::filesystem::path(args[2]) : default_xlsx;
        if (auto res = ProblemBank::save_xlsx(target_path, ProblemBank::default_rhombus_problems()); !res) {
            std::println(stderr, "Error: {}", res.error());
            return EXIT_FAILURE;
        }
        std::println("Generated problem bank: {}", target_path.string());
        return EXIT_SUCCESS;
    }

    PyManager py(PyManager::Config{
        .scripts_dir = root / "python",
        .venv_site_packages = root / ".venv" / "Lib" / "site-packages"
    });
    PyUdpipeClient udpipe(py);

    Preprocessor preprocessor;
    Analyzer analyzer(udpipe);
    Extractor extractor;
    Solver solver;

    if (args.size() >= 3 && args[1] == "--solve") {
        const bool verbose = args.size() >= 4 && args[3] == "--verbose";
        auto result = run_pipeline(preprocessor, analyzer, extractor, solver, args[2]);
        if (!result) {
            std::println(stderr, "Error: {}", result.error());
            return EXIT_FAILURE;
        }

        if (result->solution.secondary_value.has_value()) {
            std::println("Answer: {} {} і {} {}",
                         format_number(result->solution.value),
                         result->solution.unit,
                         format_number(*result->solution.secondary_value),
                         result->solution.unit);
        } else {
            std::println("Answer: {} {}",
                         format_number(result->solution.value),
                         result->solution.unit);
        }
        if (verbose) {
            std::println("Prepared: {}", result->prepared);
            for (const auto& step : result->solution.steps) {
                std::println("  - {}", step);
            }
        }
        return EXIT_SUCCESS;
    }

    const auto bank_path = args.size() >= 2 ? std::filesystem::path(args[1]) : default_xlsx;
    return run_bank(bank_path, preprocessor, analyzer, extractor, solver);
}
