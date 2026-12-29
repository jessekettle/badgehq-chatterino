// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "widgets/helper/InputEmotes.hpp"

#include <QRegularExpression>
#include <QString>
#include <QSyntaxHighlighter>

#include <concepts>
#include <memory>

class QTextDocument;

namespace chatterino {

class Channel;
class TwitchChannel;
class KickChannel;
class YouTubeChannel;
class SpellChecker;

namespace inputhighlight::detail {

QRegularExpression wordRegex();

}

class InputHighlighter : public QSyntaxHighlighter
{
public:
    InputHighlighter(SpellChecker &spellChecker, QObject *parent);
    ~InputHighlighter() override;
    InputHighlighter(const InputHighlighter &) = delete;
    InputHighlighter(InputHighlighter &&) = delete;
    InputHighlighter &operator=(const InputHighlighter &) = delete;
    InputHighlighter &operator=(InputHighlighter &&) = delete;

    void setChannel(const std::shared_ptr<Channel> &channel);
    void setCheckSpelling(bool check);

    /// The emote `word` turns into when it's sent
    EmotePtr findEmote(const QString &word) const;
    /// Hides the text of these words, the chat box draws the emotes
    void setInputEmotes(const std::vector<InputEmote> &emotes,
                        const QFont &font);

    std::vector<QString> getSpellCheckedWords(const QString &text);

    QStringView getWordAt(QStringView text, qsizetype pos);

protected:
    void highlightBlock(const QString &text) override;

private:

    void visitWords(
        const QString &text,
        std::invocable< const QString &, qsizetype,
                       qsizetype> auto &&cb);

    struct HiddenWord {
        int start;
        int length;
        QTextCharFormat format;
    };

    SpellChecker &spellChecker;
    QTextCharFormat spellFmt;
    std::vector<HiddenWord> hiddenWords;
    bool checkSpelling = true;
    bool isTikTok = false;

    std::weak_ptr<TwitchChannel> channel;
    std::weak_ptr<KickChannel> kickChannel;
    std::weak_ptr<YouTubeChannel> youtubeChannel;

    QRegularExpression wordRegex;
    QRegularExpression tokenRegex;
};

}
