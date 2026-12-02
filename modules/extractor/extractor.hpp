/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include "modules/analyzer/analyzer.hpp"
#include "modules/solver/solver.hpp"

#include <expected>
#include <string>

class Extractor final {
public:
    [[nodiscard]] std::expected<ExtractedProblem, std::string>
    extract(const AnalysisResult& analysis) const;
};
