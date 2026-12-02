/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#pragma once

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
    OpenAngle180,
    NonNegativeAngleDiff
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
};

struct QueryTarget final {
    GeometryProperty property{GeometryProperty::Area};
};

struct Solution final {
    double value{};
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
