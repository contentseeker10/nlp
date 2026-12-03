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
    Square,
    RhombusInRectangle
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
    AngleDiff,
    RectHostSide,
    RectOtherSide,
    RectDiag,
    RectDiagHostAngle
};

enum class ValueDomain {
    PositiveScalar,
    NonNegativeScalar,
    OpenAngle180,
    NonNegativeAngleDiff
};

enum class VertexAngleKind {
    VertexAngle,
    HalfVertexAngle
};

struct AngleLabelInfo final {
    int parity{};
    VertexAngleKind kind{VertexAngleKind::VertexAngle};
    std::optional<int> side_pair{};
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

    [[nodiscard]] std::optional<int> side_pair_id(std::string_view seg) const noexcept {
        if (!valid() || seg.size() != 2) {
            return std::nullopt;
        }
        const auto i = index_of(seg[0]);
        const auto j = index_of(seg[1]);
        if (!i.has_value() || !j.has_value() || *i == *j) {
            return std::nullopt;
        }
        const int diff = (*i - *j + 4) % 4;
        if (diff != 1 && diff != 3) {
            return std::nullopt;
        }
        if ((*i == 0 && *j == 1) || (*i == 1 && *j == 0)
            || (*i == 2 && *j == 3) || (*i == 3 && *j == 2)) {
            return 0;
        }
        return 1;
    }

    [[nodiscard]] std::optional<AngleLabelInfo> classify_angle_label(std::string_view label) const noexcept {
        if (!valid()) {
            return std::nullopt;
        }
        if (label.size() == 1) {
            if (const auto idx = index_of(label[0]); idx.has_value()) {
                return AngleLabelInfo{*idx % 2, VertexAngleKind::VertexAngle, std::nullopt};
            }
            return std::nullopt;
        }
        if (label.size() == 3) {
            const auto v = index_of(label[1]);
            const auto a = index_of(label[0]);
            const auto b = index_of(label[2]);
            if (!v.has_value() || !a.has_value() || !b.has_value()
                || *a == *v || *b == *v || *a == *b) {
                return std::nullopt;
            }
            const std::array<char, 2> r1{label[1], label[0]};
            const std::array<char, 2> r2{label[1], label[2]};
            const std::string_view ray1(r1.data(), 2);
            const std::string_view ray2(r2.data(), 2);

            const auto s1 = side_pair_id(ray1);
            const auto s2 = side_pair_id(ray2);
            const auto d1 = diagonal_endpoint_parity(ray1);
            const auto d2 = diagonal_endpoint_parity(ray2);

            if (s1.has_value() && s2.has_value()) {
                return AngleLabelInfo{*v % 2, VertexAngleKind::VertexAngle, std::nullopt};
            }
            if (s1.has_value() && d2.has_value()) {
                return AngleLabelInfo{*v % 2, VertexAngleKind::HalfVertexAngle, *s1};
            }
            if (d1.has_value() && s2.has_value()) {
                return AngleLabelInfo{*v % 2, VertexAngleKind::HalfVertexAngle, *s2};
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] bool shares_opposite_vertices_with(const RhombusVertices& other) const noexcept {
        if (!valid() || !other.valid()) {
            return false;
        }
        for (int k = 0; k < 2; ++k) {
            const std::array<char, 2> pair{
                order[static_cast<std::size_t>(k)],
                order[static_cast<std::size_t>(k + 2)]
            };
            if (other.diagonal_endpoint_parity(std::string_view(pair.data(), 2)).has_value()) {
                return true;
            }
        }
        return false;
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
