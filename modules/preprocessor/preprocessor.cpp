/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "preprocessor.hpp"

#include <uni_algo/norm.h>
#include <uni_algo/ranges_conv.h>
#include <uni_algo/prop.h>

#include <array>
#include <cstddef>
#include <string_view>

std::string Preprocessor::prepare(std::string input) const {
    ProcessedTextBuilder builder{std::move(input)};
    builder.normalize_unicode()
           .fix_commas()
           .separate_tokens()
           .clear_whitespaces()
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
        {"\u00BA", " градусів "}
    });

    constexpr bool is_ascii_digit(char c) noexcept {
        return c >= '0' && c <= '9';
    }

    constexpr bool is_op(char32_t cp) noexcept {
        return cp == U'=' || cp == U'+' || cp == U'*' || cp == U'/'
                    || cp == U'\u2220'  // ∠
                    || cp == U'\u221A'; // √
    }

    constexpr auto kUnitReplacements = std::to_array<Replacement>({
        {"кв. мм", "мм\u00B2"},
        {"кв.мм",  "мм\u00B2"},
        {"мм^2",   "мм\u00B2"},
        {"мм2",    "мм\u00B2"},
        {"кв. см", "см\u00B2"},
        {"кв.см",  "см\u00B2"},
        {"см^2",   "см\u00B2"},
        {"см2",    "см\u00B2"},
        {"кв. дм", "дм\u00B2"},
        {"кв.дм",  "дм\u00B2"},
        {"дм^2",   "дм\u00B2"},
        {"дм2",    "дм\u00B2"},
        {"кв. км", "км\u00B2"},
        {"кв.км",  "км\u00B2"},
        {"км^2",   "км\u00B2"},
        {"км2",    "км\u00B2"},
        {"кв. м",  "м\u00B2"},
        {"кв.м",   "м\u00B2"},
        {"м^2",    "м\u00B2"},
        {"м2",     "м\u00B2"},
        {"град.",  "градусів"},
        {"град",   "градусів"},
    });

    bool is_left_word_boundary(std::string_view s, std::size_t pos) {
        if (pos == 0) return true;
        std::size_t prev = pos - 1;
        while (prev > 0 && (static_cast<unsigned char>(s[prev]) & 0xC0) == 0x80) {
            --prev;
        }
        auto view = una::views::utf8(s.substr(prev, pos - prev));
        return !una::codepoint::is_alphanumeric(*view.begin());
    }

    bool is_right_word_boundary(std::string_view s, std::size_t end) {
        if (end >= s.size()) return true;
        auto view = una::views::utf8(s.substr(end));
        return !una::codepoint::is_alphanumeric(*view.begin());
    }

    void replace_whole_unit(std::string& s, std::string_view from, std::string_view to) {
        if (from.empty()) return;
        std::size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos) {
            if (is_left_word_boundary(s, pos) && is_right_word_boundary(s, pos + from.size())) {
                s.replace(pos, from.size(), to);
                pos += to.size();
            } else {
                pos += from.size();
            }
        }
    }

    constexpr bool is_ascii_upper(char32_t cp) noexcept {
        return cp >= U'A' && cp <= U'Z';
    }

    constexpr bool is_ascii_digit_cp(char32_t cp) noexcept {
        return cp >= U'0' && cp <= U'9';
    }

    constexpr char cyrillic_homoglyph_to_latin(char32_t cp) noexcept {
        switch (cp) {
            case U'\u0410': return 'A'; // А
            case U'\u0412': return 'B'; // В
            case U'\u0421': return 'C'; // С
            case U'\u0415': return 'E'; // Е
            case U'\u041D': return 'H'; // Н
            case U'\u0406': return 'I'; // І
            case U'\u041A': return 'K'; // К
            case U'\u041C': return 'M'; // М
            case U'\u041E': return 'O'; // О
            case U'\u0420': return 'P'; // Р
            case U'\u0422': return 'T'; // Т
            case U'\u0425': return 'X'; // Х
            default:        return '\0';
        }
    }

    constexpr bool is_ukrainian_single_letter_word(char32_t cp) noexcept {
        return cp == U'\u0410'  // А
            || cp == U'\u0412'  // В
            || cp == U'\u0406'  // І
            || cp == U'\u041E'; // О
    }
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
    std::string out;
    out.reserve(_input.size());
    bool prev_space{true};

    auto view = una::views::utf8(_input);
    for (auto it = view.begin(); it != view.end(); ++it) {
        if (una::codepoint::is_whitespace(*it)) {
            if (!prev_space) {
                out.push_back(' ');
                prev_space = true;
            }
        } else {
            out.append(it.begin(), it.end());
            prev_space = false;
        }
    }
    if (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    _input = std::move(out);
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::fix_commas() {
    for (std::size_t i{1}; i + 1 < _input.size(); ++i) {
        if (_input[i] == ',' && is_ascii_digit(_input[i - 1]) && is_ascii_digit(_input[i + 1])) {
            _input[i] = '.';
        }
    }
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::separate_tokens() {
    std::string out;
    out.reserve(_input.size() + _input.size() / 4);

    auto view = una::views::utf8(_input);
    for (auto it = view.begin(); it != view.end(); ++it) {
        char32_t cp = *it;
        if (is_op(cp)) {
            out.push_back(' ');
            out.append(it.begin(), it.end());
            out.push_back(' ');
            continue;
        }
        if (!out.empty() && is_ascii_digit(out.back()) && una::codepoint::is_alphabetic(cp)) {
            out.push_back(' ');
        }
        out.append(it.begin(), it.end());
    }
    _input = std::move(out);
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::normalize_units() {
    for (auto [from, to] : kUnitReplacements) {
        replace_whole_unit(_input, from, to);
    }
    return *this;
}

Preprocessor::ProcessedTextBuilder& Preprocessor::ProcessedTextBuilder::normalize_labels() {
    std::string out;
    out.reserve(_input.size());
    bool at_sentence_start{true};

    auto view = una::views::utf8(_input);
    auto it = view.begin();
    while (it != view.end()) {
        if (!una::codepoint::is_alphanumeric(*it)) {
            out.append(it.begin(), it.end());
            if (*it == U'.' || *it == U'!' || *it == U'?') {
                at_sentence_start = true;
            } else if (!una::codepoint::is_whitespace(*it)) {
                at_sentence_start = false;
            }
            ++it;
            continue;
        }

        auto tok_begin = it;
        auto tok_start_byte = it.begin();
        auto tok_end_byte = tok_start_byte;

        bool valid_label{true};
        bool has_cyrillic_homoglyph{false};
        std::size_t letter_count{0};
        std::size_t cp_count{0};
        char32_t first_cp{*it};

        while (it != view.end() && (una::codepoint::is_alphanumeric(*it) || *it == U'\'')) {
            char32_t cp = *it;
            tok_end_byte = it.end();
            ++cp_count;

            if (is_ascii_upper(cp)) {
                ++letter_count;
            } else if (cyrillic_homoglyph_to_latin(cp) != '\0') {
                ++letter_count;
                has_cyrillic_homoglyph = true;
            } else if (!is_ascii_digit_cp(cp) && cp != U'\'' && cp != U'\u00B2') {
                valid_label = false;
            }
            ++it;
        }
        auto tok_end = it;

        if (valid_label && has_cyrillic_homoglyph && cp_count == 1
            && at_sentence_start && is_ukrainian_single_letter_word(first_cp)) {
            auto peek = tok_end;
            while (peek != view.end() && una::codepoint::is_whitespace(*peek)) {
                ++peek;
            }
            if (peek != view.end() && una::codepoint::prop{*peek}.General_Category_Ll()) {
                valid_label = false;
            }
        }

        if (valid_label && has_cyrillic_homoglyph && letter_count > 0) {
            for (auto t = tok_begin; t != tok_end; ++t) {
                if (char latin = cyrillic_homoglyph_to_latin(*t); latin != '\0') {
                    out.push_back(latin);
                } else {
                    out.append(t.begin(), t.end());
                }
            }
        } else {
            out.append(tok_start_byte, tok_end_byte);
        }

        at_sentence_start = false;
    }

    _input = std::move(out);
    return *this;
}