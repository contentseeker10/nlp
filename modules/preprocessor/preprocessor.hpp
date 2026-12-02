/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include <utility>
#include <string>

class Preprocessor final {
public:
    [[nodiscard]] std::string prepare(std::string input) const;
private:
    class ProcessedTextBuilder final {
    public:
        explicit ProcessedTextBuilder(std::string input) : _input{std::move(input)} {}

        ProcessedTextBuilder& normalize_unicode();
        ProcessedTextBuilder& clear_whitespaces();
        ProcessedTextBuilder& fix_commas();
        ProcessedTextBuilder& separate_tokens();
        ProcessedTextBuilder& normalize_units();
        ProcessedTextBuilder& normalize_labels();

        [[nodiscard]] std::string get_result() && noexcept { return std::move(_input); }
    private:
        std::string _input;
    };
};