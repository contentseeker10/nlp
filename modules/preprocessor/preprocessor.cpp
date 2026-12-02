/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "preprocessor.hpp"

#include <uni_algo/case.h>
#include <uni_algo/norm.h>

std::string Preprocessor::prepare(std::string input) const {
    ProcessedTextBuilder builder{std::move(input)};
    builder.normalize_unicode()
           .clear_whitespaces()
           .fix_commas()
           .separate_tokens()
           .normalize_units()
           .normalize_labels();
    return std::move(builder).get_result();
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::normalize_unicode() {
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::clear_whitespaces() {
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::fix_commas() {
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::separate_tokens() {
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::normalize_units() {
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::normalize_labels() {
    return *this;
}