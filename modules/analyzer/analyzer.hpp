/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include "core/pymanager.hpp"
#include "modules/solver/solver.hpp"

#include <concepts>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct ConlluToken final {
    int id{};
    std::string form;
    std::string form_lower;
    std::string lemma;
    std::string upos;
    std::string feats;
    int head{};
    std::string deprel;
    std::string misc;
};

struct ConlluSentence final {
    std::string text;
    std::vector<ConlluToken> tokens;

    [[nodiscard]] const ConlluToken* find_by_id(int id) const noexcept;
    [[nodiscard]] std::vector<const ConlluToken*> children_of(int id) const;
    [[nodiscard]] bool contains_lemma(std::string_view lower_lemma) const noexcept;
    [[nodiscard]] bool has_child_lemma(int head_id,
                                       std::string_view m1,
                                       std::string_view m2 = {}) const noexcept;
};

struct ConlluDocument final {
    std::vector<ConlluSentence> sentences;
};

[[nodiscard]] std::expected<ConlluDocument, std::string>
parse_conllu(std::string_view raw_conllu);

[[nodiscard]] bool is_diagonal_lemma(std::string_view lower_lemma) noexcept;
[[nodiscard]] bool is_angle_lemma(std::string_view lower_lemma) noexcept;
[[nodiscard]] bool is_geometric_noun_lemma(std::string_view lower_lemma) noexcept;
[[nodiscard]] std::optional<std::string>
extract_attached_label(const ConlluSentence& sent, const ConlluToken& tok);
[[nodiscard]] std::optional<GeometryProperty>
classify_geometric_noun(const ConlluSentence& sent,
                        const ConlluToken& noun,
                        std::optional<double> numeric_value = std::nullopt);

template <typename T>
concept UdpipeClient = requires(T& client, std::string_view text) {
    { client.parse_to_conllu(text) } -> std::same_as<std::expected<std::string, std::string>>;
};

class PyUdpipeClient final {
public:
    explicit PyUdpipeClient(PyManager& py) noexcept : _py{py} {}

    [[nodiscard]] std::expected<std::string, std::string>
    parse_to_conllu(std::string_view text);

private:
    PyManager& _py;
};

static_assert(UdpipeClient<PyUdpipeClient>);

struct AnalysisResult final {
    ConlluDocument document;
    std::vector<bool> is_query_sentence;
    std::vector<int> query_target_token_ids;
    QueryTarget target{};
    RhombusVertices vertices{};
    RhombusVertices rectangle_vertices{};
    std::optional<int> rect_host_side_pair{};
};

[[nodiscard]] std::expected<AnalysisResult, std::string>
analyze_conllu(std::string_view raw_conllu);

template <UdpipeClient Client>
class Analyzer final {
public:
    explicit Analyzer(Client& client) noexcept : _client{client} {}

    [[nodiscard]] std::expected<AnalysisResult, std::string>
    analyze(std::string_view prepared_text) const {
        auto conllu = _client.parse_to_conllu(prepared_text);
        if (!conllu) {
            return std::unexpected(conllu.error());
        }
        return analyze_conllu(*conllu);
    }

private:
    Client& _client;
};
