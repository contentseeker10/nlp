/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

#include <array>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

enum class FigureKind {
    PlanarFigure,
    Parallelogram,
    Rhombus,
    Square
};

enum class GeometryProperty {
    Side,
    Perimeter,
    Area,
    AcuteAngle,
    ObtuseAngle,
    DiagLong,
    DiagShort,
    DiagKnown,
    DiagOther,
    DiagSum,
    DiagDiff,
    Height,
    Inradius,
    Indiameter,
    Midline,
    DiagSideAcuteAngle,
    DiagSideObtuseAngle,
    DiagRatio,
    AngleRatio,
    AngleDiff
};

enum class ValueDomain {
    PositiveScalar,
    NonNegativeScalar,
    OpenAngle180,
    NonNegativeAngleDiff
};

struct RhombusVertices final {
    std::array<char, 4> order{'\0', '\0', '\0', '\0'};

    [[nodiscard]] bool valid() const noexcept {
        return order[0] != '\0';
    }

    [[nodiscard]] std::optional<int> index_of(char v) const noexcept {
        for (int i = 0; i < 4; ++i) {
            if (order[static_cast<std::size_t>(i)] == v) {
                return i;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] bool is_side(std::string_view seg) const noexcept {
        if (!valid() || seg.size() != 2) {
            return false;
        }
        const auto i = index_of(seg[0]);
        const auto j = index_of(seg[1]);
        if (!i.has_value() || !j.has_value() || *i == *j) {
            return false;
        }
        const int diff = (*i - *j + 4) % 4;
        return diff == 1 || diff == 3;
    }

    [[nodiscard]] std::optional<int> diagonal_endpoint_parity(std::string_view seg) const noexcept {
        if (!valid() || seg.size() != 2) {
            return std::nullopt;
        }
        const auto i = index_of(seg[0]);
        const auto j = index_of(seg[1]);
        if (!i.has_value() || !j.has_value() || *i == *j) {
            return std::nullopt;
        }
        if (((*i - *j + 4) % 4) == 2) {
            return *i % 2;
        }
        return std::nullopt;
    }
};

struct PropertyDescriptor final {
    GeometryProperty property{};
    std::string_view name_uk;
    std::string_view unit;
    ValueDomain domain{ValueDomain::PositiveScalar};
    std::string_view primary_lemma{};
    std::string_view required_modifier{};
};

struct FigureDescriptor final {
    FigureKind kind{};
    std::string_view name_uk;
    std::string_view trigger_lemma{};
};

[[nodiscard]] std::span<const PropertyDescriptor> property_descriptors() noexcept;
[[nodiscard]] const PropertyDescriptor& describe_property(GeometryProperty prop) noexcept;
[[nodiscard]] std::span<const FigureDescriptor> figure_descriptors() noexcept;
[[nodiscard]] std::string_view property_name_uk(GeometryProperty prop) noexcept;
[[nodiscard]] std::string_view property_unit(GeometryProperty prop) noexcept;
[[nodiscard]] std::string_view figure_name_uk(FigureKind kind) noexcept;

struct Fact final {
    GeometryProperty property{};
    double value{};
};

struct ExtractedProblem final {
    FigureKind figure{FigureKind::Rhombus};
    std::vector<Fact> facts{};
    RhombusVertices vertices{};
    std::optional<int> acute_vertex_parity{};
};

struct QueryTarget final {
    GeometryProperty property{GeometryProperty::Area};
    bool is_plural{false};
    std::string label{};
};

struct Solution final {
    double value{};
    std::optional<double> secondary_value{};
    std::string unit{};
    std::vector<std::string> steps{};
};

using PropertyMap = std::unordered_map<GeometryProperty, double>;

struct InferenceRule final {
    std::string_view description;
    std::vector<GeometryProperty> inputs;
    GeometryProperty output{};
    std::function<std::optional<double>(const PropertyMap&)> compute;
};

struct ConceptNode final {
    FigureKind kind{};
    std::string_view name;
    std::optional<FigureKind> parent{};
    std::vector<InferenceRule> rules{};
};

class PlanimetryOntology final {
public:
    PlanimetryOntology();

    [[nodiscard]] std::vector<InferenceRule> collect_rules_for(FigureKind kind) const;
    [[nodiscard]] const ConceptNode* find_concept(FigureKind kind) const noexcept;

private:
    std::vector<ConceptNode> _concepts;
};

class Solver final {
public:
    Solver() = default;

    [[nodiscard]] std::expected<Solution, std::string>
    solve(const ExtractedProblem& problem, QueryTarget target) const;

    [[nodiscard]] const PlanimetryOntology& ontology() const noexcept { return _ontology; }

private:
    PlanimetryOntology _ontology{};
};
