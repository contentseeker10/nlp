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
    const auto root = find_project_root();
    PyManager py(PyManager::Config{
        .scripts_dir = root / "python",
        .venv_site_packages = root / ".venv" / "Lib" / "site-packages"
    });
    PyUdpipeClient udpipe(py);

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
