/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include "core/pymanager.hpp"
#include "modules/solver/solver.hpp"

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct ConlluToken final {
    int id{};
    std::string form;
    std::string form_lower;
    std::string lemma; // Normalized to lowercase UTF-8 by parse_conllu().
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
[[nodiscard]] bool is_geometric_noun_lemma(std::string_view lower_lemma) noexcept;
[[nodiscard]] std::optional<GeometryProperty>
classify_geometric_noun(const ConlluSentence& sent,
                        const ConlluToken& noun,
                        std::optional<double> numeric_value = std::nullopt);

class IUdpipeClient {
public:
    virtual ~IUdpipeClient() = default;

    [[nodiscard]] virtual std::expected<std::string, std::string>
    parse_to_conllu(std::string_view text) = 0;
};

class PyUdpipeClient final : public IUdpipeClient {
public:
    explicit PyUdpipeClient(PyManager& py) noexcept : _py{py} {}

    [[nodiscard]] std::expected<std::string, std::string>
    parse_to_conllu(std::string_view text) override;

private:
    PyManager& _py;
};

struct AnalysisResult final {
    ConlluDocument document;
    std::vector<bool> is_query_sentence;
    QueryTarget target{};
};

class Analyzer final {
public:
    explicit Analyzer(IUdpipeClient& client) noexcept : _client{client} {}

    [[nodiscard]] std::expected<AnalysisResult, std::string>
    analyze(std::string_view prepared_text) const;

    [[nodiscard]] static std::expected<AnalysisResult, std::string>
    analyze_conllu(std::string_view raw_conllu);

private:
    IUdpipeClient& _client;
};
