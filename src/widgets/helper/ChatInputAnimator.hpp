// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "widgets/helper/InputAnimation.hpp"

#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QTimer>

#include <functional>
#include <vector>

class QPainter;
class QPaintEvent;
class QTextEdit;

namespace chatterino {

/// Animates the caret and single typed or deleted characters of a text edit.
///
/// Everything is painted on top of the text edit. The document, its formats
/// and the cursor are only read.
class ChatInputAnimator : public QObject
{
public:
    explicit ChatInputAnimator(QTextEdit *edit);

    void setEnabled(bool enabled);
    bool isEnabled() const;

    /// Runs `edit`, which should handle one key or input method event, and
    /// animates what it changed.
    void animateEdit(const std::function<void()> &edit, bool animateText);

    /// Paints the text edit, `paintBase` is its regular paint event.
    void paint(QPaintEvent *event,
               const std::function<void(QPaintEvent *)> &paintBase);

    /// Drops all running animations. The caret jumps to its next position.
    void reset();

private:
    /// A character that was just typed
    struct TypedText {
        qsizetype position = 0;
        qsizetype length = 0;
        qint64 start = 0;
    };

    /// Text that was just deleted, in document coordinates
    struct DeletedText {
        QString text;
        QColor color;
        QPointF baseline;
        QRectF rect;
        qint64 start = 0;
    };

    /// Caret position and its line, in document coordinates
    struct CaretGeometry {
        QPointF position;
        qreal height = 0;
        qreal ascent = 0;
    };

    bool isAnimating() const;
    CaretGeometry caretGeometry() const;
    /// Selections, input methods and right-to-left text use the plain caret
    bool canAnimateCursor() const;
    QColor colorBeforeCaret() const;

    void syncCaret();
    void applyChange(const QString &before, const QString &after,
                     const QColor &color, qreal oldLineTop);

    void startTimer();
    void tick();
    void updateAnimatedAreas();

    QPointF scrollOffset() const;
    /// Area of a typed character in viewport coordinates
    QRect typedTextRect(const TypedText &typed) const;
    qreal travelDistance() const;

    QColor caretColor(const QPainter &painter) const;
    /// Paints the text (or placeholder) inside `rect` without a caret
    void paintText(QPainter &painter, const QRect &rect) const;
    void paintDeleted(QPainter &painter, const DeletedText &deleted,
                      qint64 now) const;

    QTextEdit *edit_;
    QTimer timer_;
    QElapsedTimer clock_;

    inputanimation::CaretGlide caret_;
    qreal caretHeight_ = 0;
    int caretIndex_ = 0;
    QRectF paintedCaret_;

    std::vector<TypedText> typed_;
    std::vector<DeletedText> deleted_;

    bool enabled_ = false;
    bool editing_ = false;
    bool caretSynced_ = false;
};

}  // namespace chatterino
