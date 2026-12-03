/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "analyzer.hpp"

#include "core/utils.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <ranges>
#include <utility>

namespace
{
    constexpr auto kQueryVerbs = std::to_array<std::string_view>({
        "знайти", "знаходити", "обчислити", "обчислювати",
        "визначити", "визначати", "розрахувати", "розраховувати", "порахувати"
    });

    constexpr auto kInterrogatives = std::to_array<std::string_view>({
        "чому", "який", "яка", "яке", "які", "скільки"
    });

    [[nodiscard]] bool is_uppercase_ascii_label(std::string_view form,
                                                std::size_t min_len,
                                                std::size_t max_len) noexcept {
        if (form.size() < min_len || form.size() > max_len) {
            return false;
        }
        return std::ranges::all_of(form, [](unsigned char ch) {
            return ch >= 'A' && ch <= 'Z';
        });
    }

    [[nodiscard]] bool is_plural_countable_target(const ConlluToken& tok) noexcept {
        return (is_angle_lemma(tok.lemma) || is_diagonal_lemma(tok.lemma))
            && tok.feats.find("Number=Plur") != std::string::npos;
    }

    [[nodiscard]] std::optional<RhombusVertices> detect_rhombus_vertices(const ConlluDocument& doc) noexcept {
        for (const auto& sent : doc.sentences) {
            for (const auto& tok : sent.tokens) {
                if (!is_uppercase_ascii_label(tok.form, 4, 4)) {
                    continue;
                }
                const char a = tok.form[0];
                const char b = tok.form[1];
                const char c = tok.form[2];
                const char d = tok.form[3];
                if (a != b && a != c && a != d && b != c && b != d && c != d) {
                    return RhombusVertices{{a, b, c, d}};
                }
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] bool has_diag_and_side_relation(const ConlluSentence& sent,
                                                   const ConlluToken& noun) noexcept {
        bool has_diag = false;
        bool has_side = false;
        for (const auto* child : sent.children_of(noun.id)) {
            if (is_diagonal_lemma(child->lemma)) has_diag = true;
            if (child->lemma == "сторона") has_side = true;
            for (const auto* grand : sent.children_of(child->id)) {
                if (is_diagonal_lemma(grand->lemma)) has_diag = true;
                if (grand->lemma == "сторона") has_side = true;
            }
        }
        if (has_diag && has_side) {
            return true;
        }

        const bool any_diag = std::ranges::any_of(sent.tokens, [](const ConlluToken& t) {
            return is_diagonal_lemma(t.lemma);
        });
        return any_diag && sent.contains_lemma("сторона")
            && (sent.contains_lemma("між") || sent.contains_lemma("утворювати"));
    }

    struct ModifierRule final {
        std::string_view mod_a;
        std::string_view mod_b;
        GeometryProperty property;
    };

    constexpr auto kDiagonalModifierRules = std::to_array<ModifierRule>({
        {"більший", "довший",   GeometryProperty::DiagLong},
        {"менший",  "коротший", GeometryProperty::DiagShort},
        {"другий",  "інший",    GeometryProperty::DiagOther},
    });

    constexpr auto kAngleModifierRules = std::to_array<ModifierRule>({
        {"тупий",   "більший", GeometryProperty::ObtuseAngle},
        {"гострий", "менший",  GeometryProperty::AcuteAngle},
    });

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
        return std::ranges::contains(kQueryVerbs, lemma);
    }

    [[nodiscard]] bool is_interrogative_token(const ConlluToken& tok) noexcept {
        return tok.feats.find("PronType=Int") != std::string::npos
            || std::ranges::contains(kInterrogatives, tok.lemma);
    }

    [[nodiscard]] bool is_query_sentence_impl(const ConlluSentence& sent) noexcept {
        if (sent.tokens.empty()) return false;
        if (sent.tokens.back().form == "?") return true;

        for (const auto& tok : sent.tokens) {
            if (is_query_verb_lemma(tok.lemma) || is_interrogative_token(tok)) {
                return true;
            }
        }
        return false;
    }

    struct ExtractedTargetInfo final {
        QueryTarget target{};
        int token_id{};
    };

    [[nodiscard]] std::optional<ExtractedTargetInfo> extract_target_from_sentence(const ConlluSentence& sent) {
        auto build_target = [&sent](const ConlluToken& tok, GeometryProperty prop) {
            return ExtractedTargetInfo{
                QueryTarget{
                    .property = prop,
                    .is_plural = is_plural_countable_target(tok),
                    .label = extract_attached_label(sent, tok).value_or("")
                },
                tok.id
            };
        };

        for (const auto& tok : sent.tokens) {
            if (!is_query_verb_lemma(tok.lemma)) {
                continue;
            }
            for (const auto* child : sent.children_of(tok.id)) {
                if (child->deprel == "obj" || child->deprel == "nsubj" || child->deprel == "obl") {
                    if (child->lemma == "сума" || child->lemma == "різниця") {
                        for (const auto* inner : sent.children_of(child->id)) {
                            if (inner->deprel == "nmod" && is_diagonal_lemma(inner->lemma)) {
                                const auto prop = (child->lemma == "сума")
                                    ? GeometryProperty::DiagSum
                                    : GeometryProperty::DiagDiff;
                                return ExtractedTargetInfo{QueryTarget{prop, false, ""}, child->id};
                            }
                            if (inner->deprel == "nmod" && is_angle_lemma(inner->lemma) && child->lemma == "різниця") {
                                return ExtractedTargetInfo{QueryTarget{GeometryProperty::AngleDiff, false, ""}, child->id};
                            }
                        }
                    }
                    if (auto prop = classify_geometric_noun(sent, *child)) {
                        return build_target(*child, *prop);
                    }
                    if (is_uppercase_ascii_label(child->form, 2, 2)) {
                        return ExtractedTargetInfo{
                            QueryTarget{GeometryProperty::DiagKnown, false, child->form},
                            child->id
                        };
                    }
                }
            }
        }

        for (const auto& tok : sent.tokens) {
            if (tok.deprel == "nsubj" || tok.deprel == "obj") {
                if (auto prop = classify_geometric_noun(sent, tok)) {
                    return build_target(tok, *prop);
                }
            }
        }

        for (const auto& tok : sent.tokens) {
            if (auto prop = classify_geometric_noun(sent, tok)) {
                return build_target(tok, *prop);
            }
        }

        return std::nullopt;
    }

    void merge_split_decimals(ConlluSentence& sent) {
        std::vector<ConlluToken> merged;
        merged.reserve(sent.tokens.size());

        const std::size_t n = sent.tokens.size();
        for (std::size_t i = 0; i < n; ++i) {
            if (i + 2 < n
                && (sent.tokens[i].upos == "NUM" || is_ascii_digits(sent.tokens[i].form))
                && is_ascii_digits(sent.tokens[i].form)
                && sent.tokens[i + 1].form == "."
                && is_ascii_digits(sent.tokens[i + 2].form)) {
                ConlluToken joined = sent.tokens[i];
                const int dot_id = sent.tokens[i + 1].id;
                const int frac_id = sent.tokens[i + 2].id;

                joined.form = sent.tokens[i].form + "." + sent.tokens[i + 2].form;
                joined.form_lower = joined.form;
                joined.lemma = joined.form;
                joined.misc = sent.tokens[i + 2].misc;
                merged.push_back(std::move(joined));

                for (std::size_t j = i + 3; j < n; ++j) {
                    if (sent.tokens[j].head == dot_id || sent.tokens[j].head == frac_id) {
                        sent.tokens[j].head = sent.tokens[i].id;
                    }
                }
                i += 2;
                continue;
            }
            merged.push_back(std::move(sent.tokens[i]));
        }

        sent.tokens = std::move(merged);
    }
}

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

bool ConlluSentence::contains_lemma(std::string_view lower_lemma) const noexcept {
    for (const auto& tok : tokens) {
        if (tok.lemma == lower_lemma) {
            return true;
        }
    }
    return false;
}

bool ConlluSentence::has_child_lemma(int head_id,
                                     std::string_view m1,
                                     std::string_view m2) const noexcept {
    for (const auto& tok : tokens) {
        if (tok.head == head_id && (tok.lemma == m1 || (!m2.empty() && tok.lemma == m2))) {
            return true;
        }
    }
    return false;
}

bool is_diagonal_lemma(std::string_view lower_lemma) noexcept {
    return lower_lemma.starts_with("діагонал") || lower_lemma == "бісектриса";
}

bool is_angle_lemma(std::string_view lower_lemma) noexcept {
    return lower_lemma == "кут" || lower_lemma == "\xE2\x88\xA0";
}

bool is_geometric_noun_lemma(std::string_view lower_lemma) noexcept {
    if (lower_lemma.empty()) return false;
    if (is_diagonal_lemma(lower_lemma) || is_angle_lemma(lower_lemma)) {
        return true;
    }
    for (const auto& desc : property_descriptors()) {
        if (!desc.primary_lemma.empty() && desc.primary_lemma == lower_lemma) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> extract_attached_label(const ConlluSentence& sent, const ConlluToken& tok) {
    if (is_uppercase_ascii_label(tok.form, 1, 3)) {
        return tok.form;
    }
    for (const auto* child : sent.children_of(tok.id)) {
        if ((child->deprel == "flat:title" || child->deprel == "flat"
             || child->deprel == "nmod" || child->deprel == "appos")
            && is_uppercase_ascii_label(child->form, 1, 3)) {
            return child->form;
        }
    }
    for (std::size_t i = 0; i + 1 < sent.tokens.size(); ++i) {
        if (sent.tokens[i].id == tok.id
            && is_uppercase_ascii_label(sent.tokens[i + 1].form, 1, 3)) {
            return sent.tokens[i + 1].form;
        }
    }
    return std::nullopt;
}

std::optional<GeometryProperty>
classify_geometric_noun(const ConlluSentence& sent,
                        const ConlluToken& noun,
                        std::optional<double> numeric_value) {
    const std::string_view lemma = noun.lemma;

    for (const auto& desc : property_descriptors()) {
        if (desc.primary_lemma.empty() || desc.primary_lemma != lemma) {
            continue;
        }
        if (desc.required_modifier.empty()
            || sent.has_child_lemma(noun.id, desc.required_modifier)
            || sent.contains_lemma(desc.required_modifier)) {
            return desc.property;
        }
    }

    if (is_diagonal_lemma(lemma)) {
        for (const auto& rule : kDiagonalModifierRules) {
            if (sent.has_child_lemma(noun.id, rule.mod_a, rule.mod_b)) {
                return rule.property;
            }
        }
        return numeric_value.has_value() ? GeometryProperty::DiagKnown : GeometryProperty::DiagOther;
    }

    if (is_angle_lemma(lemma)) {
        if (!numeric_value.has_value() && has_diag_and_side_relation(sent, noun)) {
            return GeometryProperty::DiagSideAcuteAngle;
        }
        for (const auto& rule : kAngleModifierRules) {
            if (sent.has_child_lemma(noun.id, rule.mod_a, rule.mod_b)) {
                return rule.property;
            }
        }
        if (numeric_value.has_value() && *numeric_value > 90.0) {
            return GeometryProperty::ObtuseAngle;
        }
        return GeometryProperty::AcuteAngle;
    }

    return std::nullopt;
}

std::expected<ConlluDocument, std::string> parse_conllu(std::string_view raw_conllu) {
    ConlluDocument doc;
    ConlluSentence current;

    auto flush_sentence = [&doc, &current]() {
        if (!current.tokens.empty()) {
            merge_split_decimals(current);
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
            .form_lower = to_lower_utf8(cols[1]),
            .lemma = to_lower_utf8(cols[2]),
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

std::expected<AnalysisResult, std::string> analyze_conllu(std::string_view raw_conllu) {
    auto doc = parse_conllu(raw_conllu);
    if (!doc) {
        return std::unexpected(doc.error());
    }

    AnalysisResult result;
    result.document = std::move(*doc);
    result.is_query_sentence.resize(result.document.sentences.size(), false);
    result.query_target_token_ids.resize(result.document.sentences.size(), 0);
    if (const auto verts = detect_rhombus_vertices(result.document); verts.has_value()) {
        result.vertices = *verts;
    }

    std::optional<ExtractedTargetInfo> found_target;
    for (std::size_t i = 0; i < result.document.sentences.size(); ++i) {
        const auto& sent = result.document.sentences[i];
        const bool is_query = is_query_sentence_impl(sent);
        result.is_query_sentence[i] = is_query;
        if (is_query) {
            if (auto info = extract_target_from_sentence(sent)) {
                result.query_target_token_ids[i] = info->token_id;
                found_target = std::move(*info);
            }
        }
    }

    if (!found_target.has_value()) {
        for (std::size_t i = result.document.sentences.size(); i > 0; --i) {
            const std::size_t idx = i - 1;
            if (auto info = extract_target_from_sentence(result.document.sentences[idx])) {
                result.query_target_token_ids[idx] = info->token_id;
                found_target = std::move(*info);
                break;
            }
        }
    }

    if (!found_target.has_value()) {
        return std::unexpected(std::string("Не вдалося визначити шукану величину в запиті задачі"));
    }

    result.target = std::move(found_target->target);
    return result;
}
