/*
 * nlp
 * Stepanov V.
 * November 2026
*/

#include "modules/preprocessor/preprocessor.hpp"

#include <gtest/gtest.h>

TEST(PreprocessorTest, CollapsesWhitespacesAndPreservesCyrillic) {
    const Preprocessor p;
    EXPECT_EQ(p.prepare("  Привіт,\t\n  світ!\u00A0\u202F "), "Привіт, світ!");
}

TEST(PreprocessorTest, NormalizesUnicodeTypographyAndDecimals) {
    const Preprocessor p;
    EXPECT_EQ(
        p.prepare("Сторона ромба — 8,5 см\u00AD, а висота \u2212 4 см."),
        "Сторона ромба - 8.5 см, а висота - 4 см."
    );
}

TEST(PreprocessorTest, SeparatesGluedTokensAndOperators) {
    const Preprocessor p;
    EXPECT_EQ(
        p.prepare("\u2220ABC=10см+\u221A2"),
        "\u2220 ABC = 10 см + \u221A 2"
    );
}

TEST(PreprocessorTest, NormalizesUnitsRespectingWordBoundaries) {
    const Preprocessor p;
    EXPECT_EQ(p.prepare("Площа 24 кв. см."), "Площа 24 см\u00B2.");
    EXPECT_EQ(p.prepare("Площа 15 см^2 і 5 мм2."), "Площа 15 см\u00B2 і 5 мм\u00B2.");
    EXPECT_EQ(p.prepare("Кут 30 град."), "Кут 30 градусів");
    // Must not corrupt ordinary Ukrainian words containing substrings like "град" or "м2".
    EXPECT_EQ(p.prepare("Виноград і град."), "Виноград і градусів");
}

TEST(PreprocessorTest, NormalizesHomoglyphLabelsAndProtectsUkrainianInitialWords) {
    const Preprocessor p;
    // Cyrillic "АВСD" -> Latin "ABCD"
    EXPECT_EQ(p.prepare("Сторона ромба \u0410\u0412\u0421D = 5 см."), "Сторона ромба ABCD = 5 см.");
    // Sentence-initial Ukrainian preposition "В" before lowercase word must stay Cyrillic.
    const std::string res = p.prepare("В трикутнику \u0410\u0412\u0421 кут \u0412 = 60 градусів.");
    EXPECT_EQ(res, "В трикутнику ABC кут B = 60 градусів.");
}
