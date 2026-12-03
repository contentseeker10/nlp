/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "solver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <utility>

namespace
{
    constexpr double kEps = 1e-6;
    constexpr double kConsistencyRelTol = 1e-3;
    constexpr double kDegToRad = std::numbers::pi / 180.0;
    constexpr double kRadToDeg = 180.0 / std::numbers::pi;

    constexpr auto kPropertyDescriptors = std::to_array<PropertyDescriptor>({
        {GeometryProperty::Side,                "сторона",                                 "см",  ValueDomain::PositiveScalar,      "сторона",  ""},
        {GeometryProperty::Perimeter,           "периметр",                                "см",  ValueDomain::PositiveScalar,      "периметр", ""},
        {GeometryProperty::Area,                "площа",                                   "см²", ValueDomain::PositiveScalar,      "площа",    ""},
        {GeometryProperty::AcuteAngle,          "гострий кут",                             "°",   ValueDomain::OpenAngle180,        "",         ""},
        {GeometryProperty::ObtuseAngle,         "тупий кут",                               "°",   ValueDomain::OpenAngle180,        "",         ""},
        {GeometryProperty::DiagLong,            "більша діагональ",                        "см",  ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::DiagShort,           "менша діагональ",                         "см",  ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::DiagKnown,           "діагональ",                               "см",  ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::DiagOther,           "друга діагональ",                         "см",  ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::DiagSum,             "сума діагоналей",                         "см",  ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::DiagDiff,            "різниця діагоналей",                      "см",  ValueDomain::NonNegativeScalar,   "",         ""},
        {GeometryProperty::Height,              "висота",                                  "см",  ValueDomain::PositiveScalar,      "висота",   ""},
        {GeometryProperty::Inradius,            "радіус вписаного кола",                   "см",  ValueDomain::PositiveScalar,      "радіус",   ""},
        {GeometryProperty::Indiameter,          "діаметр вписаного кола",                  "см",  ValueDomain::PositiveScalar,      "діаметр",  ""},
        {GeometryProperty::Midline,             "середня лінія",                           "см",  ValueDomain::PositiveScalar,      "лінія",    "середній"},
        {GeometryProperty::DiagSideAcuteAngle,  "кут між діагоналлю і стороною",           "°",   ValueDomain::OpenAngle180,        "",         ""},
        {GeometryProperty::DiagSideObtuseAngle, "кут між діагоналлю і стороною (тупий)",   "°",   ValueDomain::OpenAngle180,        "",         ""},
        {GeometryProperty::DiagRatio,           "відношення діагоналей",                   "",    ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::AngleRatio,          "відношення кутів",                        "",    ValueDomain::PositiveScalar,      "",         ""},
        {GeometryProperty::AngleDiff,           "різниця кутів",                           "°",   ValueDomain::NonNegativeAngleDiff,"",         ""},
        {GeometryProperty::RectHostSide,        "сторона прямокутника (з вершинами ромба)", "см", ValueDomain::PositiveScalar,     "",         ""},
        {GeometryProperty::RectOtherSide,       "сусідня сторона прямокутника",             "см", ValueDomain::PositiveScalar,     "",         ""},
        {GeometryProperty::RectDiag,            "діагональ прямокутника",                   "см", ValueDomain::PositiveScalar,     "",         ""},
        {GeometryProperty::RectDiagHostAngle,   "кут діагоналі прямокутника зі стороною",   "°",  ValueDomain::OpenAngle180,       "",         ""},
    });

    constexpr PropertyDescriptor kUnknownPropertyDescriptor{
        GeometryProperty::Side, "невідома величина", "", ValueDomain::PositiveScalar, "", ""
    };

    constexpr auto kFigureDescriptors = std::to_array<FigureDescriptor>({
        {FigureKind::PlanarFigure,       "Планіметрична фігура",          ""},
        {FigureKind::Parallelogram,      "Паралелограм",                  "паралелограм"},
        {FigureKind::Rhombus,            "Ромб",                          "ромб"},
        {FigureKind::Square,             "Квадрат",                       "квадрат"},
        {FigureKind::RhombusInRectangle, "Ромб, вписаний у прямокутник",  ""},
    });

    [[nodiscard]] constexpr double to_rad(double deg) noexcept {
        return deg * kDegToRad;
    }

    [[nodiscard]] constexpr double to_deg(double rad) noexcept {
        return rad * kRadToDeg;
    }

    [[nodiscard]] bool approx_equal(double a, double b) noexcept {
        const double scale = std::max(1.0, std::max(std::abs(a), std::abs(b)));
        return std::abs(a - b) <= kConsistencyRelTol * scale;
    }

    [[nodiscard]] std::expected<void, std::string> validate_fact(const Fact& fact) {
        const auto& desc = describe_property(fact.property);
        if (!std::isfinite(fact.value)) {
            return std::unexpected(std::format(
                "Некоректне числове значення для властивості '{}'", desc.name_uk));
        }

        switch (desc.domain) {
            case ValueDomain::NonNegativeAngleDiff:
                if (fact.value < 0.0 || fact.value >= 180.0) {
                    return std::unexpected(std::format(
                        "Різниця кутів ({}) повинна бути в межах [0; 180)", fact.value));
                }
                return {};
            case ValueDomain::OpenAngle180:
                if (fact.value <= 0.0 || fact.value >= 180.0) {
                    return std::unexpected(std::format(
                        "Значення кута '{}' ({}) повинно бути в межах (0; 180)",
                        desc.name_uk, fact.value));
                }
                return {};
            case ValueDomain::PositiveScalar:
                if (fact.value <= 0.0) {
                    return std::unexpected(std::format(
                        "Величина '{}' ({}) повинна бути додатною",
                        desc.name_uk, fact.value));
                }
                return {};
            case ValueDomain::NonNegativeScalar:
                if (fact.value < 0.0) {
                    return std::unexpected(std::format(
                        "Величина '{}' ({}) не може бути від'ємною",
                        desc.name_uk, fact.value));
                }
                return {};
        }
        return {};
    }

    [[nodiscard]] std::string format_step_value(double v) {
        if (std::abs(v - std::round(v)) < 1e-6) {
            return std::format("{:.0f}", std::round(v));
        }
        return std::format("{:.4g}", v);
    }

    [[nodiscard]] std::vector<InferenceRule> build_parallelogram_rules() {
        std::vector<InferenceRule> rules;

        rules.push_back({
            "Сума сусідніх кутів паралелограма = 180°",
            {GeometryProperty::AcuteAngle},
            GeometryProperty::ObtuseAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::AcuteAngle);
                if (a <= 0.0 || a > 90.0 + kEps) return std::nullopt;
                return 180.0 - a;
            }
        });

        rules.push_back({
            "Сума сусідніх кутів паралелограма = 180°",
            {GeometryProperty::ObtuseAngle},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double b = m.at(GeometryProperty::ObtuseAngle);
                if (b < 90.0 - kEps || b >= 180.0) return std::nullopt;
                return 180.0 - b;
            }
        });

        rules.push_back({
            "Відношення кутів: α = 180° / (1 + r)",
            {GeometryProperty::AngleRatio},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double r = m.at(GeometryProperty::AngleRatio);
                if (r < 1.0 - kEps) return std::nullopt;
                return 180.0 / (1.0 + r);
            }
        });

        rules.push_back({
            "Різниця кутів: α = (180° - Δ) / 2",
            {GeometryProperty::AngleDiff},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double diff = m.at(GeometryProperty::AngleDiff);
                if (diff < 0.0 || diff >= 180.0) return std::nullopt;
                return (180.0 - diff) * 0.5;
            }
        });

        rules.push_back({
            "S = a * h",
            {GeometryProperty::Side, GeometryProperty::Height},
            GeometryProperty::Area,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Side) * m.at(GeometryProperty::Height);
            }
        });

        rules.push_back({
            "h = S / a",
            {GeometryProperty::Area, GeometryProperty::Side},
            GeometryProperty::Height,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Area) / m.at(GeometryProperty::Side);
            }
        });

        rules.push_back({
            "a = S / h",
            {GeometryProperty::Area, GeometryProperty::Height},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Area) / m.at(GeometryProperty::Height);
            }
        });

        rules.push_back({
            "h = a * sin(α)",
            {GeometryProperty::Side, GeometryProperty::AcuteAngle},
            GeometryProperty::Height,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::Side);
                const double alpha = m.at(GeometryProperty::AcuteAngle);
                return a * std::sin(to_rad(alpha));
            }
        });

        rules.push_back({
            "S = a² * sin(α)",
            {GeometryProperty::Side, GeometryProperty::AcuteAngle},
            GeometryProperty::Area,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::Side);
                const double alpha = m.at(GeometryProperty::AcuteAngle);
                return a * a * std::sin(to_rad(alpha));
            }
        });

        rules.push_back({
            "a = h / sin(α)",
            {GeometryProperty::Height, GeometryProperty::AcuteAngle},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                const double s = std::sin(to_rad(m.at(GeometryProperty::AcuteAngle)));
                if (s <= kEps) return std::nullopt;
                return m.at(GeometryProperty::Height) / s;
            }
        });

        rules.push_back({
            "α = arcsin(h / a)",
            {GeometryProperty::Height, GeometryProperty::Side},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double ratio = m.at(GeometryProperty::Height) / m.at(GeometryProperty::Side);
                if (ratio <= 0.0 || ratio > 1.0 + kEps) return std::nullopt;
                return to_deg(std::asin(std::clamp(ratio, 0.0, 1.0)));
            }
        });

        rules.push_back({
            "α = arcsin(S / a²)",
            {GeometryProperty::Area, GeometryProperty::Side},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::Side);
                const double ratio = m.at(GeometryProperty::Area) / (a * a);
                if (ratio <= 0.0 || ratio > 1.0 + kEps) return std::nullopt;
                return to_deg(std::asin(std::clamp(ratio, 0.0, 1.0)));
            }
        });

        rules.push_back({
            "a = sqrt(S / sin(α))",
            {GeometryProperty::Area, GeometryProperty::AcuteAngle},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                const double s = std::sin(to_rad(m.at(GeometryProperty::AcuteAngle)));
                if (s <= kEps) return std::nullopt;
                return std::sqrt(m.at(GeometryProperty::Area) / s);
            }
        });

        return rules;
    }

    [[nodiscard]] std::vector<InferenceRule> build_rhombus_rules() {
        std::vector<InferenceRule> rules;

        rules.push_back({
            "P = 4 * a",
            {GeometryProperty::Side},
            GeometryProperty::Perimeter,
            [](const PropertyMap& m) -> std::optional<double> {
                return 4.0 * m.at(GeometryProperty::Side);
            }
        });

        rules.push_back({
            "Середня лінія ромба m = a",
            {GeometryProperty::Side},
            GeometryProperty::Midline,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Side);
            }
        });

        rules.push_back({
            "a = P / 4",
            {GeometryProperty::Perimeter},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Perimeter) * 0.25;
            }
        });

        rules.push_back({
            "a = m (середня лінія ромба)",
            {GeometryProperty::Midline},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Midline);
            }
        });

        rules.push_back({
            "r = h / 2",
            {GeometryProperty::Height},
            GeometryProperty::Inradius,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Height) * 0.5;
            }
        });

        rules.push_back({
            "d_впис = h",
            {GeometryProperty::Height},
            GeometryProperty::Indiameter,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Height);
            }
        });

        rules.push_back({
            "h = 2 * r",
            {GeometryProperty::Inradius},
            GeometryProperty::Height,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Inradius);
            }
        });

        rules.push_back({
            "d_впис = 2 * r",
            {GeometryProperty::Inradius},
            GeometryProperty::Indiameter,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Inradius);
            }
        });

        rules.push_back({
            "r = d_впис / 2",
            {GeometryProperty::Indiameter},
            GeometryProperty::Inradius,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Indiameter) * 0.5;
            }
        });

        rules.push_back({
            "h = d_впис",
            {GeometryProperty::Indiameter},
            GeometryProperty::Height,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::Indiameter);
            }
        });

        rules.push_back({
            "Діагональ ромба є бісектрисою кута: α = 2 * ∠_бісектр",
            {GeometryProperty::DiagSideAcuteAngle},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double half = m.at(GeometryProperty::DiagSideAcuteAngle);
                if (half <= 0.0 || half > 45.0 + kEps) return std::nullopt;
                return 2.0 * half;
            }
        });

        rules.push_back({
            "Діагональ ромба є бісектрисою тупого кута: β = 2 * ∠_бісектр",
            {GeometryProperty::DiagSideObtuseAngle},
            GeometryProperty::ObtuseAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double half = m.at(GeometryProperty::DiagSideObtuseAngle);
                if (half < 45.0 - kEps || half >= 90.0) return std::nullopt;
                return 2.0 * half;
            }
        });

        rules.push_back({
            "Кут між діагоналлю і стороною = α / 2",
            {GeometryProperty::AcuteAngle},
            GeometryProperty::DiagSideAcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::AcuteAngle) * 0.5;
            }
        });

        rules.push_back({
            "Кут між діагоналлю і стороною (біля тупого кута) = β / 2",
            {GeometryProperty::ObtuseAngle},
            GeometryProperty::DiagSideObtuseAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::ObtuseAngle) * 0.5;
            }
        });

        rules.push_back({
            "S = (d₁ * d₂) / 2",
            {GeometryProperty::DiagLong, GeometryProperty::DiagShort},
            GeometryProperty::Area,
            [](const PropertyMap& m) -> std::optional<double> {
                return 0.5 * m.at(GeometryProperty::DiagLong) * m.at(GeometryProperty::DiagShort);
            }
        });

        rules.push_back({
            "a = sqrt((d₁/2)² + (d₂/2)²)",
            {GeometryProperty::DiagLong, GeometryProperty::DiagShort},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                return std::hypot(
                    m.at(GeometryProperty::DiagLong) * 0.5,
                    m.at(GeometryProperty::DiagShort) * 0.5);
            }
        });

        rules.push_back({
            "α = 2 * arctan(d₂ / d₁)",
            {GeometryProperty::DiagLong, GeometryProperty::DiagShort},
            GeometryProperty::AcuteAngle,
            [](const PropertyMap& m) -> std::optional<double> {
                const double d_long = m.at(GeometryProperty::DiagLong);
                const double d_short = m.at(GeometryProperty::DiagShort);
                if (d_short > d_long + kEps) return std::nullopt;
                return 2.0 * to_deg(std::atan2(d_short, d_long));
            }
        });

        rules.push_back({
            "d₂ = 2 * S / d₁",
            {GeometryProperty::Area, GeometryProperty::DiagLong},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Area) / m.at(GeometryProperty::DiagLong);
            }
        });

        rules.push_back({
            "d₁ = 2 * S / d₂",
            {GeometryProperty::Area, GeometryProperty::DiagShort},
            GeometryProperty::DiagLong,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Area) / m.at(GeometryProperty::DiagShort);
            }
        });

        rules.push_back({
            "d₂ = sqrt(4a² - d₁²)",
            {GeometryProperty::Side, GeometryProperty::DiagLong},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::Side);
                const double d1 = m.at(GeometryProperty::DiagLong);
                const double diff = 4.0 * a * a - d1 * d1;
                if (diff <= kEps) return std::nullopt;
                return std::sqrt(diff);
            }
        });

        rules.push_back({
            "d₁ = sqrt(4a² - d₂²)",
            {GeometryProperty::Side, GeometryProperty::DiagShort},
            GeometryProperty::DiagLong,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::Side);
                const double d2 = m.at(GeometryProperty::DiagShort);
                const double diff = 4.0 * a * a - d2 * d2;
                if (diff <= kEps) return std::nullopt;
                return std::sqrt(diff);
            }
        });

        rules.push_back({
            "d₂ = 2 * a * sin(α / 2)",
            {GeometryProperty::Side, GeometryProperty::AcuteAngle},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Side)
                     * std::sin(to_rad(m.at(GeometryProperty::AcuteAngle) * 0.5));
            }
        });

        rules.push_back({
            "d₁ = 2 * a * cos(α / 2)",
            {GeometryProperty::Side, GeometryProperty::AcuteAngle},
            GeometryProperty::DiagLong,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Side)
                     * std::cos(to_rad(m.at(GeometryProperty::AcuteAngle) * 0.5));
            }
        });

        rules.push_back({
            "a = d₂ / (2 * sin(α / 2))",
            {GeometryProperty::DiagShort, GeometryProperty::AcuteAngle},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                const double s = std::sin(to_rad(m.at(GeometryProperty::AcuteAngle) * 0.5));
                if (s <= kEps) return std::nullopt;
                return m.at(GeometryProperty::DiagShort) / (2.0 * s);
            }
        });

        rules.push_back({
            "a = d₁ / (2 * cos(α / 2))",
            {GeometryProperty::DiagLong, GeometryProperty::AcuteAngle},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                const double c = std::cos(to_rad(m.at(GeometryProperty::AcuteAngle) * 0.5));
                if (c <= kEps) return std::nullopt;
                return m.at(GeometryProperty::DiagLong) / (2.0 * c);
            }
        });

        rules.push_back({
            "d_інша = sqrt(4a² - d_відома²)",
            {GeometryProperty::Side, GeometryProperty::DiagKnown},
            GeometryProperty::DiagOther,
            [](const PropertyMap& m) -> std::optional<double> {
                const double a = m.at(GeometryProperty::Side);
                const double d = m.at(GeometryProperty::DiagKnown);
                const double diff = 4.0 * a * a - d * d;
                if (diff <= kEps) return std::nullopt;
                return std::sqrt(diff);
            }
        });

        rules.push_back({
            "d_інша = 2 * S / d_відома",
            {GeometryProperty::Area, GeometryProperty::DiagKnown},
            GeometryProperty::DiagOther,
            [](const PropertyMap& m) -> std::optional<double> {
                return 2.0 * m.at(GeometryProperty::Area) / m.at(GeometryProperty::DiagKnown);
            }
        });

        rules.push_back({
            "Більша діагональ = max(d_відома, d_інша)",
            {GeometryProperty::DiagKnown, GeometryProperty::DiagOther},
            GeometryProperty::DiagLong,
            [](const PropertyMap& m) -> std::optional<double> {
                return std::max(m.at(GeometryProperty::DiagKnown), m.at(GeometryProperty::DiagOther));
            }
        });

        rules.push_back({
            "Менша діагональ = min(d_відома, d_інша)",
            {GeometryProperty::DiagKnown, GeometryProperty::DiagOther},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                return std::min(m.at(GeometryProperty::DiagKnown), m.at(GeometryProperty::DiagOther));
            }
        });

        rules.push_back({
            "d₂ = 2a / sqrt(1 + r²) для відношення діагоналей r = d₁/d₂",
            {GeometryProperty::DiagRatio, GeometryProperty::Side},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                const double r = m.at(GeometryProperty::DiagRatio);
                if (r < 1.0 - kEps) return std::nullopt;
                return 2.0 * m.at(GeometryProperty::Side) / std::hypot(1.0, r);
            }
        });

        rules.push_back({
            "d₂ = sqrt(2S / r) для відношення діагоналей r = d₁/d₂",
            {GeometryProperty::DiagRatio, GeometryProperty::Area},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                const double r = m.at(GeometryProperty::DiagRatio);
                if (r < 1.0 - kEps) return std::nullopt;
                return std::sqrt(2.0 * m.at(GeometryProperty::Area) / r);
            }
        });

        rules.push_back({
            "d₁ = r * d₂",
            {GeometryProperty::DiagRatio, GeometryProperty::DiagShort},
            GeometryProperty::DiagLong,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::DiagRatio) * m.at(GeometryProperty::DiagShort);
            }
        });

        rules.push_back({
            "d₂ = d₁ / r",
            {GeometryProperty::DiagRatio, GeometryProperty::DiagLong},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::DiagLong) / m.at(GeometryProperty::DiagRatio);
            }
        });

        rules.push_back({
            "S = ((d₁ + d₂)² - 4a²) / 4",
            {GeometryProperty::Side, GeometryProperty::DiagSum},
            GeometryProperty::Area,
            [](const PropertyMap& m) -> std::optional<double> {
                const double s = m.at(GeometryProperty::DiagSum);
                const double a = m.at(GeometryProperty::Side);
                const double num = s * s - 4.0 * a * a;
                if (num <= kEps) return std::nullopt;
                return num * 0.25;
            }
        });

        rules.push_back({
            "S = (4a² - (d₁ - d₂)²) / 4",
            {GeometryProperty::Side, GeometryProperty::DiagDiff},
            GeometryProperty::Area,
            [](const PropertyMap& m) -> std::optional<double> {
                const double d = m.at(GeometryProperty::DiagDiff);
                const double a = m.at(GeometryProperty::Side);
                const double num = 4.0 * a * a - d * d;
                if (num <= kEps) return std::nullopt;
                return num * 0.25;
            }
        });

        rules.push_back({
            "|d₁ - d₂| = sqrt((d₁ + d₂)² - 8S)",
            {GeometryProperty::DiagSum, GeometryProperty::Area},
            GeometryProperty::DiagDiff,
            [](const PropertyMap& m) -> std::optional<double> {
                const double s = m.at(GeometryProperty::DiagSum);
                const double disc = s * s - 8.0 * m.at(GeometryProperty::Area);
                if (disc < -kEps) return std::nullopt;
                return std::sqrt(std::max(0.0, disc));
            }
        });

        rules.push_back({
            "d₁ + d₂ = sqrt((d₁ - d₂)² + 8S)",
            {GeometryProperty::DiagDiff, GeometryProperty::Area},
            GeometryProperty::DiagSum,
            [](const PropertyMap& m) -> std::optional<double> {
                const double d = m.at(GeometryProperty::DiagDiff);
                return std::sqrt(d * d + 8.0 * m.at(GeometryProperty::Area));
            }
        });

        rules.push_back({
            "d₁ = (d₁ + d₂ + |d₁ - d₂|) / 2",
            {GeometryProperty::DiagSum, GeometryProperty::DiagDiff},
            GeometryProperty::DiagLong,
            [](const PropertyMap& m) -> std::optional<double> {
                return 0.5 * (m.at(GeometryProperty::DiagSum) + m.at(GeometryProperty::DiagDiff));
            }
        });

        rules.push_back({
            "d₂ = (d₁ + d₂ - |d₁ - d₂|) / 2",
            {GeometryProperty::DiagSum, GeometryProperty::DiagDiff},
            GeometryProperty::DiagShort,
            [](const PropertyMap& m) -> std::optional<double> {
                const double val = 0.5 * (m.at(GeometryProperty::DiagSum) - m.at(GeometryProperty::DiagDiff));
                if (val <= kEps) return std::nullopt;
                return val;
            }
        });

        rules.push_back({
            "d₁ + d₂ = d₁ + d₂",
            {GeometryProperty::DiagLong, GeometryProperty::DiagShort},
            GeometryProperty::DiagSum,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::DiagLong) + m.at(GeometryProperty::DiagShort);
            }
        });

        rules.push_back({
            "|d₁ - d₂| = d₁ - d₂",
            {GeometryProperty::DiagLong, GeometryProperty::DiagShort},
            GeometryProperty::DiagDiff,
            [](const PropertyMap& m) -> std::optional<double> {
                return std::max(0.0, m.at(GeometryProperty::DiagLong) - m.at(GeometryProperty::DiagShort));
            }
        });

        return rules;
    }

    [[nodiscard]] std::vector<InferenceRule> build_square_rules() {
        return {
            InferenceRule{
                "Аксіома квадрата: усі кути прямі (α = 90°)",
                {},
                GeometryProperty::AcuteAngle,
                [](const PropertyMap&) -> std::optional<double> {
                    return 90.0;
                }
            }
        };
    }

    [[nodiscard]] std::vector<InferenceRule> build_rhombus_in_rectangle_rules() {
        std::vector<InferenceRule> rules;

        rules.push_back({
            "b = L * tg(φ) (прямокутний трикутник прямокутника)",
            {GeometryProperty::RectHostSide, GeometryProperty::RectDiagHostAngle},
            GeometryProperty::RectOtherSide,
            [](const PropertyMap& m) -> std::optional<double> {
                const double phi = m.at(GeometryProperty::RectDiagHostAngle);
                if (phi <= kEps || phi >= 90.0 - kEps) return std::nullopt;
                return m.at(GeometryProperty::RectHostSide) * std::tan(to_rad(phi));
            }
        });

        rules.push_back({
            "L = b / tg(φ) (прямокутний трикутник прямокутника)",
            {GeometryProperty::RectOtherSide, GeometryProperty::RectDiagHostAngle},
            GeometryProperty::RectHostSide,
            [](const PropertyMap& m) -> std::optional<double> {
                const double phi = m.at(GeometryProperty::RectDiagHostAngle);
                if (phi <= kEps || phi >= 90.0 - kEps) return std::nullopt;
                return m.at(GeometryProperty::RectOtherSide) / std::tan(to_rad(phi));
            }
        });

        rules.push_back({
            "L = d * cos(φ) (проекція діагоналі прямокутника)",
            {GeometryProperty::RectDiag, GeometryProperty::RectDiagHostAngle},
            GeometryProperty::RectHostSide,
            [](const PropertyMap& m) -> std::optional<double> {
                const double phi = m.at(GeometryProperty::RectDiagHostAngle);
                if (phi <= kEps || phi >= 90.0 - kEps) return std::nullopt;
                return m.at(GeometryProperty::RectDiag) * std::cos(to_rad(phi));
            }
        });

        rules.push_back({
            "b = d * sin(φ) (протилежний катет прямокутника)",
            {GeometryProperty::RectDiag, GeometryProperty::RectDiagHostAngle},
            GeometryProperty::RectOtherSide,
            [](const PropertyMap& m) -> std::optional<double> {
                const double phi = m.at(GeometryProperty::RectDiagHostAngle);
                if (phi <= kEps || phi >= 90.0 - kEps) return std::nullopt;
                return m.at(GeometryProperty::RectDiag) * std::sin(to_rad(phi));
            }
        });

        rules.push_back({
            "d = sqrt(L² + b²) (діагональ прямокутника)",
            {GeometryProperty::RectHostSide, GeometryProperty::RectOtherSide},
            GeometryProperty::RectDiag,
            [](const PropertyMap& m) -> std::optional<double> {
                return std::hypot(m.at(GeometryProperty::RectHostSide),
                                  m.at(GeometryProperty::RectOtherSide));
            }
        });

        rules.push_back({
            "b = sqrt(d² - L²)",
            {GeometryProperty::RectDiag, GeometryProperty::RectHostSide},
            GeometryProperty::RectOtherSide,
            [](const PropertyMap& m) -> std::optional<double> {
                const double d = m.at(GeometryProperty::RectDiag);
                const double l = m.at(GeometryProperty::RectHostSide);
                const double diff = d * d - l * l;
                if (diff <= kEps) return std::nullopt;
                return std::sqrt(diff);
            }
        });

        rules.push_back({
            "L = sqrt(d² - b²)",
            {GeometryProperty::RectDiag, GeometryProperty::RectOtherSide},
            GeometryProperty::RectHostSide,
            [](const PropertyMap& m) -> std::optional<double> {
                const double d = m.at(GeometryProperty::RectDiag);
                const double w = m.at(GeometryProperty::RectOtherSide);
                const double diff = d * d - w * w;
                if (diff <= kEps) return std::nullopt;
                return std::sqrt(diff);
            }
        });

        rules.push_back({
            "a = (L² + b²) / (2L) (ромб, вписаний у прямокутник)",
            {GeometryProperty::RectHostSide, GeometryProperty::RectOtherSide},
            GeometryProperty::Side,
            [](const PropertyMap& m) -> std::optional<double> {
                const double l = m.at(GeometryProperty::RectHostSide);
                const double w = m.at(GeometryProperty::RectOtherSide);
                if (w > l + 1e-4) return std::nullopt;
                return (l * l + w * w) / (2.0 * l);
            }
        });

        rules.push_back({
            "Спільна діагональ ромба і прямокутника",
            {GeometryProperty::RectDiag},
            GeometryProperty::DiagKnown,
            [](const PropertyMap& m) -> std::optional<double> {
                return m.at(GeometryProperty::RectDiag);
            }
        });

        return rules;
    }

    [[nodiscard]] bool all_inputs_present(const PropertyMap& map,
                                          const std::vector<GeometryProperty>& inputs) noexcept {
        return std::ranges::all_of(inputs, [&map](GeometryProperty key) {
            return map.contains(key);
        });
    }

    [[nodiscard]] std::expected<void, std::string> check_invariants(const PropertyMap& map) {
        if (auto h_it = map.find(GeometryProperty::Height), s_it = map.find(GeometryProperty::Side);
            h_it != map.end() && s_it != map.end()) {
            if (h_it->second > s_it->second + 1e-4) {
                return std::unexpected(std::format(
                    "Порушено геометричний інваріант: висота ({}) більша за сторону ({})",
                    format_step_value(h_it->second), format_step_value(s_it->second)));
            }
        }
        if (auto ds = map.find(GeometryProperty::DiagShort), dl = map.find(GeometryProperty::DiagLong);
            ds != map.end() && dl != map.end()) {
            if (ds->second > dl->second + 1e-4) {
                return std::unexpected(std::format(
                    "Порушено геометричний інваріант: менша діагональ ({}) більша за більшу ({})",
                    format_step_value(ds->second), format_step_value(dl->second)));
            }
        }
        return {};
    }
}

std::span<const PropertyDescriptor> property_descriptors() noexcept {
    return kPropertyDescriptors;
}

const PropertyDescriptor& describe_property(GeometryProperty prop) noexcept {
    for (const auto& desc : kPropertyDescriptors) {
        if (desc.property == prop) {
            return desc;
        }
    }
    return kUnknownPropertyDescriptor;
}

std::span<const FigureDescriptor> figure_descriptors() noexcept {
    return kFigureDescriptors;
}

std::string_view property_name_uk(GeometryProperty prop) noexcept {
    return describe_property(prop).name_uk;
}

std::string_view property_unit(GeometryProperty prop) noexcept {
    return describe_property(prop).unit;
}

std::string_view figure_name_uk(FigureKind kind) noexcept {
    for (const auto& desc : kFigureDescriptors) {
        if (desc.kind == kind) {
            return desc.name_uk;
        }
    }
    return "Фігура";
}

PlanimetryOntology::PlanimetryOntology() {
    _concepts.push_back(ConceptNode{
        FigureKind::PlanarFigure,
        "PlanarFigure",
        std::nullopt,
        {}
    });
    _concepts.push_back(ConceptNode{
        FigureKind::Parallelogram,
        "Parallelogram",
        FigureKind::PlanarFigure,
        build_parallelogram_rules()
    });
    _concepts.push_back(ConceptNode{
        FigureKind::Rhombus,
        "Rhombus",
        FigureKind::Parallelogram,
        build_rhombus_rules()
    });
    _concepts.push_back(ConceptNode{
        FigureKind::Square,
        "Square",
        FigureKind::Rhombus,
        build_square_rules()
    });
    _concepts.push_back(ConceptNode{
        FigureKind::RhombusInRectangle,
        "RhombusInRectangle",
        FigureKind::Rhombus,
        build_rhombus_in_rectangle_rules()
    });
}

const ConceptNode* PlanimetryOntology::find_concept(FigureKind kind) const noexcept {
    for (const auto& node : _concepts) {
        if (node.kind == kind) {
            return &node;
        }
    }
    return nullptr;
}

std::vector<InferenceRule> PlanimetryOntology::collect_rules_for(FigureKind kind) const {
    std::vector<const ConceptNode*> chain;
    std::optional<FigureKind> current = kind;
    while (current.has_value()) {
        const ConceptNode* node = find_concept(*current);
        if (node == nullptr) {
            break;
        }
        chain.push_back(node);
        current = node->parent;
    }

    std::vector<InferenceRule> combined;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        combined.insert(combined.end(), (*it)->rules.begin(), (*it)->rules.end());
    }
    return combined;
}

std::expected<Solution, std::string>
Solver::solve(const ExtractedProblem& problem, QueryTarget target) const {
    if (problem.facts.empty() && problem.figure != FigureKind::Square) {
        return std::unexpected(std::string("Не знайдено жодної числової умови задачі"));
    }

    PropertyMap knowledge;
    std::vector<std::string> steps;

    for (const auto& fact : problem.facts) {
        if (auto valid = validate_fact(fact); !valid) {
            return std::unexpected(valid.error());
        }
        if (auto it = knowledge.find(fact.property); it != knowledge.end()) {
            if (!approx_equal(it->second, fact.value)) {
                return std::unexpected(std::format(
                    "Суперечливі початкові дані для '{}': {} та {}",
                    property_name_uk(fact.property),
                    format_step_value(it->second),
                    format_step_value(fact.value)));
            }
            continue;
        }
        knowledge.emplace(fact.property, fact.value);
        steps.push_back(std::format(
            "Дано: {} = {}{}",
            property_name_uk(fact.property),
            format_step_value(fact.value),
            property_unit(fact.property).empty()
                ? ""
                : std::format(" {}", property_unit(fact.property))));
    }

    const auto rules = _ontology.collect_rules_for(problem.figure);
    bool progressed = true;
    int iteration_guard = 0;

    while (progressed && iteration_guard < 32) {
        progressed = false;
        ++iteration_guard;

        for (const auto& rule : rules) {
            if (!all_inputs_present(knowledge, rule.inputs)) {
                continue;
            }
            const auto candidate = rule.compute(knowledge);
            if (!candidate.has_value() || !std::isfinite(*candidate)) {
                continue;
            }
            if (rule.output != GeometryProperty::AngleDiff
                && rule.output != GeometryProperty::DiagDiff
                && *candidate <= kEps) {
                continue;
            }

            if (auto it = knowledge.find(rule.output); it != knowledge.end()) {
                if (!approx_equal(it->second, *candidate)) {
                    return std::unexpected(std::format(
                        "Суперечливі умови задачі: для '{}' отримано {} та {}",
                        property_name_uk(rule.output),
                        format_step_value(it->second),
                        format_step_value(*candidate)));
                }
                continue;
            }

            knowledge.emplace(rule.output, *candidate);
            steps.push_back(std::format(
                "{} -> {} = {}{}",
                rule.description,
                property_name_uk(rule.output),
                format_step_value(*candidate),
                property_unit(rule.output).empty()
                    ? ""
                    : std::format(" {}", property_unit(rule.output))));
            progressed = true;
        }
    }

    if (auto inv = check_invariants(knowledge); !inv) {
        return std::unexpected(inv.error());
    }

    GeometryProperty resolved_target = target.property;
    if (!target.label.empty() && problem.vertices.valid()) {
        if (problem.vertices.is_side(target.label)) {
            resolved_target = GeometryProperty::Side;
        } else if (const auto diag_parity = problem.vertices.diagonal_endpoint_parity(target.label);
                   diag_parity.has_value()) {
            if (problem.acute_vertex_parity.has_value()) {
                resolved_target = (*diag_parity == *problem.acute_vertex_parity)
                    ? GeometryProperty::DiagLong
                    : GeometryProperty::DiagShort;
            } else if (knowledge.contains(GeometryProperty::DiagOther)) {
                resolved_target = GeometryProperty::DiagOther;
            }
        } else if (const auto angle_info = problem.vertices.classify_angle_label(target.label);
                   angle_info.has_value() && problem.acute_vertex_parity.has_value()) {
            const bool is_acute = (angle_info->parity == *problem.acute_vertex_parity);
            if (angle_info->kind == VertexAngleKind::VertexAngle) {
                resolved_target = is_acute
                    ? GeometryProperty::AcuteAngle
                    : GeometryProperty::ObtuseAngle;
            } else {
                resolved_target = is_acute
                    ? GeometryProperty::DiagSideAcuteAngle
                    : GeometryProperty::DiagSideObtuseAngle;
            }
        }
    } else if (resolved_target == GeometryProperty::DiagKnown
               && !knowledge.contains(GeometryProperty::DiagKnown)
               && knowledge.contains(GeometryProperty::DiagShort)
               && knowledge.contains(GeometryProperty::DiagLong)) {
        resolved_target = GeometryProperty::DiagShort;
    }

    const auto target_it = knowledge.find(resolved_target);
    if (target_it == knowledge.end()) {
        return std::unexpected(std::format(
            "Недостатньо даних для знаходження величини '{}'",
            property_name_uk(resolved_target)));
    }

    std::optional<double> secondary;
    if (target.is_plural) {
        if (resolved_target == GeometryProperty::AcuteAngle
            || resolved_target == GeometryProperty::ObtuseAngle) {
            const GeometryProperty counterpart = (resolved_target == GeometryProperty::AcuteAngle)
                ? GeometryProperty::ObtuseAngle
                : GeometryProperty::AcuteAngle;
            if (const auto other_it = knowledge.find(counterpart);
                other_it != knowledge.end() && !approx_equal(target_it->second, other_it->second)) {
                secondary = other_it->second;
            }
        } else if (resolved_target == GeometryProperty::DiagShort
                   || resolved_target == GeometryProperty::DiagLong
                   || resolved_target == GeometryProperty::DiagKnown) {
            const GeometryProperty counterpart = (resolved_target == GeometryProperty::DiagShort)
                ? GeometryProperty::DiagLong
                : (resolved_target == GeometryProperty::DiagLong)
                    ? GeometryProperty::DiagShort
                    : GeometryProperty::DiagOther;
            if (const auto other_it = knowledge.find(counterpart);
                other_it != knowledge.end() && !approx_equal(target_it->second, other_it->second)) {
                secondary = other_it->second;
            }
        }
    }

    return Solution{
        .value = target_it->second,
        .secondary_value = secondary,
        .unit = std::string(property_unit(resolved_target)),
        .steps = std::move(steps)
    };
}
