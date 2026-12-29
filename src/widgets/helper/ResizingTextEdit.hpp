// SPDX-FileCopyrightText: 2017 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "widgets/helper/ChatInputAnimator.hpp"
#include "widgets/helper/InputEmotes.hpp"

#include <pajlada/signals/signal.hpp>
#include <pajlada/signals/signalholder.hpp>
#include <QCompleter>
#include <QKeyEvent>
#include <QPointer>
#include <QTextEdit>
#include <QTimer>

namespace chatterino {

class InputHighlighter;
class TabCompletionModel;

class ResizingTextEdit : public QTextEdit
{
public:
    ResizingTextEdit();
    ~ResizingTextEdit() override;

    void insertFromMimeData(const QMimeData *source) override;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    bool hasHeightForWidth() const override;
    bool isFirstWord() const;
    /// Ignore this prefix when determining the first word for completion.
    void setIgnoredCompletionPrefix(const QString &prefix);

    pajlada::Signals::Signal<QKeyEvent *> keyPressed;
    pajlada::Signals::NoArgSignal focused;
    pajlada::Signals::NoArgSignal focusLost;
    pajlada::Signals::Signal<const QMimeData *> imagePasted;
    pajlada::Signals::Signal<const QString &, QTextCursor> urlPasted;
    pajlada::Signals::Signal<QMenu *, QPoint> contextMenuRequested;
    pajlada::Signals::Signal<TabCompletionModel *, int> tabCompletionChanged;
    pajlada::Signals::NoArgSignal tabCompletionHidden;

    void setCompleter(QCompleter *c);

    void resetCompletion();
    bool selectCompletionRow(int row);
    void setGhostText(QString text);
    const QString &ghostText() const;

    /// Finished emotes are drawn as pictures once this is set
    void setInputHighlighter(InputHighlighter *highlighter);
    void updateInputEmotes();

protected:
    int heightForWidth(int) const override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

    bool canInsertFromMimeData(const QMimeData *source) const override;

    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    qreal documentHeightForWidth(int width) const;
    void invalidateAncestorLayouts();
    void finishCompletion();
    void paintInputEmotes(QPaintEvent *event);
    qreal inputEmoteHeight() const;

    QString textUnderCursor(bool *hadSpace = nullptr) const;

    QCompleter *completer_ = nullptr;
    QString ignoredCompletionPrefix_;
    pajlada::Signals::SignalHolder connections_;

    bool completionInProgress_ = false;
    QString ghostText_;
    ChatInputAnimator animator_{this};

    QPointer<InputHighlighter> highlighter_;
    std::vector<InputEmote> inputEmotes_;
    /// Waits for pictures to load and moves animated ones
    QTimer emoteTimer_;
    bool emotesLoading_ = false;

    bool eventFilter(QObject *obj, QEvent *event) override;

private Q_SLOTS:
    void insertCompletion(const QString &completion);
};

}
