// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/helper/ChatInputAnimator.hpp"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QPaintEngine>
#include <QPainter>
#include <QPaintEvent>
#include <QPalette>
#include <QRect>
#include <QRegion>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextLayout>
#include <QtMath>

#include <algorithm>
#include <utility>

namespace {

using namespace chatterino::inputanimation;

constexpr qint64 TYPED_DURATION = 110;
constexpr qint64 DELETED_DURATION = 140;

constexpr qreal TYPED_START_OPACITY = 0.15;
constexpr qreal DELETED_START_OPACITY = 0.7;

/// How far characters travel vertically, relative to the font height
constexpr qreal TRAVEL = 0.18;

/// Longest caret move that glides, in line heights
constexpr qreal MAX_GLIDE = 6.0;

/// Longest deletion that fades out, enough for ctrl+backspace on a word
constexpr qsizetype MAX_DELETED_LENGTH = 24;
constexpr size_t MAX_ANIMATED_ITEMS = 16;

template <typename T>
void limitItems(std::vector<T> &items)
{
    if (items.size() > MAX_ANIMATED_ITEMS)
    {
        items.erase(items.begin());
    }
}

}  // namespace

namespace chatterino {

ChatInputAnimator::ChatInputAnimator(QTextEdit *edit)
    : edit_(edit)
{
    this->clock_.start();
    this->timer_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&this->timer_, &QTimer::timeout, this, [this] {
        this->tick();
    });

    // Sending, pasting, history, completions etc. don't animate
    QObject::connect(edit->document(), &QTextDocument::contentsChange, this,
                     [this](int /*position*/, int removed, int added) {
                         // Equal lengths are mostly format changes from the
                         // spell checker
                         if (this->enabled_ && !this->editing_ &&
                             removed != added)
                         {
                             this->reset();
                         }
                     });
}

void ChatInputAnimator::setEnabled(bool enabled)
{
    if (this->enabled_ == enabled)
    {
        return;
    }
    this->reset();
    this->enabled_ = enabled;
}

bool ChatInputAnimator::isEnabled() const
{
    return this->enabled_;
}

void ChatInputAnimator::reset()
{
    if (this->isAnimating())
    {
        this->edit_->viewport()->update();
    }
    this->timer_.stop();
    this->typed_.clear();
    this->deleted_.clear();
    this->caret_.finish();
    this->caretSynced_ = false;
}

bool ChatInputAnimator::isAnimating() const
{
    return this->caret_.isGliding() || !this->typed_.empty() ||
           !this->deleted_.empty();
}

void ChatInputAnimator::animateEdit(const std::function<void()> &edit,
                                    bool animateText)
{
    if (!this->enabled_ || this->editing_)
    {
        edit();
        return;
    }

    // Start from where the caret is now, even if it wasn't painted yet
    this->syncCaret();
    const auto before = this->edit_->toPlainText();
    const auto color = this->colorBeforeCaret();
    const auto lineTop = this->caretGeometry().position.y();

    {
        const QScopedValueRollback guard(this->editing_, true);
        edit();
    }

    const auto after = this->edit_->toPlainText();
    if (before != after)
    {
        if (animateText && this->canAnimateCursor())
        {
            this->applyChange(before, after, color, lineTop);
        }
        else
        {
            this->reset();
        }
        this->caretIndex_ = this->edit_->textCursor().position();
    }
    this->syncCaret();

    if (this->isAnimating())
    {
        this->updateAnimatedAreas();
        this->startTimer();
    }
}

void ChatInputAnimator::applyChange(const QString &before,
                                    const QString &after, const QColor &color,
                                    qreal oldLineTop)
{
    const auto change =
        diffText(before, after, this->edit_->textCursor().position());
    const auto now = this->clock_.elapsed();

    const bool typedOne =
        change.added > 0 &&
        isSingleGrapheme(after, change.position, change.added);
    if (change.added > 0 && !typedOne)
    {
        // Pasted, completed, or merged into the previous character
        this->reset();
        return;
    }

    std::vector<TypedText> kept;
    for (auto typed : this->typed_)
    {
        if (const auto shifted =
                shiftedPosition(typed.position, typed.length, change))
        {
            typed.position = *shifted;
            kept.push_back(typed);
        }
    }
    this->typed_ = std::move(kept);

    if (typedOne)
    {
        // These would show through the new character
        if (!this->deleted_.empty())
        {
            this->updateAnimatedAreas();
            this->deleted_.clear();
        }

        if (!after.at(change.position).isSpace())
        {
            this->typed_.push_back({
                .position = change.position,
                .length = change.added,
                .start = now,
            });
            limitItems(this->typed_);
        }
        return;
    }

    const auto removed = before.mid(change.position, change.removed);
    const auto caret = this->caretGeometry();
    if (removed.size() > MAX_DELETED_LENGTH || removed.contains('\n') ||
        removed.trimmed().isEmpty() || containsRightToLeft(removed) ||
        !isGraphemeAligned(before, change.position, change.removed) ||
        caret.position.y() != oldLineTop)
    {
        return;
    }

    const QFontMetricsF metrics(this->edit_->font());
    this->deleted_.push_back({
        .text = removed,
        .color = color,
        .baseline = caret.position + QPointF(0, caret.ascent),
        .rect = QRectF(caret.position,
                       QSizeF(metrics.horizontalAdvance(removed),
                              caret.height)),
        .start = now,
    });
    limitItems(this->deleted_);
}

ChatInputAnimator::CaretGeometry ChatInputAnimator::caretGeometry() const
{
    // This also makes sure the text is laid out
    const auto rect =
        QRectF(this->edit_->cursorRect()).translated(this->scrollOffset());

    const auto cursor = this->edit_->textCursor();
    const auto block = cursor.block();
    const auto *layout = block.layout();
    if (layout != nullptr)
    {
        const auto line = layout->lineForTextPosition(cursor.positionInBlock());
        if (line.isValid())
        {
            return {
                .position = rect.topLeft(),
                .height = line.ascent() + line.descent(),
                .ascent = line.ascent(),
            };
        }
    }

    const QFontMetricsF metrics(this->edit_->font());
    return {
        .position = rect.topLeft(),
        .height = rect.height(),
        .ascent = metrics.ascent(),
    };
}

bool ChatInputAnimator::canAnimateCursor() const
{
    const auto cursor = this->edit_->textCursor();
    if (!this->edit_->hasFocus() || !this->edit_->isEnabled() ||
        this->edit_->isReadOnly() || cursor.hasSelection())
    {
        return false;
    }

    const auto block = cursor.block();
    const auto *layout = block.layout();
    return layout != nullptr && layout->preeditAreaText().isEmpty() &&
           !containsRightToLeft(block.text());
}

QColor ChatInputAnimator::colorBeforeCaret() const
{
    auto color = this->edit_->palette().color(QPalette::Text);
    const auto position = this->edit_->textCursor().position();
    // Reply mentions and messages over the length limit are colored this way
    for (const auto &selection : this->edit_->extraSelections())
    {
        if (selection.format.hasProperty(QTextFormat::ForegroundBrush) &&
            selection.cursor.selectionStart() < position &&
            selection.cursor.selectionEnd() >= position)
        {
            color = selection.format.foreground().color();
        }
    }
    return color;
}

void ChatInputAnimator::syncCaret()
{
    const auto geometry = this->caretGeometry();
    const auto index = this->edit_->textCursor().position();
    const bool animate = this->canAnimateCursor();

    if (!animate || index != this->caretIndex_)
    {
        // The caret was moved without typing
        if (!this->typed_.empty())
        {
            this->updateAnimatedAreas();
            this->typed_.clear();
        }
    }
    this->caretIndex_ = index;
    this->caretHeight_ = geometry.height;

    if (!animate || !this->caretSynced_)
    {
        if (this->caret_.isGliding())
        {
            this->updateAnimatedAreas();
        }
        this->caret_.jumpTo(geometry.position);
        this->caretSynced_ = animate;
        return;
    }

    if (geometry.position != this->caret_.target())
    {
        // Covers the old position in case this ends up as a jump
        if (this->caret_.isGliding())
        {
            this->updateAnimatedAreas();
        }
        else
        {
            this->paintedCaret_ = {};
        }
        this->caret_.moveTo(geometry.position, geometry.height * MAX_GLIDE,
                            this->clock_.elapsed());
        if (this->caret_.isGliding())
        {
            this->startTimer();
        }
    }
}

void ChatInputAnimator::startTimer()
{
    if (this->timer_.isActive())
    {
        return;
    }
    const auto *screen = this->edit_->screen();
    const auto refreshRate = screen != nullptr ? screen->refreshRate() : 60.0;
    this->timer_.start(
        std::clamp(static_cast<int>(1000.0 / std::max(refreshRate, 1.0)), 6,
                   16));
}

void ChatInputAnimator::tick()
{
    // Includes everything that ends now, so its last frame gets replaced
    this->updateAnimatedAreas();

    const auto now = this->clock_.elapsed();
    std::erase_if(this->typed_, [now](const TypedText &typed) {
        return now - typed.start >= TYPED_DURATION;
    });
    std::erase_if(this->deleted_, [now](const DeletedText &deleted) {
        return now - deleted.start >= DELETED_DURATION;
    });
    if (this->caret_.isDone(now))
    {
        this->caret_.finish();
    }

    if (!this->isAnimating())
    {
        this->timer_.stop();
    }
}

void ChatInputAnimator::updateAnimatedAreas()
{
    auto *viewport = this->edit_->viewport();
    const auto offset = this->scrollOffset();
    const auto travel = this->travelDistance();

    for (const auto &typed : this->typed_)
    {
        const auto rect = this->typedTextRect(typed);
        viewport->update(rect.adjusted(-1, 0, 1, qCeil(travel) + 1));
    }

    for (const auto &deleted : this->deleted_)
    {
        // Glyphs can be a bit wider than their advance
        const auto margin = deleted.rect.height() / 4;
        viewport->update(deleted.rect.translated(-offset)
                             .adjusted(-margin, -travel - 1, margin, 1)
                             .toAlignedRect());
    }

    if (this->caret_.isGliding())
    {
        const auto width = std::max(this->edit_->cursorWidth(), 1);
        const QSizeF size(width, this->caretHeight_);
        const auto current =
            QRectF(this->caret_.positionAt(this->clock_.elapsed()), size);
        const auto target = QRectF(this->caret_.target(), size);
        viewport->update(current.united(target)
                             .united(this->paintedCaret_)
                             .translated(-offset)
                             .toAlignedRect()
                             .adjusted(-1, -1, 1, 1));
    }
}

QPointF ChatInputAnimator::scrollOffset() const
{
    return {
        qreal(this->edit_->horizontalScrollBar()->value()),
        qreal(this->edit_->verticalScrollBar()->value()),
    };
}

QRect ChatInputAnimator::typedTextRect(const TypedText &typed) const
{
    const auto *document = this->edit_->document();
    const auto block = document->findBlock(static_cast<int>(typed.position));
    if (!block.isValid() || block.layout() == nullptr)
    {
        return {};
    }

    const auto start = static_cast<int>(typed.position) - block.position();
    const auto end = start + static_cast<int>(typed.length);
    const auto line = block.layout()->lineForTextPosition(start);
    if (!line.isValid() || end > line.textStart() + line.textLength())
    {
        return {};
    }

    const auto origin =
        document->documentLayout()->blockBoundingRect(block).topLeft() -
        this->scrollOffset();
    const auto from = line.cursorToX(start);
    const auto to = line.cursorToX(end);
    const auto left = qRound(origin.x() + std::min(from, to));
    const auto right = qRound(origin.x() + std::max(from, to));
    const auto top = qRound(origin.y() + line.y());
    const auto bottom = qRound(origin.y() + line.y() + line.height());
    return {left, top, right - left, bottom - top};
}

qreal ChatInputAnimator::travelDistance() const
{
    return QFontMetricsF(this->edit_->font()).height() * TRAVEL;
}

void ChatInputAnimator::paint(
    QPaintEvent *event, const std::function<void(QPaintEvent *)> &paintBase)
{
    if (!this->enabled_)
    {
        paintBase(event);
        return;
    }

    this->syncCaret();
    if (!this->isAnimating())
    {
        paintBase(event);
        return;
    }

    const auto now = this->clock_.elapsed();

    // The text edit paints around everything that's animated, so nothing has to
    // be covered up again. That keeps translucent backgrounds working.
    QRegion regular(event->rect());

    // Leaving out the regular caret while the gliding one is shown
    QRegion behindCaret;
    if (this->caret_.isGliding())
    {
        behindCaret = this->edit_->cursorRect().adjusted(-1, -1, 1, 1);
    }

    std::vector<QRect> typedRects;
    typedRects.reserve(this->typed_.size());
    for (const auto &typed : this->typed_)
    {
        const auto rect = this->typedTextRect(typed);
        typedRects.push_back(rect);
        regular -= rect;
        behindCaret -= rect;
    }
    regular -= behindCaret;

    for (const auto &rect : regular)
    {
        QPaintEvent part(rect);
        paintBase(&part);
    }

    QPainter painter(this->edit_->viewport());
    for (const auto &rect : behindCaret)
    {
        this->paintText(painter, rect);
    }
    for (size_t i = 0; i < this->typed_.size(); ++i)
    {
        if (typedRects[i].isEmpty())
        {
            continue;
        }

        const auto progress =
            easedProgress(this->typed_[i].start, now, TYPED_DURATION);
        painter.save();
        painter.setOpacity(TYPED_START_OPACITY +
                           ((1.0 - TYPED_START_OPACITY) * progress));
        painter.translate(0, this->travelDistance() * (1.0 - progress));
        this->paintText(painter, typedRects[i]);
        painter.restore();
    }
    for (const auto &deleted : this->deleted_)
    {
        this->paintDeleted(painter, deleted, now);
    }

    if (this->caret_.isGliding())
    {
        this->paintedCaret_ = {
            this->caret_.positionAt(now),
            QSizeF(std::max(this->edit_->cursorWidth(), 1),
                   this->caretHeight_),
        };
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(this->paintedCaret_.translated(-this->scrollOffset()),
                         this->caretColor(painter));
    }
}

QColor ChatInputAnimator::caretColor(const QPainter &painter) const
{
    const auto palette = this->edit_->palette();
    const auto background = palette.color(QPalette::Base);
    // Qt inverts what's below its caret if the paint engine can do that.
    // Using the same color avoids a flash when the regular caret takes over.
    if (background.alpha() == 255 &&
        painter.paintEngine()->hasFeature(QPaintEngine::RasterOpModes))
    {
        return {255 - background.red(), 255 - background.green(),
                255 - background.blue()};
    }
    return palette.color(QPalette::Text);
}

void ChatInputAnimator::paintText(QPainter &painter, const QRect &rect) const
{
    const auto offset = this->scrollOffset();
    auto *document = this->edit_->document();

    painter.save();
    painter.setClipRect(rect);

    if (document->isEmpty())
    {
        // Same as QTextEdit
        const auto margin = static_cast<int>(document->documentMargin());
        painter.setPen(this->edit_->palette().color(QPalette::PlaceholderText));
        painter.drawText(this->edit_->viewport()->rect().adjusted(
                             margin, margin, -margin, -margin),
                         Qt::AlignTop | Qt::TextWordWrap,
                         this->edit_->placeholderText());
    }
    else
    {
        // Going through the document keeps ligatures, emojis, colors and spell
        // checker underlines the way they will end up
        QAbstractTextDocumentLayout::PaintContext context;
        context.palette = this->edit_->palette();
        context.clip = QRectF(rect).translated(offset);
        for (const auto &selection : this->edit_->extraSelections())
        {
            QAbstractTextDocumentLayout::Selection copy;
            copy.cursor = selection.cursor;
            copy.format = selection.format;
            context.selections.append(copy);
        }
        painter.translate(-offset);
        document->documentLayout()->draw(&painter, context);
    }

    painter.restore();
}

void ChatInputAnimator::paintDeleted(QPainter &painter,
                                     const DeletedText &deleted,
                                     qint64 now) const
{
    const auto progress = easedProgress(deleted.start, now, DELETED_DURATION);

    painter.save();
    painter.setOpacity(DELETED_START_OPACITY * (1.0 - progress));
    painter.setFont(this->edit_->font());
    painter.setPen(deleted.color);
    painter.drawText(deleted.baseline - this->scrollOffset() -
                         QPointF(0, this->travelDistance() * progress),
                     deleted.text);
    painter.restore();
}

}  // namespace chatterino
