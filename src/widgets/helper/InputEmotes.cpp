// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/helper/InputEmotes.hpp"

#include <QFontMetricsF>

#include <algorithm>

namespace chatterino {

std::vector<InputWord> finishedWords(const QString &text, int caret,
                                     bool hasSelection)
{
    std::vector<InputWord> words;
    const auto size = static_cast<int>(text.size());
    int start = 0;
    while (start < size)
    {
        if (text.at(start).isSpace())
        {
            ++start;
            continue;
        }
        int end = start;
        while (end < size && !text.at(end).isSpace())
        {
            ++end;
        }
        if (hasSelection || caret < start || caret > end)
        {
            words.push_back({.start = start, .length = end - start});
        }
        start = end;
    }
    return words;
}

QTextCharFormat inputEmoteFormat(const QFont &font, const QString &word,
                                 qreal width)
{
    QFont tiny(font);
    tiny.setPixelSize(1);
    tiny.setLetterSpacing(QFont::AbsoluteSpacing, 0);
    const auto natural = QFontMetricsF(tiny).horizontalAdvance(word);
    const auto count = std::max<qsizetype>(word.size(), 1);

    QTextCharFormat format;
    format.setProperty(QTextFormat::FontPixelSize, 1);
    format.setFontLetterSpacingType(QFont::AbsoluteSpacing);
    format.setFontLetterSpacing((width - natural) / static_cast<qreal>(count));
    format.setForeground(Qt::transparent);
    return format;
}

}  // namespace chatterino
