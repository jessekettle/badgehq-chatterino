// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <QPointF>
#include <QString>
#include <QStringView>

#include <optional>

/// Widget-independent parts of the chat input animation.
namespace chatterino::inputanimation {

/// `removed` characters at `position` were replaced with `added` new ones.
struct TextChange {
    qsizetype position = 0;
    qsizetype removed = 0;
    qsizetype added = 0;

    bool operator==(const TextChange &) const = default;
};

/// Finds the changed range between two texts.
///
/// `caret` is the caret position in `after`. It settles which one of several
/// equal letters was typed or deleted ("hel|lo" vs. "hell|o").
TextChange diffText(QStringView before, QStringView after, qsizetype caret);

/// True if the range starts and ends on grapheme boundaries of `text`.
bool isGraphemeAligned(const QString &text, qsizetype position,
                       qsizetype length);

/// True if the range is exactly one full grapheme cluster of `text`.
bool isSingleGrapheme(const QString &text, qsizetype position,
                      qsizetype length);

/// True if any character in `text` is written right to left.
bool containsRightToLeft(const QString &text);

/// Moves a range that starts at `position` along with an edit.
/// Returns nothing if the edit touched the range.
std::optional<qsizetype> shiftedPosition(qsizetype position, qsizetype length,
                                         const TextChange &change);

/// Progress from 0 to 1, clamped, decelerating.
qreal easedProgress(qint64 start, qint64 now, qint64 duration);

/// The caret's way to its current spot. Times are in milliseconds.
class CaretGlide
{
public:
    static constexpr qint64 DURATION = 90;

    /// Goes straight to `target`
    void jumpTo(QPointF target);

    /// Glides to `target` from wherever the caret is shown at `now`.
    /// Jumps if the target is on another line or further than `maxDistance`.
    void moveTo(QPointF target, qreal maxDistance, qint64 now);

    QPointF positionAt(qint64 now) const;
    QPointF target() const;

    /// True until `finish` or a jump, so the last frame can be painted.
    bool isGliding() const;
    bool isDone(qint64 now) const;
    void finish();

private:
    QPointF from_;
    QPointF target_;
    qint64 start_ = 0;
    bool gliding_ = false;
};

}  // namespace chatterino::inputanimation
