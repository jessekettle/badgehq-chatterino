// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/helper/InputAnimation.hpp"

#include <QChar>
#include <QList>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <cmath>

namespace chatterino::inputanimation {

TextChange diffText(QStringView before, QStringView after, qsizetype caret)
{
    const auto shorter = std::min(before.size(), after.size());
    qsizetype suffix = 0;
    qsizetype prefix = 0;

    const auto extendSuffix = [&](qsizetype limit) {
        while (suffix < limit && before[before.size() - 1 - suffix] ==
                                     after[after.size() - 1 - suffix])
        {
            ++suffix;
        }
    };

    // Text behind the caret usually didn't change, so match that first
    const auto behindCaret =
        after.size() - std::clamp<qsizetype>(caret, 0, after.size());
    extendSuffix(std::min(shorter, behindCaret));

    while (prefix < shorter - suffix && before[prefix] == after[prefix])
    {
        ++prefix;
    }

    // The edit might have been somewhere in front of the caret
    extendSuffix(shorter - prefix);

    return {
        .position = prefix,
        .removed = before.size() - prefix - suffix,
        .added = after.size() - prefix - suffix,
    };
}

bool isGraphemeAligned(const QString &text, qsizetype position,
                       qsizetype length)
{
    if (position < 0 || length <= 0 || position + length > text.size())
    {
        return false;
    }

    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    finder.setPosition(position);
    if (!finder.isAtBoundary())
    {
        return false;
    }
    finder.setPosition(position + length);
    return finder.isAtBoundary();
}

bool isSingleGrapheme(const QString &text, qsizetype position,
                      qsizetype length)
{
    if (!isGraphemeAligned(text, position, length))
    {
        return false;
    }

    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    finder.setPosition(position);
    return finder.toNextBoundary() == position + length;
}

bool containsRightToLeft(const QString &text)
{
    const auto codepoints = text.toUcs4();
    return std::any_of(
        codepoints.begin(), codepoints.end(), [](auto codepoint) {
            switch (QChar::direction(static_cast<char32_t>(codepoint)))
            {
                case QChar::DirR:
                case QChar::DirAL:
                case QChar::DirAN:
                case QChar::DirRLE:
                case QChar::DirRLO:
                case QChar::DirRLI:
                    return true;
                default:
                    return false;
            }
        });
}

std::optional<qsizetype> shiftedPosition(qsizetype position, qsizetype length,
                                         const TextChange &change)
{
    if (position + length <= change.position)
    {
        return position;
    }
    if (position >= change.position + change.removed)
    {
        return position + change.added - change.removed;
    }
    return std::nullopt;
}

qreal easedProgress(qint64 start, qint64 now, qint64 duration)
{
    if (duration <= 0)
    {
        return 1.0;
    }
    const auto left =
        1.0 - std::clamp(qreal(now - start) / qreal(duration), 0.0, 1.0);
    return 1.0 - (left * left * left);
}

void CaretGlide::jumpTo(QPointF target)
{
    this->from_ = target;
    this->target_ = target;
    this->gliding_ = false;
}

void CaretGlide::moveTo(QPointF target, qreal maxDistance, qint64 now)
{
    if (target == this->target_)
    {
        return;
    }

    const auto current = this->positionAt(now);
    if (target.y() != this->target_.y() ||
        std::abs(target.x() - current.x()) > maxDistance)
    {
        this->jumpTo(target);
        return;
    }

    this->from_ = current;
    this->target_ = target;
    this->start_ = now;
    this->gliding_ = true;
}

QPointF CaretGlide::positionAt(qint64 now) const
{
    if (!this->gliding_)
    {
        return this->target_;
    }
    return this->from_ + (this->target_ - this->from_) *
                             easedProgress(this->start_, now, DURATION);
}

QPointF CaretGlide::target() const
{
    return this->target_;
}

bool CaretGlide::isGliding() const
{
    return this->gliding_;
}

bool CaretGlide::isDone(qint64 now) const
{
    return !this->gliding_ || now - this->start_ >= DURATION;
}

void CaretGlide::finish()
{
    this->jumpTo(this->target_);
}

}  // namespace chatterino::inputanimation
