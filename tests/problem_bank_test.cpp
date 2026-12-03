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

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>

namespace
{
    PyManager& shared_py_manager() {
        const auto root = find_project_root();
        static PyManager instance(PyManager::Config{
            .scripts_dir = root / "python",
            .venv_site_packages = root / ".venv" / "Lib" / "site-packages"
        });
        return instance;
    }
}

TEST(ProblemBankTest, ExcelRoundtripSaveAndLoad) {
    const auto tmp_path = std::filesystem::temp_directory_path() / "nlp_unit_test_bank.xlsx";
    std::filesystem::remove(tmp_path);

    const auto defaults = ProblemBank::default_rhombus_problems();
    ASSERT_GE(defaults.size(), 10u);

    const auto saved = ProblemBank::save_xlsx(tmp_path, defaults);
    ASSERT_TRUE(saved.has_value()) << saved.error();

    const auto loaded = ProblemBank::load_xlsx(tmp_path);
    std::filesystem::remove(tmp_path);

    ASSERT_TRUE(loaded.has_value()) << loaded.error();
    ASSERT_EQ(loaded->size(), defaults.size());
    for (std::size_t i = 0; i < defaults.size(); ++i) {
        EXPECT_EQ((*loaded)[i].id, defaults[i].id);
        EXPECT_EQ((*loaded)[i].text, defaults[i].text);
        EXPECT_DOUBLE_EQ((*loaded)[i].expected_value, defaults[i].expected_value);
        EXPECT_EQ((*loaded)[i].expected_unit, defaults[i].expected_unit);
    }
}

TEST(ProblemBankTest, EndToEndDefaultRhombusBank) {
    PyUdpipeClient udpipe(shared_py_manager());

    const Preprocessor preprocessor;
    const Analyzer analyzer(udpipe);
    const Extractor extractor;
    const Solver solver;

    for (const auto& rec : ProblemBank::default_rhombus_problems()) {
        const std::string prepared = preprocessor.prepare(rec.text);
        const auto analysis = analyzer.analyze(prepared);
        ASSERT_TRUE(analysis.has_value()) << "Problem #" << rec.id << ": " << analysis.error();

        const auto problem = extractor.extract(*analysis);
        ASSERT_TRUE(problem.has_value()) << "Problem #" << rec.id << ": " << problem.error();

        const auto solution = solver.solve(*problem, analysis->target);
        ASSERT_TRUE(solution.has_value()) << "Problem #" << rec.id << ": " << solution.error();

        const double tol = 1e-2 * std::max(1.0, std::abs(rec.expected_value));
        EXPECT_NEAR(solution->value, rec.expected_value, tol) << "Problem #" << rec.id;
        EXPECT_EQ(solution->unit, rec.expected_unit) << "Problem #" << rec.id;
    }
}

TEST(ProblemBankTest, SolvesDiverseTextbookFormulations) {
    struct Case final {
        const char* text;
        double expected;
        std::optional<double> expected_secondary;
        const char* unit;
    };

    const Case cases[] = {
        {
            "Знайдіть кути ромба, якщо його периметр дорівнює 24 см, а висота - 3 см.",
            30.0,
            150.0,
            "°"
        },
        {
            "Знайдіть периметр ромба ABCD, якщо кут A = 60 градусів, BD = 9 см.",
            36.0,
            std::nullopt,
            "см"
        },
        {
            "Знайдіть площу ромба зі стороною 10 см і висотою 6 см.",
            60.0,
            std::nullopt,
            "см²"
        },
        {
            "У ромбі ABCD кут B = 120 градусів, сторона AB = 8 см. Знайдіть діагональ AC.",
            8.0 * std::sqrt(3.0),
            std::nullopt,
            "см"
        },
        {
            "Знайдіть сторону ромба, діагоналі якого дорівнюють 12 см і 16 см.",
            10.0,
            std::nullopt,
            "см"
        },
        {
            "Кут між стороною і діагоналлю ромба дорівнює 35 градусів. Знайдіть кути ромба.",
            70.0,
            110.0,
            "°"
        },
        {
            "Периметр ромба дорівнює 40 см, а сума діагоналей - 28 см. Знайдіть площу ромба.",
            96.0,
            std::nullopt,
            "см²"
        },
        {
            "Висота ромба дорівнює 5 см, а гострий кут 30 градусів. Знайдіть периметр ромба.",
            40.0,
            std::nullopt,
            "см"
        },
        {
            "Кут D ромба ABCD у 8 разів більший за кут CAD. Знайдіть кут BAD.",
            36.0,
            std::nullopt,
            "°"
        },
        {
            "Кут D ромба ABCD у 8 разів більший за кут CAD. Знайдіть кут D.",
            144.0,
            std::nullopt,
            "°"
        },
        {
            "Кут CAD ромба ABCD у 8 разів менший за кут D. Знайдіть кут BAD.",
            36.0,
            std::nullopt,
            "°"
        },
        {
            "У прямокутнику ABCD відомо, що AD = 9 см, кут BDA = 30 градусів. На сторонах BC і AD позначено відповідні точки M і K так, що утворився ромб AMCK. Знайдіть сторону цього ромба.",
            6.0,
            std::nullopt,
            "см"
        },
        {
            "У прямокутнику ABCD відомо, що AD = 9 см, кут BDA = 30 градусів. На сторонах BC і AD позначено відповідні точки M і K так, що утворився ромб AMCK. Знайдіть периметр цього ромба.",
            24.0,
            std::nullopt,
            "см"
        }
    };

    PyUdpipeClient udpipe(shared_py_manager());

    const Preprocessor preprocessor;
    const Analyzer analyzer(udpipe);
    const Extractor extractor;
    const Solver solver;

    for (const auto& tc : cases) {
        const std::string prepared = preprocessor.prepare(tc.text);
        const auto analysis = analyzer.analyze(prepared);
        ASSERT_TRUE(analysis.has_value()) << tc.text << " -> " << analysis.error();

        const auto problem = extractor.extract(*analysis);
        ASSERT_TRUE(problem.has_value()) << tc.text << " -> " << problem.error();

        const auto solution = solver.solve(*problem, analysis->target);
        ASSERT_TRUE(solution.has_value()) << tc.text << " -> " << solution.error();

        EXPECT_NEAR(solution->value, tc.expected, 1e-2) << tc.text;
        EXPECT_EQ(solution->unit, tc.unit) << tc.text;
        if (tc.expected_secondary.has_value()) {
            ASSERT_TRUE(solution->secondary_value.has_value()) << tc.text;
            EXPECT_NEAR(*solution->secondary_value, *tc.expected_secondary, 1e-2) << tc.text;
        }
    }
}
