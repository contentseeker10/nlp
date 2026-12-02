/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "extractor.hpp"

#include <uni_algo/case.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace
{
    [[nodiscard]] std::string to_lower_utf8(std::string_view sv) {
        return una::cases::to_lowercase_utf8(sv);
    }

    [[nodiscard]] bool is_ascii_digits(std::string_view sv) noexcept {
        return !sv.empty() && std::ranges::all_of(sv, [](char c) {
            return c >= '0' && c <= '9';
        });
    }

    [[nodiscard]] std::optional<double> parse_double(std::string_view sv) noexcept {
        double value{};
        const auto* begin = sv.data();
        const auto* end = sv.data() + sv.size();
        const auto [ptr, ec] = std::from_chars(begin, end, value);
        if (ec != std::errc{} || ptr != end) {
            return std::nullopt;
        }
        return value;
    }

    struct UnitInfo final {
        double scale{1.0};
        bool is_angle{false};
        bool is_area{false};
    };

    [[nodiscard]] std::optional<UnitInfo> parse_unit_lemma(std::string_view lower_lemma,
                                                           std::string_view lower_form) noexcept {
        if (lower_lemma == "см" || lower_form == "см")     return UnitInfo{1.0, false, false};
        if (lower_lemma == "мм" || lower_form == "мм")     return UnitInfo{0.1, false, false};
        if (lower_lemma == "дм" || lower_form == "дм")     return UnitInfo{10.0, false, false};
        if (lower_lemma == "м"  || lower_form == "м")      return UnitInfo{100.0, false, false};
        if (lower_lemma == "км" || lower_form == "км")     return UnitInfo{100000.0, false, false};
        if (lower_lemma == "см²" || lower_form == "см²")   return UnitInfo{1.0, false, true};
        if (lower_lemma == "мм²" || lower_form == "мм²")   return UnitInfo{0.01, false, true};
        if (lower_lemma == "дм²" || lower_form == "дм²")   return UnitInfo{100.0, false, true};
        if (lower_lemma == "м²"  || lower_form == "м²")    return UnitInfo{10000.0, false, true};
        if (lower_lemma == "км²" || lower_form == "км²")   return UnitInfo{1e10, false, true};
        if (lower_lemma == "градус" || lower_lemma == "градусів") {
            return UnitInfo{1.0, true, false};
        }
        return std::nullopt;
    }

    [[nodiscard]] bool is_diagonal_lemma(std::string_view lemma) noexcept {
        return lemma == "діагональ" || lemma == "діагонал";
    }

    [[nodiscard]] bool is_geometric_noun_lemma(std::string_view lemma) noexcept {
        return lemma == "сторона"
            || lemma == "периметр"
            || lemma == "площа"
            || lemma == "висота"
            || lemma == "лінія"
            || lemma == "радіус"
            || lemma == "діаметр"
            || is_diagonal_lemma(lemma)
            || lemma == "кут";
    }

    [[nodiscard]] bool is_placeholder_pronoun(std::string_view lemma) noexcept {
        return lemma == "один"
            || lemma == "перший"
            || lemma == "другий"
            || lemma == "кожен"
            || lemma == "кожний";
    }

    [[nodiscard]] bool sentence_contains_lemma(const ConlluSentence& sent, std::string_view target) {
        for (const auto& tok : sent.tokens) {
            if (to_lower_utf8(tok.lemma) == target) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool sentence_contains_diag(const ConlluSentence& sent) {
        for (const auto& tok : sent.tokens) {
            if (is_diagonal_lemma(to_lower_utf8(tok.lemma))) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool has_modifier(const ConlluSentence& sent,
                                    int noun_id,
                                    std::string_view m1,
                                    std::string_view m2 = {}) {
        for (const auto* child : sent.children_of(noun_id)) {
            const auto lemma = to_lower_utf8(child->lemma);
            if (lemma == m1 || (!m2.empty() && lemma == m2)) {
                return true;
            }
        }
        return false;
    }

    struct NumberSpan final {
        std::size_t first_idx{};
        std::size_t last_idx{};
        int anchor_id{};
        double raw_value{};
        double normalized_value{};
        std::optional<int> unit_id{};
        bool is_angle{false};
        bool is_area{false};
        bool consumed{false};
    };

    struct RatioSpan final {
        double first{};
        double second{};
    };

    [[nodiscard]] std::vector<NumberSpan> scan_numbers(const ConlluSentence& sent,
                                                       std::vector<bool>& token_consumed) {
        std::vector<NumberSpan> numbers;
        const auto n = sent.tokens.size();

        for (std::size_t i = 0; i < n; ++i) {
            if (token_consumed[i]) continue;
            const auto& tok = sent.tokens[i];
            if (tok.upos != "NUM" && !is_ascii_digits(tok.form)) continue;

            std::optional<double> val;
            std::size_t last_idx = i;

            // Reconstruct decimal numbers split by UDPipe into NUM + '.' + NUM.
            if (i + 2 < n && sent.tokens[i + 1].form == "." && is_ascii_digits(sent.tokens[i + 2].form)
                && is_ascii_digits(tok.form)) {
                const std::string joined = tok.form + "." + sent.tokens[i + 2].form;
                val = parse_double(joined);
                if (val.has_value()) {
                    last_idx = i + 2;
                    token_consumed[i + 1] = true;
                    token_consumed[i + 2] = true;
                }
            } else {
                std::string normalized = tok.form;
                std::ranges::replace(normalized, ',', '.');
                val = parse_double(normalized);
            }

            if (!val.has_value()) continue;
            token_consumed[i] = true;

            NumberSpan span{
                .first_idx = i,
                .last_idx = last_idx,
                .anchor_id = tok.id,
                .raw_value = *val,
                .normalized_value = *val
            };

            if (last_idx + 1 < n) {
                const auto& next = sent.tokens[last_idx + 1];
                const auto unit = parse_unit_lemma(to_lower_utf8(next.lemma), to_lower_utf8(next.form));
                if (unit.has_value()) {
                    span.unit_id = next.id;
                    span.normalized_value = *val * unit->scale;
                    span.is_angle = unit->is_angle;
                    span.is_area = unit->is_area;
                    span.anchor_id = next.id;
                }
            }

            numbers.push_back(span);
        }
        return numbers;
    }

    [[nodiscard]] std::optional<RatioSpan> extract_ratio_span(const ConlluSentence& sent,
                                                              std::vector<NumberSpan>& numbers) {
        for (std::size_t a = 0; a + 1 < numbers.size(); ++a) {
            if (numbers[a].consumed || numbers[a + 1].consumed) continue;
            const std::size_t mid = numbers[a].last_idx + 1;
            if (mid + 1 == numbers[a + 1].first_idx && sent.tokens[mid].form == ":") {
                numbers[a].consumed = true;
                numbers[a + 1].consumed = true;
                return RatioSpan{numbers[a].raw_value, numbers[a + 1].raw_value};
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<double> detect_multiplier_word(const ConlluSentence& sent,
                                                               std::vector<NumberSpan>& numbers) {
        for (const auto& tok : sent.tokens) {
            const auto lemma = to_lower_utf8(tok.lemma);
            const auto form = to_lower_utf8(tok.form);
            if (lemma == "вдвічі" || lemma == "удвічі" || form == "вдвічі" || form == "удвічі") return 2.0;
            if (lemma == "втричі" || lemma == "утрічі" || form == "втричі") return 3.0;
            if (lemma == "вчетверо" || lemma == "учетверо" || form == "вчетверо") return 4.0;
        }

        // Pattern: "у/в <NUM> раз(и/ів)"
        for (auto& num : numbers) {
            if (num.consumed || num.unit_id.has_value()) continue;
            const std::size_t idx = num.first_idx;
            const bool has_prep = idx > 0
                && (to_lower_utf8(sent.tokens[idx - 1].lemma) == "у"
                    || to_lower_utf8(sent.tokens[idx - 1].lemma) == "в");
            const bool has_raz = num.last_idx + 1 < sent.tokens.size()
                && to_lower_utf8(sent.tokens[num.last_idx + 1].lemma) == "раз";
            if (has_prep && has_raz) {
                num.consumed = true;
                return num.raw_value;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] const ConlluToken* unwrap_subject(const ConlluSentence& sent,
                                                    const ConlluToken* subj) {
        if (subj == nullptr) return nullptr;
        const auto lemma = to_lower_utf8(subj->lemma);
        if (is_geometric_noun_lemma(lemma)) {
            return subj;
        }
        if (is_placeholder_pronoun(lemma)) {
            for (const auto* child : sent.children_of(subj->id)) {
                if (child->deprel == "nmod" && is_geometric_noun_lemma(to_lower_utf8(child->lemma))) {
                    return child;
                }
            }
        }
        return nullptr;
    }

    [[nodiscard]] const ConlluToken* find_subject_for_anchor(const ConlluSentence& sent,
                                                             const NumberSpan& span) {
        const ConlluToken* anchor = sent.find_by_id(span.anchor_id);
        if (anchor == nullptr) return nullptr;

        // 1. Direct geometric head (e.g., "кут 25 градусів" -> "градусів" depends on "кут").
        if (const ConlluToken* parent = sent.find_by_id(anchor->head)) {
            if (const ConlluToken* unwrapped = unwrap_subject(sent, parent)) {
                return unwrapped;
            }
        }

        // 2. Direct subject attached to the anchor itself (e.g., "а висота - 4 см").
        for (const auto* child : sent.children_of(anchor->id)) {
            if (child->deprel == "nsubj" || child->deprel == "nsubj:pass") {
                if (const ConlluToken* unwrapped = unwrap_subject(sent, child)) {
                    return unwrapped;
                }
            }
        }

        // 3. Walk up head chain (handling conj / obl / obj) to find governing clause's nsubj.
        int cur_id = anchor->id;
        for (int depth = 0; depth < 5; ++depth) {
            const ConlluToken* cur = sent.find_by_id(cur_id);
            if (cur == nullptr || cur->head == 0) break;

            const ConlluToken* parent = sent.find_by_id(cur->head);
            if (parent == nullptr) break;

            for (const auto* child : sent.children_of(parent->id)) {
                if (child->deprel == "nsubj" || child->deprel == "nsubj:pass") {
                    if (const ConlluToken* unwrapped = unwrap_subject(sent, child)) {
                        return unwrapped;
                    }
                }
            }
            cur_id = parent->id;
        }

        // 4. Nearest preceding geometric noun in the same sentence before the number.
        for (std::size_t j = span.first_idx; j > 0; --j) {
            const auto& cand = sent.tokens[j - 1];
            if (is_geometric_noun_lemma(to_lower_utf8(cand.lemma))) {
                return &cand;
            }
        }

        return nullptr;
    }

    [[nodiscard]] std::optional<GeometryProperty>
    map_noun_to_property(const ConlluSentence& sent,
                         const ConlluToken& noun,
                         const NumberSpan& span) {
        const auto lemma = to_lower_utf8(noun.lemma);

        if (lemma == "периметр") return GeometryProperty::Perimeter;
        if (lemma == "площа")    return GeometryProperty::Area;
        if (lemma == "висота")   return GeometryProperty::Height;
        if (lemma == "радіус")   return GeometryProperty::Inradius;
        if (lemma == "діаметр")  return GeometryProperty::Indiameter;
        if (lemma == "сторона")  return GeometryProperty::Side;

        if (lemma == "лінія") {
            if (has_modifier(sent, noun.id, "середній")
                || sentence_contains_lemma(sent, "середній")) {
                return GeometryProperty::Midline;
            }
        }

        if (is_diagonal_lemma(lemma)) {
            if (has_modifier(sent, noun.id, "більший", "довший")) return GeometryProperty::DiagLong;
            if (has_modifier(sent, noun.id, "менший", "коротший")) return GeometryProperty::DiagShort;
            return GeometryProperty::DiagKnown;
        }

        if (lemma == "кут") {
            if (has_modifier(sent, noun.id, "гострий", "менший")) return GeometryProperty::AcuteAngle;
            if (has_modifier(sent, noun.id, "тупий", "більший")) return GeometryProperty::ObtuseAngle;
            if (span.normalized_value < 90.0) return GeometryProperty::AcuteAngle;
            if (span.normalized_value > 90.0) return GeometryProperty::ObtuseAngle;
            return GeometryProperty::AcuteAngle;
        }

        return std::nullopt;
    }

    [[nodiscard]] int root_group_id(const ConlluSentence& sent, const NumberSpan& span) {
        const ConlluToken* cur = sent.find_by_id(span.anchor_id);
        if (cur == nullptr) return span.anchor_id;

        if (cur->deprel == "conj" && cur->head != 0) {
            const ConlluToken* parent = sent.find_by_id(cur->head);
            if (parent != nullptr && parent->upos != "VERB") {
                return parent->id;
            }
        }
        return cur->id;
    }
} // namespace

std::expected<ExtractedProblem, std::string>
Extractor::extract(const AnalysisResult& analysis) const {
    ExtractedProblem problem;
    problem.figure = FigureKind::Rhombus;

    for (std::size_t s_idx = 0; s_idx < analysis.document.sentences.size(); ++s_idx) {
        const auto& sent = analysis.document.sentences[s_idx];

        if (sentence_contains_lemma(sent, "квадрат")) {
            problem.figure = FigureKind::Square;
        }

        if (s_idx < analysis.is_query_sentence.size() && analysis.is_query_sentence[s_idx]) {
            continue;
        }

        std::vector<bool> token_consumed(sent.tokens.size(), false);
        auto numbers = scan_numbers(sent, token_consumed);

        const bool has_diag = sentence_contains_diag(sent);
        const bool has_angle = sentence_contains_lemma(sent, "кут");
        const bool has_side = sentence_contains_lemma(sent, "сторона");
        const bool has_comp = sentence_contains_lemma(sent, "більший")
                           || sentence_contains_lemma(sent, "менший")
                           || sentence_contains_lemma(sent, "довший")
                           || sentence_contains_lemma(sent, "коротший");

        // 1. Ratios like "3 : 4"
        if (sentence_contains_lemma(sent, "відноситися")
            || sentence_contains_lemma(sent, "відношення")) {
            if (auto ratio = extract_ratio_span(sent, numbers)) {
                const double lo = std::min(ratio->first, ratio->second);
                const double hi = std::max(ratio->first, ratio->second);
                if (lo > 0.0) {
                    if (has_diag) {
                        problem.facts.push_back(Fact{GeometryProperty::DiagRatio, hi / lo});
                    } else if (has_angle) {
                        problem.facts.push_back(Fact{GeometryProperty::AngleRatio, hi / lo});
                    }
                }
            }
        }

        // 2. Multiplicative ratio ("вдвічі більший", "у 3 рази більший")
        if (has_comp) {
            if (auto mult = detect_multiplier_word(sent, numbers)) {
                if (has_angle) {
                    problem.facts.push_back(Fact{GeometryProperty::AngleRatio, *mult});
                } else if (has_diag) {
                    problem.facts.push_back(Fact{GeometryProperty::DiagRatio, *mult});
                }
            }
        }

        // 3. Additive angle difference ("на 40 градусів більший за інший")
        if (has_angle && has_comp && sentence_contains_lemma(sent, "на")) {
            for (auto& num : numbers) {
                if (num.consumed || !num.is_angle) continue;
                if (num.first_idx > 0
                    && to_lower_utf8(sent.tokens[num.first_idx - 1].lemma) == "на") {
                    problem.facts.push_back(Fact{GeometryProperty::AngleDiff, num.normalized_value});
                    num.consumed = true;
                    break;
                }
            }
        }

        // 4. Angle formed by a diagonal and a side
        if (has_diag && has_side && has_angle) {
            for (auto& num : numbers) {
                if (num.consumed || !num.is_angle) continue;
                const auto prop = num.normalized_value <= 45.0
                    ? GeometryProperty::DiagSideAcuteAngle
                    : GeometryProperty::DiagSideObtuseAngle;
                problem.facts.push_back(Fact{prop, num.normalized_value});
                num.consumed = true;
                break;
            }
        }

        // 5. General dependency binding (including coordinated pairs like "12 см і 16 см")
        std::unordered_map<int, std::vector<std::size_t>> groups;
        std::vector<int> group_order;
        for (std::size_t k = 0; k < numbers.size(); ++k) {
            if (numbers[k].consumed) continue;
            const int gid = root_group_id(sent, numbers[k]);
            if (!groups.contains(gid)) {
                group_order.push_back(gid);
            }
            groups[gid].push_back(k);
        }

        for (int gid : group_order) {
            const auto& idxs = groups[gid];
            const NumberSpan& primary = numbers[idxs.front()];
            const ConlluToken* subj = find_subject_for_anchor(sent, primary);
            if (subj == nullptr) continue;

            const auto subj_lemma = to_lower_utf8(subj->lemma);
            if (idxs.size() == 2 && is_diagonal_lemma(subj_lemma)) {
                const double v1 = numbers[idxs[0]].normalized_value;
                const double v2 = numbers[idxs[1]].normalized_value;
                problem.facts.push_back(Fact{GeometryProperty::DiagShort, std::min(v1, v2)});
                problem.facts.push_back(Fact{GeometryProperty::DiagLong, std::max(v1, v2)});
                continue;
            }
            if (idxs.size() == 2 && subj_lemma == "кут") {
                const double v1 = numbers[idxs[0]].normalized_value;
                const double v2 = numbers[idxs[1]].normalized_value;
                problem.facts.push_back(Fact{GeometryProperty::AcuteAngle, std::min(v1, v2)});
                problem.facts.push_back(Fact{GeometryProperty::ObtuseAngle, std::max(v1, v2)});
                continue;
            }

            for (std::size_t idx : idxs) {
                const auto& span = numbers[idx];
                const ConlluToken* local_subj = find_subject_for_anchor(sent, span);
                const ConlluToken* effective = local_subj != nullptr ? local_subj : subj;
                if (auto prop = map_noun_to_property(sent, *effective, span)) {
                    problem.facts.push_back(Fact{*prop, span.normalized_value});
                }
            }
        }
    }

    if (problem.facts.empty() && problem.figure != FigureKind::Square) {
        return std::unexpected(std::string("Не вдалося виділити жодної умови задачі з тексту"));
    }
    return problem;
}
