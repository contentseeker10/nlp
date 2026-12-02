/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "modules/solver/solver.hpp"

#include <gtest/gtest.h>

TEST(SolverTest, OntologyCollectsInheritedRules) {
    const PlanimetryOntology ontology;
    const auto rhombus_rules = ontology.collect_rules_for(FigureKind::Rhombus);
    const auto para_rules = ontology.collect_rules_for(FigureKind::Parallelogram);
    const auto square_rules = ontology.collect_rules_for(FigureKind::Square);

    EXPECT_GT(rhombus_rules.size(), para_rules.size());
    EXPECT_GT(square_rules.size(), rhombus_rules.size());
}

TEST(SolverTest, MultiStepForwardChainingFromPerimeterAndDiagonal) {
    const Solver solver;
    const ExtractedProblem problem{
        .figure = FigureKind::Rhombus,
        .facts = {
            {GeometryProperty::Perimeter, 52.0},
            {GeometryProperty::DiagKnown, 10.0}
        }
    };

    const auto res = solver.solve(problem, QueryTarget{GeometryProperty::DiagOther});
    ASSERT_TRUE(res.has_value()) << res.error();
    EXPECT_NEAR(res->value, 24.0, 1e-6);
    EXPECT_EQ(res->unit, "см");
    EXPECT_GE(res->steps.size(), 4u);
}

TEST(SolverTest, SolvesDiagRatioAndPerimeter) {
    const Solver solver;
    const ExtractedProblem problem{
        .figure = FigureKind::Rhombus,
        .facts = {
            {GeometryProperty::DiagRatio, 4.0 / 3.0},
            {GeometryProperty::Perimeter, 100.0}
        }
    };

    const auto res = solver.solve(problem, QueryTarget{GeometryProperty::DiagLong});
    ASSERT_TRUE(res.has_value()) << res.error();
    EXPECT_NEAR(res->value, 40.0, 1e-6);
}

TEST(SolverTest, SolvesSquareViaTaxonomicInheritance) {
    const Solver solver;
    const ExtractedProblem problem{
        .figure = FigureKind::Square,
        .facts = {{GeometryProperty::Side, 5.0}}
    };

    const auto area = solver.solve(problem, QueryTarget{GeometryProperty::Area});
    ASSERT_TRUE(area.has_value()) << area.error();
    EXPECT_NEAR(area->value, 25.0, 1e-6);
    EXPECT_EQ(area->unit, "см²");
}

TEST(SolverTest, DetectsContradictoryFactsAndInvariants) {
    const Solver solver;
    const ExtractedProblem contradiction{
        .figure = FigureKind::Rhombus,
        .facts = {
            {GeometryProperty::Side, 5.0},
            {GeometryProperty::Height, 8.0} // Height > Side is impossible
        }
    };

    const auto res = solver.solve(contradiction, QueryTarget{GeometryProperty::Area});
    EXPECT_FALSE(res.has_value());
}

TEST(SolverTest, ReportsInsufficientDataCleanly) {
    const Solver solver;
    const ExtractedProblem insufficient{
        .figure = FigureKind::Rhombus,
        .facts = {{GeometryProperty::Side, 7.0}}
    };

    const auto res = solver.solve(insufficient, QueryTarget{GeometryProperty::Area});
    EXPECT_FALSE(res.has_value());
}
