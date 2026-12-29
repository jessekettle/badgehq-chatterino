// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/helper/InputEmotes.hpp"

#include "Test.hpp"

#include <QGuiApplication>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>

using namespace chatterino;

namespace {

QStringList words(const QString &text, int caret, bool hasSelection = false)
{
    QStringList out;
    for (const auto &word : finishedWords(text, caret, hasSelection))
    {
        out.append(text.mid(word.start, word.length));
    }
    return out;
}

}  // namespace

TEST(InputEmotes, waitsUntilTheWordIsFinished)
{
    EXPECT_EQ(words("Kappa", 5), QStringList{});
    EXPECT_EQ(words("Kappa ", 6), QStringList{"Kappa"});
    EXPECT_EQ(words("Kappa hi", 8), QStringList{"Kappa"});
    EXPECT_EQ(words("", 0), QStringList{});
    EXPECT_EQ(words("   ", 1), QStringList{});
}

TEST(InputEmotes, showsTheNameAgainAtTheCaret)
{
    const QString text = "one Kappa two";
    EXPECT_EQ(words(text, 4), (QStringList{"one", "two"}));
    EXPECT_EQ(words(text, 6), (QStringList{"one", "two"}));
    EXPECT_EQ(words(text, 9), (QStringList{"one", "two"}));
    EXPECT_EQ(words(text, 13), (QStringList{"one", "Kappa"}));
}

TEST(InputEmotes, selectingKeepsThePictures)
{
    EXPECT_EQ(words("Kappa Keepo", 11, true), (QStringList{"Kappa", "Keepo"}));
}

TEST(InputEmotes, takesTheWidthOfTheEmote)
{
    // fonts need an application
    int argc = 1;
    char name[] = "test";
    char *argv[] = {name, nullptr};
    const QGuiApplication app(argc, argv);

    for (const QString word : {"D:", "Kappa", "aVeryLongEmoteNameiiiiii"})
    {
        for (const qreal width : {18.0, 24.0, 70.0})
        {
            QFont font;
            font.setPixelSize(14);
            QTextDocument document;
            document.setDefaultFont(font);
            document.setPlainText("hi " + word + " there");
            const auto height = document.size().height();

            QTextCursor cursor(&document);
            cursor.setPosition(3);
            cursor.setPosition(3 + static_cast<int>(word.size()),
                               QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(inputEmoteFormat(font, word, width));

            EXPECT_EQ(document.toPlainText(), "hi " + word + " there");
            EXPECT_EQ(document.size().height(), height);
            const auto line = document.firstBlock().layout()->lineAt(0);
            EXPECT_NEAR(line.cursorToX(3 + static_cast<int>(word.size())) -
                            line.cursorToX(3),
                        width, 2.0)
                << word.toStdString();
        }
    }
}
