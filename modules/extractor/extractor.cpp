/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "extractor.hpp"

#include "core/utils.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace
{
    struct UnitEntry final {
        std::string_view lemma;
        double scale{1.0};
        bool is_angle{false};
    };

    constexpr auto kUnitTable = std::to_array<UnitEntry>({
        {"см",       1.0,      false},
        {"мм",       0.1,      false},
        {"дм",       10.0,     false},
        {"м",        100.0,    false},
        {"км",       100000.0, false},
        {"см²",      1.0,      false},
        {"мм²",      0.01,     false},
        {"дм²",      100.0,    false},
        {"м²",       10000.0,  false},
        {"км²",      1e10,     false},
        {"градус",   1.0,      true},
        {"градусів", 1.0,      true},
    });

    struct MultiplierEntry final {
        std::string_view word;
        double factor;
    };

    constexpr auto kMultiplierWords = std::to_array<MultiplierEntry>({
        {"вдвічі",   2.0},
        {"удвічі",   2.0},
        {"втричі",   3.0},
        {"утрічі",   3.0},
        {"вчетверо", 4.0},
        {"учетверо", 4.0},
    });

    constexpr auto kPlaceholderPronouns = std::to_array<std::string_view>({
        "один", "перший", "другий", "кожен", "кожний"
    });

    constexpr auto kComparisonLemmas = std::to_array<std::string_view>({
        "більший", "менший", "довший", "коротший"
    });

    [[nodiscard]] std::optional<UnitEntry> parse_unit_lemma(std::string_view lower_lemma,
                                                            std::string_view lower_form) noexcept {
        for (const auto& entry : kUnitTable) {
            if (lower_lemma == entry.lemma || lower_form == entry.lemma) {
                return entry;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] bool is_placeholder_pronoun(std::string_view lemma) noexcept {
        return std::ranges::contains(kPlaceholderPronouns, lemma);
    }

    [[nodiscard]] bool sentence_contains_diag(const ConlluSentence& sent) noexcept {
        for (const auto& tok : sent.tokens) {
            if (is_diagonal_lemma(tok.lemma)) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool sentence_has_comparison(const ConlluSentence& sent) noexcept {
        return std::ranges::any_of(kComparisonLemmas, [&sent](std::string_view lemma) {
            return sent.contains_lemma(lemma);
        });
    }

    struct NumberSpan final {
        std::size_t idx{};
        int anchor_id{};
        double raw_value{};
        double normalized_value{};
        std::optional<int> unit_id{};
        bool is_angle{false};
        bool consumed{false};
    };

    struct RatioSpan final {
        double first{};
        double second{};
    };

    [[nodiscard]] std::vector<NumberSpan> scan_numbers(const ConlluSentence& sent) {
        std::vector<NumberSpan> numbers;
        const auto n = sent.tokens.size();

        for (std::size_t i = 0; i < n; ++i) {
            const auto& tok = sent.tokens[i];
            if (tok.upos != "NUM" && !is_ascii_digits(tok.form)) continue;

            const auto val = parse_double(tok.form);
            if (!val.has_value()) continue;

            NumberSpan span{
                .idx = i,
                .anchor_id = tok.id,
                .raw_value = *val,
                .normalized_value = *val
            };

            if (i + 1 < n) {
                const auto& next = sent.tokens[i + 1];
                if (const auto unit = parse_unit_lemma(next.lemma, next.form_lower)) {
                    span.unit_id = next.id;
                    span.normalized_value = *val * unit->scale;
                    span.is_angle = unit->is_angle;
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
            const std::size_t mid = numbers[a].idx + 1;
            if (mid + 1 == numbers[a + 1].idx && sent.tokens[mid].form == ":") {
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
            for (const auto& entry : kMultiplierWords) {
                if (tok.lemma == entry.word || tok.form_lower == entry.word) {
                    return entry.factor;
                }
            }
        }

        for (auto& num : numbers) {
            if (num.consumed || num.unit_id.has_value()) continue;
            const std::size_t i = num.idx;
            const bool has_prep = i > 0
                && (sent.tokens[i - 1].lemma == "у" || sent.tokens[i - 1].lemma == "в");
            const bool has_raz = i + 1 < sent.tokens.size()
                && sent.tokens[i + 1].lemma == "раз";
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
        if (is_geometric_noun_lemma(subj->lemma)) {
            return subj;
        }
        if (is_placeholder_pronoun(subj->lemma)) {
            for (const auto* child : sent.children_of(subj->id)) {
                if (child->deprel == "nmod" && is_geometric_noun_lemma(child->lemma)) {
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

        if (const ConlluToken* parent = sent.find_by_id(anchor->head)) {
            if (const ConlluToken* unwrapped = unwrap_subject(sent, parent)) {
                return unwrapped;
            }
        }

        for (const auto* child : sent.children_of(anchor->id)) {
            if (child->deprel == "nsubj" || child->deprel == "nsubj:pass") {
                if (const ConlluToken* unwrapped = unwrap_subject(sent, child)) {
                    return unwrapped;
                }
            }
        }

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

        for (std::size_t j = span.idx; j > 0; --j) {
            const auto& cand = sent.tokens[j - 1];
            if (is_geometric_noun_lemma(cand.lemma)) {
                return &cand;
            }
        }

        return nullptr;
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

    struct SentenceExtractionContext final {
        const ConlluSentence& sent;
        std::vector<NumberSpan>& numbers;
        std::vector<Fact>& facts;
        bool has_diag{};
        bool has_angle{};
        bool has_side{};
        bool has_comp{};
    };

    using SentenceExtractionRule = void(*)(SentenceExtractionContext&);

    void apply_ratio_rule(SentenceExtractionContext& ctx) {
        if (!ctx.sent.contains_lemma("відноситися") && !ctx.sent.contains_lemma("відношення")) {
            return;
        }
        const auto ratio = extract_ratio_span(ctx.sent, ctx.numbers);
        if (!ratio.has_value()) {
            return;
        }
        const double lo = std::min(ratio->first, ratio->second);
        const double hi = std::max(ratio->first, ratio->second);
        if (lo <= 0.0) {
            return;
        }
        if (ctx.has_diag) {
            ctx.facts.push_back(Fact{GeometryProperty::DiagRatio, hi / lo});
        } else if (ctx.has_angle) {
            ctx.facts.push_back(Fact{GeometryProperty::AngleRatio, hi / lo});
        }
    }

    void apply_multiplier_rule(SentenceExtractionContext& ctx) {
        if (!ctx.has_comp) {
            return;
        }
        const auto mult = detect_multiplier_word(ctx.sent, ctx.numbers);
        if (!mult.has_value()) {
            return;
        }
        if (ctx.has_angle) {
            ctx.facts.push_back(Fact{GeometryProperty::AngleRatio, *mult});
        } else if (ctx.has_diag) {
            ctx.facts.push_back(Fact{GeometryProperty::DiagRatio, *mult});
        }
    }

    void apply_angle_diff_rule(SentenceExtractionContext& ctx) {
        if (!ctx.has_angle || !ctx.has_comp || !ctx.sent.contains_lemma("на")) {
            return;
        }
        for (auto& num : ctx.numbers) {
            if (num.consumed || !num.is_angle) continue;
            if (num.idx > 0 && ctx.sent.tokens[num.idx - 1].lemma == "на") {
                ctx.facts.push_back(Fact{GeometryProperty::AngleDiff, num.normalized_value});
                num.consumed = true;
                return;
            }
        }
    }

    void apply_diag_side_angle_rule(SentenceExtractionContext& ctx) {
        if (!ctx.has_diag || !ctx.has_side || !ctx.has_angle) {
            return;
        }
        for (auto& num : ctx.numbers) {
            if (num.consumed || !num.is_angle) continue;
            const auto prop = num.normalized_value <= 45.0
                ? GeometryProperty::DiagSideAcuteAngle
                : GeometryProperty::DiagSideObtuseAngle;
            ctx.facts.push_back(Fact{prop, num.normalized_value});
            num.consumed = true;
            return;
        }
    }

    void apply_dependency_binding_rule(SentenceExtractionContext& ctx) {
        std::unordered_map<int, std::vector<std::size_t>> groups;
        std::vector<int> group_order;
        for (std::size_t k = 0; k < ctx.numbers.size(); ++k) {
            if (ctx.numbers[k].consumed) continue;
            const int gid = root_group_id(ctx.sent, ctx.numbers[k]);
            if (!groups.contains(gid)) {
                group_order.push_back(gid);
            }
            groups[gid].push_back(k);
        }

        for (int gid : group_order) {
            const auto& idxs = groups[gid];
            const NumberSpan& primary = ctx.numbers[idxs.front()];
            const ConlluToken* subj = find_subject_for_anchor(ctx.sent, primary);
            if (subj == nullptr) continue;

            if (idxs.size() == 2 && is_diagonal_lemma(subj->lemma)) {
                const double v1 = ctx.numbers[idxs[0]].normalized_value;
                const double v2 = ctx.numbers[idxs[1]].normalized_value;
                ctx.facts.push_back(Fact{GeometryProperty::DiagShort, std::min(v1, v2)});
                ctx.facts.push_back(Fact{GeometryProperty::DiagLong, std::max(v1, v2)});
                continue;
            }
            if (idxs.size() == 2 && subj->lemma == "кут") {
                const double v1 = ctx.numbers[idxs[0]].normalized_value;
                const double v2 = ctx.numbers[idxs[1]].normalized_value;
                ctx.facts.push_back(Fact{GeometryProperty::AcuteAngle, std::min(v1, v2)});
                ctx.facts.push_back(Fact{GeometryProperty::ObtuseAngle, std::max(v1, v2)});
                continue;
            }

            for (std::size_t idx : idxs) {
                const auto& span = ctx.numbers[idx];
                const ConlluToken* local_subj = find_subject_for_anchor(ctx.sent, span);
                const ConlluToken* effective = local_subj != nullptr ? local_subj : subj;
                if (auto prop = classify_geometric_noun(ctx.sent, *effective, span.normalized_value)) {
                    ctx.facts.push_back(Fact{*prop, span.normalized_value});
                }
            }
        }
    }

    constexpr auto kSentenceRules = std::to_array<SentenceExtractionRule>({
        apply_ratio_rule,
        apply_multiplier_rule,
        apply_angle_diff_rule,
        apply_diag_side_angle_rule,
        apply_dependency_binding_rule,
    });
}

std::expected<ExtractedProblem, std::string>
Extractor::extract(const AnalysisResult& analysis) const {
    ExtractedProblem problem;
    problem.figure = FigureKind::Rhombus;

    for (std::size_t s_idx = 0; s_idx < analysis.document.sentences.size(); ++s_idx) {
        const auto& sent = analysis.document.sentences[s_idx];

        for (const auto& fig : figure_descriptors()) {
            if (!fig.trigger_lemma.empty() && fig.kind != FigureKind::Rhombus
                && sent.contains_lemma(fig.trigger_lemma)) {
                problem.figure = fig.kind;
            }
        }

        if (s_idx < analysis.is_query_sentence.size() && analysis.is_query_sentence[s_idx]) {
            continue;
        }

        auto numbers = scan_numbers(sent);
        SentenceExtractionContext ctx{
            .sent = sent,
            .numbers = numbers,
            .facts = problem.facts,
            .has_diag = sentence_contains_diag(sent),
            .has_angle = sent.contains_lemma("кут"),
            .has_side = sent.contains_lemma("сторона"),
            .has_comp = sentence_has_comparison(sent),
        };

        for (const auto rule : kSentenceRules) {
            rule(ctx);
        }
    }

    if (problem.facts.empty() && problem.figure != FigureKind::Square) {
        return std::unexpected(std::string("Не вдалося виділити жодної умови задачі з тексту"));
    }
    return problem;
}
