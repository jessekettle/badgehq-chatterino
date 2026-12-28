// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/helper/InputAnimation.hpp"

#include "Test.hpp"

using namespace chatterino::inputanimation;

namespace {

void expectChange(const QString &before, const QString &after, qsizetype caret,
                  TextChange expected)
{
    const auto actual = diffText(before, after, caret);
    EXPECT_EQ(actual.position, expected.position);
    EXPECT_EQ(actual.removed, expected.removed);
    EXPECT_EQ(actual.added, expected.added);
}

}  // namespace

TEST(InputAnimation, diffTyping)
{
    expectChange("", "a", 1, {0, 0, 1});
    expectChange("ab", "abc", 3, {2, 0, 1});
    expectChange("ac", "abc", 2, {1, 0, 1});
    expectChange("abc", "abc", 3, {3, 0, 0});
}

TEST(InputAnimation, diffRepeatedLetters)
{
    // the caret tells which of the letters is the new one
    expectChange("lll", "llll", 1, {0, 0, 1});
    expectChange("lll", "llll", 2, {1, 0, 1});
    expectChange("lll", "llll", 4, {3, 0, 1});
    expectChange("llll", "lll", 0, {0, 1, 0});
    expectChange("llll", "lll", 2, {2, 1, 0});
    expectChange("llll", "lll", 3, {3, 1, 0});
}

TEST(InputAnimation, diffReplacing)
{
    expectChange("hello", "", 0, {0, 5, 0});
    expectChange("one two", "one x", 5, {4, 3, 1});
    expectChange("abc", "xyz", 3, {0, 3, 3});
}

TEST(InputAnimation, diffAwayFromCaret)
{
    expectChange("abc", "xabc", 4, {0, 0, 1});
    expectChange("abc", "abcx", 0, {3, 0, 1});
    // out of range carets are clamped
    expectChange("abc", "abcx", 99, {3, 0, 1});
    expectChange("abc", "abcx", -1, {3, 0, 1});
}

TEST(InputAnimation, graphemes)
{
    const QString family = QStringLiteral(u"\U0001F468\u200D\U0001F467");
    const QString accent = QStringLiteral(u"e\u0301");

    EXPECT_TRUE(isSingleGrapheme("abc", 1, 1));
    EXPECT_FALSE(isSingleGrapheme("abc", 1, 2));
    EXPECT_FALSE(isSingleGrapheme("abc", 1, 0));
    EXPECT_FALSE(isSingleGrapheme("abc", 3, 1));

    EXPECT_TRUE(isSingleGrapheme(family, 0, family.size()));
    // half of a surrogate pair, and only the first person
    EXPECT_FALSE(isSingleGrapheme(family, 1, 1));
    EXPECT_FALSE(isSingleGrapheme(family, 0, 2));

    // an accent that joined the letter in front of it
    EXPECT_FALSE(isSingleGrapheme(accent, 1, 1));
    EXPECT_TRUE(isSingleGrapheme(accent, 0, 2));

    EXPECT_TRUE(isGraphemeAligned("abc", 0, 3));
    EXPECT_FALSE(isGraphemeAligned(accent, 0, 1));
}

TEST(InputAnimation, rightToLeft)
{
    EXPECT_FALSE(containsRightToLeft(""));
    EXPECT_FALSE(containsRightToLeft("hello 123"));
    EXPECT_TRUE(containsRightToLeft(QStringLiteral(u"hi \u05D0")));
    EXPECT_TRUE(containsRightToLeft(QStringLiteral(u"\u0645")));
}

TEST(InputAnimation, shiftedPosition)
{
    const TextChange insertion{.position = 3, .removed = 0, .added = 2};
    EXPECT_EQ(shiftedPosition(2, 1, insertion), 2);
    EXPECT_EQ(shiftedPosition(3, 1, insertion), 5);
    EXPECT_EQ(shiftedPosition(2, 2, insertion), std::nullopt);

    const TextChange deletion{.position = 3, .removed = 1, .added = 0};
    EXPECT_EQ(shiftedPosition(2, 1, deletion), 2);
    EXPECT_EQ(shiftedPosition(3, 1, deletion), std::nullopt);
    EXPECT_EQ(shiftedPosition(4, 1, deletion), 3);
}

TEST(InputAnimation, easedProgress)
{
    EXPECT_DOUBLE_EQ(easedProgress(100, 50, 80), 0.0);
    EXPECT_DOUBLE_EQ(easedProgress(100, 100, 80), 0.0);
    EXPECT_GT(easedProgress(100, 140, 80), 0.5);
    EXPECT_DOUBLE_EQ(easedProgress(100, 180, 80), 1.0);
    EXPECT_DOUBLE_EQ(easedProgress(100, 900, 80), 1.0);
    EXPECT_DOUBLE_EQ(easedProgress(100, 100, 0), 1.0);
}

TEST(InputAnimation, caretGlides)
{
    CaretGlide caret;
    caret.jumpTo({10, 4});
    EXPECT_FALSE(caret.isGliding());

    caret.moveTo({20, 4}, 100, 1000);
    EXPECT_TRUE(caret.isGliding());
    EXPECT_EQ(caret.positionAt(1000), QPointF(10, 4));
    const auto middle = caret.positionAt(1000 + CaretGlide::DURATION / 2);
    EXPECT_GT(middle.x(), 10);
    EXPECT_LT(middle.x(), 20);
    EXPECT_EQ(middle.y(), 4);

    EXPECT_FALSE(caret.isDone(1000 + CaretGlide::DURATION - 1));
    EXPECT_TRUE(caret.isDone(1000 + CaretGlide::DURATION));
    EXPECT_EQ(caret.positionAt(1000 + CaretGlide::DURATION), QPointF(20, 4));

    caret.finish();
    EXPECT_FALSE(caret.isGliding());
    EXPECT_EQ(caret.positionAt(0), QPointF(20, 4));
}

TEST(InputAnimation, caretRetargetsWithoutJumping)
{
    CaretGlide caret;
    caret.jumpTo({0, 0});
    caret.moveTo({10, 0}, 100, 0);

    const auto shown = caret.positionAt(30);
    caret.moveTo({20, 0}, 100, 30);
    EXPECT_EQ(caret.positionAt(30), shown);
    EXPECT_EQ(caret.target(), QPointF(20, 0));

    // the same target doesn't restart the glide
    caret.moveTo({20, 0}, 100, 60);
    EXPECT_TRUE(caret.isDone(30 + CaretGlide::DURATION));
}

TEST(InputAnimation, caretJumps)
{
    CaretGlide caret;
    caret.jumpTo({0, 0});

    // another line
    caret.moveTo({5, 20}, 100, 0);
    EXPECT_FALSE(caret.isGliding());
    EXPECT_EQ(caret.positionAt(0), QPointF(5, 20));

    // too far
    caret.moveTo({200, 20}, 100, 0);
    EXPECT_FALSE(caret.isGliding());
    EXPECT_EQ(caret.positionAt(0), QPointF(200, 20));
}
