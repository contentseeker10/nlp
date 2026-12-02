/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "analyzer.hpp"

#include <uni_algo/case.h>

#include <charconv>
#include <optional>
#include <ranges>
#include <utility>

namespace
{
    [[nodiscard]] std::string to_lower_utf8(std::string_view sv) {
        return una::cases::to_lowercase_utf8(sv);
    }

    [[nodiscard]] std::string_view trim_cr(std::string_view sv) noexcept {
        if (!sv.empty() && sv.back() == '\r') {
            sv.remove_suffix(1);
        }
        return sv;
    }

    [[nodiscard]] std::expected<int, std::string> parse_int(std::string_view sv) {
        int value{};
        const auto* begin = sv.data();
        const auto* end = sv.data() + sv.size();
        const auto [ptr, ec] = std::from_chars(begin, end, value);
        if (ec != std::errc{} || ptr != end) {
            return std::unexpected("Некоректне ціле число в CoNLL-U: '" + std::string(sv) + "'");
        }
        return value;
    }

    [[nodiscard]] bool is_query_verb_lemma(std::string_view lemma) noexcept {
        return lemma == "знайти"
            || lemma == "знаходити"
            || lemma == "обчислити"
            || lemma == "обчислювати"
            || lemma == "визначити"
            || lemma == "визначати"
            || lemma == "розрахувати"
            || lemma == "розраховувати"
            || lemma == "порахувати";
    }

    [[nodiscard]] bool is_interrogative_token(const ConlluToken& tok, std::string_view lower_lemma) noexcept {
        if (tok.feats.find("PronType=Int") != std::string::npos) {
            return true;
        }
        return lower_lemma == "чому"
            || lower_lemma == "який"
            || lower_lemma == "яка"
            || lower_lemma == "яке"
            || lower_lemma == "які"
            || lower_lemma == "скільки";
    }

    [[nodiscard]] bool sentence_has_modifier(const ConlluSentence& sent, std::string_view needle) {
        for (const auto& tok : sent.tokens) {
            if (to_lower_utf8(tok.lemma) == needle) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool has_dependent_lemma(const ConlluSentence& sent,
                                           int head_id,
                                           std::string_view needle_a,
                                           std::string_view needle_b = {}) {
        for (const auto* child : sent.children_of(head_id)) {
            const auto lemma = to_lower_utf8(child->lemma);
            if (lemma == needle_a || (!needle_b.empty() && lemma == needle_b)) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool is_diagonal_lemma(std::string_view lemma) noexcept {
        return lemma == "діагональ" || lemma == "діагонал" || lemma == "бісектриса";
    }

    [[nodiscard]] std::optional<GeometryProperty>
    classify_target_noun(const ConlluSentence& sent, const ConlluToken& noun) {
        const std::string lemma = to_lower_utf8(noun.lemma);

        if (lemma == "периметр") return GeometryProperty::Perimeter;
        if (lemma == "площа")    return GeometryProperty::Area;
        if (lemma == "висота")   return GeometryProperty::Height;
        if (lemma == "радіус")   return GeometryProperty::Inradius;
        if (lemma == "діаметр")  return GeometryProperty::Indiameter;
        if (lemma == "сторона")  return GeometryProperty::Side;

        if (lemma == "лінія") {
            if (has_dependent_lemma(sent, noun.id, "середній")
                || sentence_has_modifier(sent, "середній")) {
                return GeometryProperty::Midline;
            }
        }

        if (is_diagonal_lemma(lemma)) {
            if (has_dependent_lemma(sent, noun.id, "більший", "довший")) {
                return GeometryProperty::DiagLong;
            }
            if (has_dependent_lemma(sent, noun.id, "менший", "коротший")) {
                return GeometryProperty::DiagShort;
            }
            if (has_dependent_lemma(sent, noun.id, "другий", "інший")) {
                return GeometryProperty::DiagOther;
            }
            return GeometryProperty::DiagOther;
        }

        if (lemma == "кут") {
            const bool has_diag = sentence_has_modifier(sent, "діагональ")
                               || sentence_has_modifier(sent, "діагонал");
            const bool has_side = sentence_has_modifier(sent, "сторона");
            if (has_diag && has_side) {
                return GeometryProperty::DiagSideAcuteAngle;
            }
            if (has_dependent_lemma(sent, noun.id, "тупий", "більший")) {
                return GeometryProperty::ObtuseAngle;
            }
            if (has_dependent_lemma(sent, noun.id, "гострий", "менший")) {
                return GeometryProperty::AcuteAngle;
            }
            return GeometryProperty::AcuteAngle;
        }

        return std::nullopt;
    }

    [[nodiscard]] bool is_query_sentence_impl(const ConlluSentence& sent) {
        if (sent.tokens.empty()) return false;
        if (sent.tokens.back().form == "?") return true;

        for (const auto& tok : sent.tokens) {
            const std::string lower = to_lower_utf8(tok.lemma);
            if (is_query_verb_lemma(lower) || is_interrogative_token(tok, lower)) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] std::optional<QueryTarget> extract_target_from_sentence(const ConlluSentence& sent) {
        // Prefer direct object / subject of an explicit query verb ("Знайдіть ...").
        for (const auto& tok : sent.tokens) {
            if (!is_query_verb_lemma(to_lower_utf8(tok.lemma))) {
                continue;
            }
            for (const auto* child : sent.children_of(tok.id)) {
                if (child->deprel == "obj" || child->deprel == "nsubj" || child->deprel == "obl") {
                    if (auto prop = classify_target_noun(sent, *child)) {
                        return QueryTarget{*prop};
                    }
                }
            }
        }

        // Fallback for interrogative structures like "Чому дорівнює друга діагональ ромба?".
        for (const auto& tok : sent.tokens) {
            if (tok.deprel == "nsubj" || tok.deprel == "obj") {
                if (auto prop = classify_target_noun(sent, tok)) {
                    return QueryTarget{*prop};
                }
            }
        }

        for (const auto& tok : sent.tokens) {
            if (auto prop = classify_target_noun(sent, tok)) {
                return QueryTarget{*prop};
            }
        }

        return std::nullopt;
    }
} // namespace

const ConlluToken* ConlluSentence::find_by_id(int id) const noexcept {
    for (const auto& tok : tokens) {
        if (tok.id == id) {
            return &tok;
        }
    }
    return nullptr;
}

std::vector<const ConlluToken*> ConlluSentence::children_of(int id) const {
    std::vector<const ConlluToken*> children;
    for (const auto& tok : tokens) {
        if (tok.head == id) {
            children.push_back(&tok);
        }
    }
    return children;
}

std::expected<ConlluDocument, std::string> parse_conllu(std::string_view raw_conllu) {
    ConlluDocument doc;
    ConlluSentence current;

    auto flush_sentence = [&doc, &current]() {
        if (!current.tokens.empty()) {
            doc.sentences.push_back(std::move(current));
            current = ConlluSentence{};
        } else {
            current.text.clear();
        }
    };

    for (const auto line_range : raw_conllu | std::views::split('\n')) {
        const std::string_view line = trim_cr(std::string_view(line_range.begin(), line_range.end()));

        if (line.empty()) {
            flush_sentence();
            continue;
        }
        if (line.starts_with("# text = ")) {
            current.text = std::string(line.substr(9));
            continue;
        }
        if (line.front() == '#') {
            continue;
        }

        std::vector<std::string_view> cols;
        cols.reserve(10);
        for (const auto col_range : line | std::views::split('\t')) {
            cols.emplace_back(col_range.begin(), col_range.end());
        }
        if (cols.size() < 8) {
            return std::unexpected("Недостатньо колонок у рядку CoNLL-U");
        }

        // Skip multiword tokens (e.g., "1-2") and empty nodes (e.g., "1.1") per CoNLL-U spec.
        if (cols[0].find('-') != std::string_view::npos || cols[0].find('.') != std::string_view::npos) {
            continue;
        }

        auto id = parse_int(cols[0]);
        if (!id) return std::unexpected(id.error());

        auto head = parse_int(cols[6]);
        if (!head) return std::unexpected(head.error());

        current.tokens.push_back(ConlluToken{
            .id = *id,
            .form = std::string(cols[1]),
            .lemma = std::string(cols[2]),
            .upos = std::string(cols[3]),
            .feats = std::string(cols[5]),
            .head = *head,
            .deprel = std::string(cols[7]),
            .misc = cols.size() >= 10 ? std::string(cols[9]) : std::string{}
        });
    }

    flush_sentence();
    if (doc.sentences.empty()) {
        return std::unexpected(std::string("CoNLL-U не містить жодного речення"));
    }
    return doc;
}

std::expected<std::string, std::string> PyUdpipeClient::parse_to_conllu(std::string_view text) {
    return _py.call_str("udpipe_bridge", "parse", text);
}

std::expected<AnalysisResult, std::string> Analyzer::analyze(std::string_view prepared_text) const {
    auto conllu = _client.parse_to_conllu(prepared_text);
    if (!conllu) {
        return std::unexpected(conllu.error());
    }
    return analyze_conllu(*conllu);
}

std::expected<AnalysisResult, std::string> Analyzer::analyze_conllu(std::string_view raw_conllu) {
    auto doc = parse_conllu(raw_conllu);
    if (!doc) {
        return std::unexpected(doc.error());
    }

    AnalysisResult result;
    result.document = std::move(*doc);
    result.is_query_sentence.resize(result.document.sentences.size(), false);

    std::optional<QueryTarget> found_target;
    for (std::size_t i = 0; i < result.document.sentences.size(); ++i) {
        const auto& sent = result.document.sentences[i];
        const bool is_query = is_query_sentence_impl(sent);
        result.is_query_sentence[i] = is_query;
        if (is_query) {
            if (auto target = extract_target_from_sentence(sent)) {
                found_target = *target;
            }
        }
    }

    if (!found_target.has_value()) {
        for (auto it = result.document.sentences.rbegin(); it != result.document.sentences.rend(); ++it) {
            if (auto target = extract_target_from_sentence(*it)) {
                found_target = *target;
                break;
            }
        }
    }

    if (!found_target.has_value()) {
        return std::unexpected(std::string("Не вдалося визначити шукану величину в запиті задачі"));
    }

    result.target = *found_target;
    return result;
}
