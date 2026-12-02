/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "preprocessor.hpp"

#include <uni_algo/norm.h>
#include <uni_algo/conv.h>
#include <uni_algo/prop.h>

#include <array>
#include <string_view>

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

namespace
{
    void replace_all(std::string& s, std::string_view from, std::string_view to) {
        if (from.empty()) return;
        std::size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos) {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    }

    using Replacement = std::pair<std::string_view, std::string_view>;

    constexpr auto kReplacements = std::to_array<Replacement>({
        {"\u00AD", ""},
        {"\u200B", ""},
        {"\u2014", "-"},
        {"\u2013", "-"},
        {"\u2212", "-"},
        {"\u00D7", "*"},
        {"\u00B7", "*"},
        {"\u00AB", "\""},
        {"\u00BB", "\""},
        {"\u201E", "\""},
        {"\u201C", "\""},
        {"\u201D", "\""},
        {"\u00B0", " градусів "},
        {"\u00BA", " градусів "},
        {"\u00A0", " "},
        {"\u202F", " "}
    });
} // namespace

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::normalize_unicode() {
    if (!una::norm::is_nfc_utf8(_input)) {
        _input = una::norm::to_nfc_utf8(_input);
    }
    for (auto [from, to] : kReplacements) {
        replace_all(_input, from, to);
    }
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