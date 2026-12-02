/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "modules/analyzer/analyzer.hpp"
#include "modules/extractor/extractor.hpp"
#include "modules/solver/solver.hpp"

#include <gtest/gtest.h>

namespace
{
    class StubUdpipeClient final {
    public:
        explicit StubUdpipeClient(std::string conllu) : _conllu{std::move(conllu)} {}

        std::expected<std::string, std::string> parse_to_conllu(std::string_view) const {
            return _conllu;
        }

    private:
        std::string _conllu;
    };

    static_assert(UdpipeClient<StubUdpipeClient>);

    constexpr const char* kSampleConllu =
        "# sent_id = 1\n"
        "# text = Сторона ромба ABCD дорівнює 8.5 см, а висота - 4 см.\n"
        "1\tСторона\tсторона\tNOUN\t_\t_\t4\tnsubj\t_\t_\n"
        "2\tромба\tромб\tNOUN\t_\t_\t1\tnmod\t_\t_\n"
        "3\tABCD\tABCD\tX\t_\t_\t2\tflat:title\t_\t_\n"
        "4\tдорівнює\tдорівнювати\tVERB\t_\t_\t0\troot\t_\t_\n"
        "5\t8\t8\tNUM\t_\t_\t8\tnummod:gov\t_\tSpaceAfter=No\n"
        "6\t.\t.\tPUNCT\t_\t_\t7\tpunct\t_\tSpaceAfter=No\n"
        "7\t5\t5\tNUM\t_\t_\t5\tcompound\t_\t_\n"
        "8\tсм\tсм\tNOUN\t_\t_\t4\tobj\t_\tSpaceAfter=No\n"
        "9\t,\t,\tPUNCT\t_\t_\t14\tpunct\t_\t_\n"
        "10\tа\tа\tCCONJ\t_\t_\t14\tcc\t_\t_\n"
        "11\tвисота\tвисота\tNOUN\t_\t_\t14\tnsubj\t_\t_\n"
        "12\t-\t-\tPUNCT\t_\t_\t14\tpunct\t_\t_\n"
        "13\t4\t4\tNUM\t_\t_\t14\tnummod:gov\t_\t_\n"
        "14\tсм\tсм\tNOUN\t_\t_\t4\tconj\t_\tSpaceAfter=No\n"
        "15\t.\t.\tPUNCT\t_\t_\t4\tpunct\t_\t_\n"
        "\n"
        "# sent_id = 2\n"
        "# text = Знайдіть площу ромба.\n"
        "1\tЗнайдіть\tзнайти\tVERB\t_\t_\t0\troot\t_\t_\n"
        "2\tплощу\tплоща\tNOUN\t_\t_\t1\tobj\t_\t_\n"
        "3\tромба\tромба\tNOUN\t_\t_\t2\tnmod\t_\tSpaceAfter=No\n"
        "4\t.\t.\tPUNCT\t_\t_\t1\tpunct\t_\t_\n";
}

TEST(AnalyzerExtractorTest, ParsesConlluAndSkipsMultiwordIds) {
    const std::string conllu_with_mwt =
        "# text = Тест.\n"
        "1-2\tусі\t_\t_\t_\t_\t_\t_\t_\t_\n"
        "1\tПериметр\tПериметр\tNOUN\t_\t_\t0\troot\t_\t_\n"
        "2\t.\t.\tPUNCT\t_\t_\t1\tpunct\t_\t_\n";

    const auto doc = parse_conllu(conllu_with_mwt);
    ASSERT_TRUE(doc.has_value()) << doc.error();
    ASSERT_EQ(doc->sentences.size(), 1u);
    ASSERT_EQ(doc->sentences[0].tokens.size(), 2u);
    EXPECT_EQ(doc->sentences[0].tokens[0].form, "Периметр");
    EXPECT_EQ(doc->sentences[0].tokens[0].form_lower, "периметр");
    EXPECT_EQ(doc->sentences[0].tokens[0].lemma, "периметр");
}

TEST(AnalyzerExtractorTest, ParseConlluNormalizesLemmasAndMergesSplitDecimals) {
    const auto doc = parse_conllu(kSampleConllu);
    ASSERT_TRUE(doc.has_value()) << doc.error();
    ASSERT_EQ(doc->sentences.size(), 2u);

    const auto* merged_num = doc->sentences[0].find_by_id(5);
    ASSERT_NE(merged_num, nullptr);
    EXPECT_EQ(merged_num->form, "8.5");
    EXPECT_EQ(merged_num->lemma, "8.5");
    EXPECT_EQ(merged_num->head, 8);
    EXPECT_EQ(doc->sentences[0].find_by_id(6), nullptr);
    EXPECT_EQ(doc->sentences[0].find_by_id(7), nullptr);
}

TEST(AnalyzerExtractorTest, AnalyzesQueryAndExtractsDecimalAndEllipticalFacts) {
    StubUdpipeClient stub(kSampleConllu);
    const Analyzer analyzer(stub);
    const Extractor extractor;
    const Solver solver;

    const auto analysis = analyzer.analyze("ignored");
    ASSERT_TRUE(analysis.has_value()) << analysis.error();
    ASSERT_EQ(analysis->is_query_sentence.size(), 2u);
    EXPECT_FALSE(analysis->is_query_sentence[0]);
    EXPECT_TRUE(analysis->is_query_sentence[1]);
    EXPECT_EQ(analysis->target.property, GeometryProperty::Area);

    const auto problem = extractor.extract(*analysis);
    ASSERT_TRUE(problem.has_value()) << problem.error();
    ASSERT_EQ(problem->facts.size(), 2u);
    EXPECT_DOUBLE_EQ(problem->facts[0].value, 8.5);
    EXPECT_EQ(problem->facts[0].property, GeometryProperty::Side);
    EXPECT_DOUBLE_EQ(problem->facts[1].value, 4.0);
    EXPECT_EQ(problem->facts[1].property, GeometryProperty::Height);

    const auto solution = solver.solve(*problem, analysis->target);
    ASSERT_TRUE(solution.has_value()) << solution.error();
    EXPECT_NEAR(solution->value, 34.0, 1e-6);
    EXPECT_EQ(solution->unit, "см²");
}
