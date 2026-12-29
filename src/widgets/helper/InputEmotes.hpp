// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <QFont>
#include <QSizeF>
#include <QString>
#include <QTextCharFormat>

#include <functional>
#include <memory>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

/// A word in the chat box that's drawn as its emote
struct InputEmote {
    int start = 0;
    int length = 0;
    EmotePtr emote;
    QSizeF size;

    bool operator==(const InputEmote &other) const = default;
};

struct InputWord {
    int start = 0;
    int length = 0;
};

/// All words the caret isn't touching. With a selection the caret is ignored.
std::vector<InputWord> finishedWords(const QString &text, int caret,
                                     bool hasSelection);

/// Shrinks the text of an emote to nothing and makes it as wide as the emote.
/// The text itself stays, so sending, copying and undoing aren't affected.
QTextCharFormat inputEmoteFormat(const QFont &font, const QString &word,
                                 qreal width);

}  // namespace chatterino
