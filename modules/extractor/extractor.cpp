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

    [[nodiscard]] bool is_two_letter_segment(const ConlluToken& tok) noexcept {
        return tok.form.size() == 2
            && tok.form[0] >= 'A' && tok.form[0] <= 'Z'
            && tok.form[1] >= 'A' && tok.form[1] <= 'Z';
    }

    [[nodiscard]] const ConlluToken* unwrap_subject(const ConlluSentence& sent,
                                                    const ConlluToken* subj,
                                                    int excluded_token_id) {
        if (subj == nullptr || subj->id == excluded_token_id) return nullptr;
        if (is_geometric_noun_lemma(subj->lemma) || is_two_letter_segment( *subj )) {
            return subj;
        }
        if (is_placeholder_pronoun(subj->lemma)) {
            for (const auto* child : sent.children_of(subj->id)) {
                if (child->deprel == "nmod"
                    && child->id != excluded_token_id
                    && is_geometric_noun_lemma(child->lemma)) {
                    return child;
                }
            }
        }
        return nullptr;
    }

    [[nodiscard]] const ConlluToken* find_subject_for_anchor(const ConlluSentence& sent,
                                                             const NumberSpan& span,
                                                             int excluded_token_id) {
        const ConlluToken* anchor = sent.find_by_id(span.anchor_id);
        if (anchor == nullptr) return nullptr;

        for (const auto* child : sent.children_of(anchor->id)) {
            if (child->deprel == "nsubj" || child->deprel == "nsubj:pass") {
                if (const ConlluToken* unwrapped = unwrap_subject(sent, child, excluded_token_id)) {
                    return unwrapped;
                }
            }
        }

        if (const ConlluToken* parent = sent.find_by_id(anchor->head)) {
            if (const ConlluToken* unwrapped = unwrap_subject(sent, parent, excluded_token_id)) {
                return unwrapped;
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
                    if (const ConlluToken* unwrapped = unwrap_subject(sent, child, excluded_token_id)) {
                        return unwrapped;
                    }
                }
            }
            cur_id = parent->id;
        }

        for (std::size_t j = span.idx; j > 0; --j) {
            const auto& cand = sent.tokens[j - 1];
            if (cand.id != excluded_token_id && is_geometric_noun_lemma(cand.lemma)) {
                return &cand;
            }
        }

        return nullptr;
    }

    [[nodiscard]] const ConlluToken* find_clause_subject_token(const ConlluSentence& sent,
                                                               const NumberSpan& span) {
        const ConlluToken* anchor = sent.find_by_id(span.anchor_id);
        if (anchor == nullptr) return nullptr;

        for (const auto* child : sent.children_of(anchor->id)) {
            if (child->deprel == "nsubj" || child->deprel == "nsubj:pass") {
                return child;
            }
        }
        int cur_id = anchor->id;
        for (int depth = 0; depth < 4; ++depth) {
            const ConlluToken* cur = sent.find_by_id(cur_id);
            if (cur == nullptr || cur->head == 0) break;
            const ConlluToken* parent = sent.find_by_id(cur->head);
            if (parent == nullptr) break;
            for (const auto* child : sent.children_of(parent->id)) {
                if (child->deprel == "nsubj" || child->deprel == "nsubj:pass") {
                    return child;
                }
            }
            cur_id = parent->id;
        }
        return nullptr;
    }

    [[nodiscard]] int root_group_id(const ConlluSentence& sent, const NumberSpan& span) {
        const ConlluToken* cur = sent.find_by_id(span.anchor_id);
        if (cur == nullptr) return span.anchor_id;

        if (cur->deprel == "conj" && cur->head != 0) {
            const bool has_own_subj = std::ranges::any_of(sent.children_of(cur->id), [](const ConlluToken* c) {
                return c->deprel == "nsubj" || c->deprel == "nsubj:pass";
            });
            if (!has_own_subj) {
                const ConlluToken* parent = sent.find_by_id(cur->head);
                if (parent != nullptr && parent->upos != "VERB") {
                    return parent->id;
                }
            }
        }
        return cur->id;
    }

    struct PendingLabeledDiag final {
        double value{};
        std::string label;
    };

    struct ComparedAngles final {
        AngleLabelInfo first{};
        AngleLabelInfo second{};
        bool is_less{false};
    };

    [[nodiscard]] constexpr double angle_weight(VertexAngleKind kind) noexcept {
        return kind == VertexAngleKind::HalfVertexAngle ? 0.5 : 1.0;
    }

    [[nodiscard]] std::optional<ComparedAngles>
    extract_compared_angles(const ConlluSentence& sent,
                            const RhombusVertices& vertices,
                            int excluded_target_id) {
        if (!vertices.valid()) {
            return std::nullopt;
        }
        std::vector<AngleLabelInfo> found;
        for (const auto& tok : sent.tokens) {
            if (tok.id == excluded_target_id || !is_angle_lemma(tok.lemma)) {
                continue;
            }
            if (const auto label = extract_attached_label(sent, tok); label.has_value()) {
                if (const auto info = vertices.classify_angle_label(*label); info.has_value()) {
                    found.push_back(*info);
                }
            }
        }
        if (found.size() != 2) {
            return std::nullopt;
        }
        const bool has_less = sent.contains_lemma("менший");
        const bool has_more = sent.contains_lemma("більший");
        return ComparedAngles{found[0], found[1], has_less && !has_more};
    }

    struct SentenceExtractionContext final {
        const ConlluSentence& sent;
        std::vector<NumberSpan>& numbers;
        ExtractedProblem& problem;
        std::vector<PendingLabeledDiag>& pending_diags;
        const RhombusVertices& rect_vertices;
        std::optional<int> rect_host_side_pair;
        int excluded_target_id{};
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
            ctx.problem.facts.push_back(Fact{GeometryProperty::DiagRatio, hi / lo});
        } else if (ctx.has_angle) {
            if (const auto compared = extract_compared_angles(ctx.sent, ctx.problem.vertices, ctx.excluded_target_id);
                compared.has_value()
                && compared->first.parity != compared->second.parity
                && ratio->first > 0.0 && ratio->second > 0.0) {
                const double raw_ratio = (ratio->first / ratio->second)
                    * (angle_weight(compared->second.kind) / angle_weight(compared->first.kind));
                if (raw_ratio >= 1.0) {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::AngleRatio, raw_ratio});
                    ctx.problem.acute_vertex_parity = compared->second.parity;
                } else {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::AngleRatio, 1.0 / raw_ratio});
                    ctx.problem.acute_vertex_parity = compared->first.parity;
                }
                return;
            }
            ctx.problem.facts.push_back(Fact{GeometryProperty::AngleRatio, hi / lo});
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
            if (const auto compared = extract_compared_angles(ctx.sent, ctx.problem.vertices, ctx.excluded_target_id);
                compared.has_value() && compared->first.parity != compared->second.parity) {
                const double w1 = angle_weight(compared->first.kind);
                const double w2 = angle_weight(compared->second.kind);
                const double effective_k = compared->is_less ? (1.0 / *mult) : *mult;
                const double raw_ratio = effective_k * (w2 / w1);
                if (raw_ratio >= 1.0) {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::AngleRatio, raw_ratio});
                    ctx.problem.acute_vertex_parity = compared->second.parity;
                } else {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::AngleRatio, 1.0 / raw_ratio});
                    ctx.problem.acute_vertex_parity = compared->first.parity;
                }
                return;
            }
            ctx.problem.facts.push_back(Fact{GeometryProperty::AngleRatio, *mult});
        } else if (ctx.has_diag) {
            ctx.problem.facts.push_back(Fact{GeometryProperty::DiagRatio, *mult});
        }
    }

    void apply_angle_diff_rule(SentenceExtractionContext& ctx) {
        if (!ctx.has_angle || !ctx.has_comp || !ctx.sent.contains_lemma("на")) {
            return;
        }
        for (auto& num : ctx.numbers) {
            if (num.consumed || !num.is_angle) continue;
            if (num.idx > 0 && ctx.sent.tokens[num.idx - 1].lemma == "на") {
                if (const auto compared = extract_compared_angles(ctx.sent, ctx.problem.vertices, ctx.excluded_target_id);
                    compared.has_value()) {
                    const double delta = compared->is_less ? -num.normalized_value : num.normalized_value;
                    const double w1 = angle_weight(compared->first.kind);
                    const double w2 = angle_weight(compared->second.kind);
                    if (compared->first.parity != compared->second.parity) {
                        const double theta2 = (w1 * 180.0 - delta) / (w1 + w2);
                        const double theta1 = 180.0 - theta2;
                        if (theta2 > 0.0 && theta2 < 180.0) {
                            if (theta2 <= theta1) {
                                ctx.problem.facts.push_back(Fact{GeometryProperty::AcuteAngle, theta2});
                                ctx.problem.acute_vertex_parity = compared->second.parity;
                            } else {
                                ctx.problem.facts.push_back(Fact{GeometryProperty::AcuteAngle, theta1});
                                ctx.problem.acute_vertex_parity = compared->first.parity;
                            }
                            num.consumed = true;
                            return;
                        }
                    } else if (std::abs(w1 - w2) > 1e-6) {
                        const double theta = std::abs(delta) / std::abs(w1 - w2);
                        if (theta > 0.0 && theta < 180.0) {
                            if (theta <= 90.0) {
                                ctx.problem.facts.push_back(Fact{GeometryProperty::AcuteAngle, theta});
                                ctx.problem.acute_vertex_parity = compared->first.parity;
                            } else {
                                ctx.problem.facts.push_back(Fact{GeometryProperty::ObtuseAngle, theta});
                                ctx.problem.acute_vertex_parity = (compared->first.parity + 1) % 2;
                            }
                            num.consumed = true;
                            return;
                        }
                    }
                }
                ctx.problem.facts.push_back(Fact{GeometryProperty::AngleDiff, num.normalized_value});
                num.consumed = true;
                return;
            }
        }
    }

    void apply_sum_diff_rule(SentenceExtractionContext& ctx) {
        for (auto& num : ctx.numbers) {
            if (num.consumed) continue;
            const ConlluToken* subj = find_clause_subject_token(ctx.sent, num);
            if (subj == nullptr || subj->id == ctx.excluded_target_id) continue;
            if (subj->lemma != "сума" && subj->lemma != "різниця") continue;

            for (const auto* child : ctx.sent.children_of(subj->id)) {
                if (child->deprel != "nmod") continue;
                if (is_diagonal_lemma(child->lemma) && !num.is_angle) {
                    const auto prop = (subj->lemma == "сума")
                        ? GeometryProperty::DiagSum
                        : GeometryProperty::DiagDiff;
                    ctx.problem.facts.push_back(Fact{prop, num.normalized_value});
                    num.consumed = true;
                    break;
                }
                if (is_angle_lemma(child->lemma) && num.is_angle && subj->lemma == "різниця") {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::AngleDiff, num.normalized_value});
                    num.consumed = true;
                    break;
                }
            }
        }
    }

    void apply_diag_side_angle_rule(SentenceExtractionContext& ctx) {
        if (!ctx.has_diag || !ctx.has_side || !ctx.has_angle) {
            return;
        }
        if (!ctx.sent.contains_lemma("між") && !ctx.sent.contains_lemma("утворювати")) {
            return;
        }
        for (auto& num : ctx.numbers) {
            if (num.consumed || !num.is_angle) continue;
            const auto prop = num.normalized_value <= 45.0
                ? GeometryProperty::DiagSideAcuteAngle
                : GeometryProperty::DiagSideObtuseAngle;
            ctx.problem.facts.push_back(Fact{prop, num.normalized_value});
            num.consumed = true;
            return;
        }
    }

    void record_vertex_parity_if_present(ExtractedProblem& problem,
                                         const ConlluSentence& sent,
                                         const ConlluToken& subj,
                                         GeometryProperty prop,
                                         double value) {
        if (!problem.vertices.valid()) {
            return;
        }
        if (prop != GeometryProperty::AcuteAngle && prop != GeometryProperty::ObtuseAngle) {
            return;
        }
        const auto label = extract_attached_label(sent, subj);
        if (!label.has_value()) {
            return;
        }
        const auto info = problem.vertices.classify_angle_label(*label);
        if (!info.has_value() || info->kind != VertexAngleKind::VertexAngle) {
            return;
        }
        if (prop == GeometryProperty::AcuteAngle && value < 90.0) {
            problem.acute_vertex_parity = info->parity;
        } else if (prop == GeometryProperty::ObtuseAngle && value > 90.0) {
            problem.acute_vertex_parity = (info->parity + 1) % 2;
        }
    }

    void emit_single_span_fact(SentenceExtractionContext& ctx,
                               const NumberSpan& span,
                               const ConlluToken& effective) {
        if (is_two_letter_segment(effective)) {
            if (ctx.problem.vertices.valid()) {
                if (ctx.problem.vertices.is_side(effective.form)) {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::Side, span.normalized_value});
                    return;
                }
                if (ctx.problem.vertices.diagonal_endpoint_parity(effective.form).has_value()) {
                    ctx.pending_diags.push_back(PendingLabeledDiag{span.normalized_value, effective.form});
                    return;
                }
            }
            if (ctx.problem.figure == FigureKind::RhombusInRectangle && ctx.rect_vertices.valid()) {
                if (const auto sp = ctx.rect_vertices.side_pair_id(effective.form); sp.has_value()) {
                    if (ctx.rect_host_side_pair.has_value()) {
                        const auto prop = (*sp == *ctx.rect_host_side_pair)
                            ? GeometryProperty::RectHostSide
                            : GeometryProperty::RectOtherSide;
                        ctx.problem.facts.push_back(Fact{prop, span.normalized_value});
                    }
                    return;
                }
                if (ctx.rect_vertices.diagonal_endpoint_parity(effective.form).has_value()) {
                    ctx.problem.facts.push_back(Fact{GeometryProperty::RectDiag, span.normalized_value});
                }
            }
            return;
        }

        if (is_angle_lemma(effective.lemma) && ctx.problem.vertices.valid()) {
            if (const auto label = extract_attached_label(ctx.sent, effective); label.has_value()) {
                if (const auto info = ctx.problem.vertices.classify_angle_label(*label); info.has_value()) {
                    if (info->kind == VertexAngleKind::HalfVertexAngle) {
                        const bool is_acute_half = span.normalized_value <= 45.0;
                        const auto half_prop = is_acute_half
                            ? GeometryProperty::DiagSideAcuteAngle
                            : GeometryProperty::DiagSideObtuseAngle;
                        ctx.problem.facts.push_back(Fact{half_prop, span.normalized_value});
                        if (span.normalized_value < 45.0) {
                            ctx.problem.acute_vertex_parity = info->parity;
                        } else if (span.normalized_value > 45.0) {
                            ctx.problem.acute_vertex_parity = (info->parity + 1) % 2;
                        }
                        return;
                    }
                } else if (ctx.problem.figure == FigureKind::RhombusInRectangle && ctx.rect_vertices.valid()) {
                    const auto rect_angle = ctx.rect_vertices.classify_angle_label(*label);
                    if (rect_angle.has_value()
                        && rect_angle->kind == VertexAngleKind::HalfVertexAngle
                        && rect_angle->side_pair.has_value()
                        && ctx.rect_host_side_pair.has_value()) {
                        const double phi = (*rect_angle->side_pair == *ctx.rect_host_side_pair)
                            ? span.normalized_value
                            : (90.0 - span.normalized_value);
                        ctx.problem.facts.push_back(Fact{GeometryProperty::RectDiagHostAngle, phi});
                    }
                    return;
                }
            }
        }

        const auto prop = classify_geometric_noun(ctx.sent, effective, span.normalized_value);
        if (!prop.has_value()) {
            return;
        }

        if (*prop == GeometryProperty::DiagKnown && ctx.problem.vertices.valid()) {
            if (const auto label = extract_attached_label(ctx.sent, effective);
                label.has_value() && ctx.problem.vertices.diagonal_endpoint_parity(*label).has_value()) {
                ctx.pending_diags.push_back(PendingLabeledDiag{span.normalized_value, *label});
                return;
            }
        }

        record_vertex_parity_if_present(ctx.problem, ctx.sent, effective, *prop, span.normalized_value);
        ctx.problem.facts.push_back(Fact{*prop, span.normalized_value});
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
            const ConlluToken* subj = find_subject_for_anchor(ctx.sent, primary, ctx.excluded_target_id);
            if (subj == nullptr) continue;

            if (idxs.size() == 2 && is_diagonal_lemma(subj->lemma)) {
                const double v1 = ctx.numbers[idxs[0]].normalized_value;
                const double v2 = ctx.numbers[idxs[1]].normalized_value;
                ctx.problem.facts.push_back(Fact{GeometryProperty::DiagShort, std::min(v1, v2)});
                ctx.problem.facts.push_back(Fact{GeometryProperty::DiagLong, std::max(v1, v2)});
                continue;
            }
            if (idxs.size() == 2 && is_angle_lemma(subj->lemma)) {
                const double v1 = ctx.numbers[idxs[0]].normalized_value;
                const double v2 = ctx.numbers[idxs[1]].normalized_value;
                ctx.problem.facts.push_back(Fact{GeometryProperty::AcuteAngle, std::min(v1, v2)});
                ctx.problem.facts.push_back(Fact{GeometryProperty::ObtuseAngle, std::max(v1, v2)});
                continue;
            }

            for (std::size_t idx : idxs) {
                const auto& span = ctx.numbers[idx];
                const ConlluToken* local_subj = find_subject_for_anchor(ctx.sent, span, ctx.excluded_target_id);
                const ConlluToken* effective = local_subj != nullptr ? local_subj : subj;
                emit_single_span_fact(ctx, span, *effective);
            }
        }
    }

    constexpr auto kSentenceRules = std::to_array<SentenceExtractionRule>({
        apply_ratio_rule,
        apply_multiplier_rule,
        apply_angle_diff_rule,
        apply_sum_diff_rule,
        apply_diag_side_angle_rule,
        apply_dependency_binding_rule,
    });
}

std::expected<ExtractedProblem, std::string>
Extractor::extract(const AnalysisResult& analysis) const {
    ExtractedProblem problem;
    problem.figure = FigureKind::Rhombus;
    problem.vertices = analysis.vertices;
    if (analysis.rectangle_vertices.valid()
        && analysis.vertices.valid()
        && analysis.rectangle_vertices.shares_opposite_vertices_with(analysis.vertices)) {
        problem.figure = FigureKind::RhombusInRectangle;
    }
    std::vector<PendingLabeledDiag> pending_diags;

    for (std::size_t s_idx = 0; s_idx < analysis.document.sentences.size(); ++s_idx) {
        const auto& sent = analysis.document.sentences[s_idx];

        if (problem.figure == FigureKind::Rhombus) {
            for (const auto& fig : figure_descriptors()) {
                if (!fig.trigger_lemma.empty() && fig.kind != FigureKind::Rhombus
                    && sent.contains_lemma(fig.trigger_lemma)) {
                    problem.figure = fig.kind;
                }
            }
        }

        const int excluded_target_id = s_idx < analysis.query_target_token_ids.size()
            ? analysis.query_target_token_ids[s_idx]
            : 0;

        auto numbers = scan_numbers(sent);
        const bool has_angle = std::ranges::any_of(sent.tokens, [](const ConlluToken& t) {
            return is_angle_lemma(t.lemma);
        });
        SentenceExtractionContext ctx{
            .sent = sent,
            .numbers = numbers,
            .problem = problem,
            .pending_diags = pending_diags,
            .rect_vertices = analysis.rectangle_vertices,
            .rect_host_side_pair = analysis.rect_host_side_pair,
            .excluded_target_id = excluded_target_id,
            .has_diag = sentence_contains_diag(sent),
            .has_angle = has_angle,
            .has_side = sent.contains_lemma("сторона"),
            .has_comp = sentence_has_comparison(sent),
        };

        for (const auto rule : kSentenceRules) {
            rule(ctx);
        }
    }

    if (!pending_diags.empty()) {
        if (problem.acute_vertex_parity.has_value()) {
            for (const auto& item : pending_diags) {
                const auto parity = problem.vertices.diagonal_endpoint_parity(item.label);
                const auto prop = (parity.has_value() && *parity == *problem.acute_vertex_parity)
                    ? GeometryProperty::DiagLong
                    : GeometryProperty::DiagShort;
                problem.facts.push_back(Fact{prop, item.value});
            }
        } else if (pending_diags.size() == 2) {
            const double v1 = pending_diags[0].value;
            const double v2 = pending_diags[1].value;
            problem.facts.push_back(Fact{GeometryProperty::DiagShort, std::min(v1, v2)});
            problem.facts.push_back(Fact{GeometryProperty::DiagLong, std::max(v1, v2)});
        } else {
            for (const auto& item : pending_diags) {
                problem.facts.push_back(Fact{GeometryProperty::DiagKnown, item.value});
            }
        }
    }

    if (problem.facts.empty() && problem.figure != FigureKind::Square) {
        return std::unexpected(std::string("Не вдалося виділити жодної умови задачі з тексту"));
    }
    return problem;
}
