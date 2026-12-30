#include "widgets/dialogs/BadgeHQOrderView.hpp"

#include "Application.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "providers/badgehq/BadgeHQData.hpp"
#include "providers/seventv/paints/Paint.hpp"
#include "singletons/Settings.hpp"
#include "singletons/Theme.hpp"
#include "widgets/dialogs/UserPaintsView.hpp"

#include <QCheckBox>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

namespace chatterino {

using namespace Qt::StringLiterals;

namespace {

const QColor ACCENT{0xa9, 0x70, 0xff};
const QColor DANGER{0xff, 0x5c, 0x6c};

/// Kept while the app is open, only about what the list shows
struct {
    bool hideOff = false;
    bool hideUnowned = false;
    bool hideNotWorn = false;
} listView;

/// The saved name for "homies", which also means both kinds
QString offKey(const QString &id)
{
    return id == u"homies" ? u"homies-custom"_s : id;
}

QPixmap logoOf(const QString &id)
{
    return getApp()->getBadgeHQBadges()->logo(id);
}

}  // namespace

/// Tiles you drag into order, the others slide out of the way. A click picks.
class BadgeLogoRow final : public QWidget
{
public:
    struct Tile {
        QString id;
        QString name;
        bool off = false;
        bool worn = true;
        QPointF pos;
    };

    std::function<void(const QStringList &)> onMoved;
    std::function<void(const QString &)> onPicked;

    explicit BadgeLogoRow(QWidget *parent)
        : QWidget(parent)
    {
        this->setMouseTracking(true);
        this->setFocusPolicy(Qt::StrongFocus);
        this->setAccessibleName("Badge order");
        this->timer_.setInterval(16);
        QObject::connect(&this->timer_, &QTimer::timeout, this, [this] {
            this->slide();
        });
    }

    void setTiles(std::vector<Tile> tiles)
    {
        // the same ones in another order slide, new ones are just there
        const bool same =
            tiles.size() == this->tiles_.size() &&
            std::ranges::all_of(tiles, [this](const Tile &tile) {
                return std::ranges::find(this->tiles_, tile.id, &Tile::id) !=
                       this->tiles_.end();
            });
        for (size_t i = 0; i < tiles.size(); i++)
        {
            const auto was = std::ranges::find(this->tiles_, tiles[i].id,
                                               &Tile::id);
            tiles[i].pos = same && was != this->tiles_.end()
                               ? was->pos
                               : this->slot(static_cast<int>(i));
        }
        this->tiles_ = std::move(tiles);
        this->fit();
        this->start();
    }

    void setUiScale(float scale)
    {
        this->scale_ = scale;
        this->fit();
        this->settle();
    }

    void setName(const QString &name, std::shared_ptr<Paint> paint,
                 const QColor &color)
    {
        this->name_ = name;
        this->paint_ = std::move(paint);
        this->color_ = color;
        this->fit();
        this->update();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        this->fit();
        this->settle();
    }

    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto line = this->line();
        painter.setPen(QPen(line, 1));
        painter.setBrush(getTheme()->splits.input.background);
        painter.drawRoundedRect(QRectF(this->rect()).adjusted(.5, .5, -.5, -.5),
                                this->px(8), this->px(8));

        for (size_t i = 0; i < this->tiles_.size(); i++)
        {
            if (static_cast<int>(i) != this->lifted_)
            {
                this->paintTile(painter, static_cast<int>(i));
            }
        }
        if (this->lifted_ >= 0)
        {
            this->paintTile(painter, this->lifted_);
        }
        if (!this->tiles_.empty() && !this->name_.isEmpty())
        {
            const auto place = this->namePlace();
            painter.drawPixmap(
                place.topLeft(),
                paintedName(this->name_, this->paint_.get(), this->nameFont(),
                            this->color_, place.size(),
                            this->devicePixelRatioF()));
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        const auto at = this->tileAt(event->position());
        if (event->button() != Qt::LeftButton || at < 0)
        {
            QWidget::mousePressEvent(event);
            return;
        }
        this->pressed_ = at;
        this->pressedAt_ = event->position();
        this->grab_ = event->position() - this->slot(at);
        this->focused_ = -1;
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (this->pressed_ < 0)
        {
            const auto at = this->tileAt(event->position());
            if (at != this->hovered_)
            {
                this->hovered_ = at;
                this->setCursor(at < 0 ? Qt::ArrowCursor : Qt::OpenHandCursor);
                this->setToolTip(
                    at < 0 ? QString{}
                           : this->describe(
                                 this->tiles_[static_cast<size_t>(at)]));
                this->update();
            }
            return;
        }
        if (this->lifted_ < 0)
        {
            const auto moved = event->position() - this->pressedAt_;
            if (std::hypot(moved.x(), moved.y()) < 6)
            {
                return;
            }
            this->lifted_ = this->pressed_;
            this->setCursor(Qt::ClosedHandCursor);
            QToolTip::hideText();
        }

        auto &held = this->tiles_[static_cast<size_t>(this->lifted_)];
        held.pos = event->position() - this->grab_;
        // the place nearest to it
        int best = this->lifted_;
        double nearest = std::numeric_limits<double>::max();
        for (int i = 0; i < static_cast<int>(this->tiles_.size()); i++)
        {
            const auto away = this->slot(i) - held.pos;
            const auto distance = QPointF::dotProduct(away, away);
            if (distance < nearest)
            {
                nearest = distance;
                best = i;
            }
        }
        this->move(this->lifted_, best);
        this->lifted_ = best;
        this->start();
        this->update();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        const auto pressed = std::exchange(this->pressed_, -1);
        if (event->button() != Qt::LeftButton || pressed < 0)
        {
            QWidget::mouseReleaseEvent(event);
            return;
        }
        if (std::exchange(this->lifted_, -1) >= 0)
        {
            this->setCursor(Qt::OpenHandCursor);
            this->start();
            if (this->onMoved)
            {
                this->onMoved(this->order());
            }
            return;
        }
        this->pick(pressed);
    }

    void leaveEvent(QEvent *event) override
    {
        this->hovered_ = -1;
        this->update();
        QWidget::leaveEvent(event);
    }

    void focusInEvent(QFocusEvent *event) override
    {
        if (event->reason() == Qt::TabFocusReason ||
            event->reason() == Qt::BacktabFocusReason)
        {
            this->focused_ = this->tiles_.empty() ? -1 : 0;
        }
        this->update();
        QWidget::focusInEvent(event);
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        this->focused_ = -1;
        this->update();
        QWidget::focusOutEvent(event);
    }

    // Left and right pick a tile, with Ctrl they move it
    void keyPressEvent(QKeyEvent *event) override
    {
        const auto last = static_cast<int>(this->tiles_.size()) - 1;
        const int step = event->key() == Qt::Key_Left    ? -1
                         : event->key() == Qt::Key_Right ? 1
                                                         : 0;
        if (step != 0 && last >= 0)
        {
            const auto from = std::clamp(this->focused_, 0, last);
            const auto to = std::clamp(from + step, 0, last);
            this->focused_ = to;
            if (event->modifiers().testFlag(Qt::ControlModifier) && from != to)
            {
                this->move(from, to);
                this->start();
                if (this->onMoved)
                {
                    this->onMoved(this->order());
                }
            }
            this->update();
            return;
        }
        if (event->key() == Qt::Key_Space && this->focused_ >= 0)
        {
            this->pick(this->focused_);
            return;
        }
        QWidget::keyPressEvent(event);
    }

private:
    int px(double size) const
    {
        return std::max(1, qRound(size * this->scale_));
    }

    QColor line() const
    {
        return getTheme()->isLightTheme() ? QColor(0, 0, 0, 46)
                                          : QColor(255, 255, 255, 46);
    }

    int columns() const
    {
        const auto step = this->px(38) + this->px(6);
        return std::max(1, (this->width() - (2 * this->px(10)) + this->px(6)) /
                               step);
    }

    QPointF slot(int index) const
    {
        const auto step = this->px(38) + this->px(6);
        const auto columns = this->columns();
        return {double(this->px(10) + ((index % columns) * step)),
                double(this->px(10) + ((index / columns) * step))};
    }

    QFont nameFont() const
    {
        auto font = this->font();
        font.setBold(true);
        return font;
    }

    /// After the last logo, on a line of its own if it doesn't fit there
    QRect namePlace() const
    {
        const auto last =
            this->slot(static_cast<int>(this->tiles_.size()) - 1).toPoint();
        const auto size = this->px(38);
        const auto right = this->width() - this->px(10);
        const auto width =
            QFontMetrics(this->nameFont()).horizontalAdvance(this->name_) +
            this->px(8);
        QPoint at(last.x() + size + this->px(8), last.y());
        if (at.x() + width > right)
        {
            at = {this->px(8), last.y() + size + this->px(6)};
        }
        return {at, QSize(std::min(width, right - at.x()), size)};
    }

    int tileAt(const QPointF &pos) const
    {
        const auto size = this->px(38);
        for (int i = 0; i < static_cast<int>(this->tiles_.size()); i++)
        {
            if (QRectF(this->slot(i), QSizeF(size, size)).contains(pos))
            {
                return i;
            }
        }
        return -1;
    }

    QString describe(const Tile &tile) const
    {
        return tile.name + (tile.off     ? u" (disabled)"_s
                            : !tile.worn ? u" (not wearing one)"_s
                                         : QString{});
    }

    QStringList order() const
    {
        QStringList ids;
        for (const auto &tile : this->tiles_)
        {
            ids.append(tile.id);
        }
        return ids;
    }

    void pick(int index)
    {
        if (index < static_cast<int>(this->tiles_.size()) && this->onPicked)
        {
            const auto id = this->tiles_[static_cast<size_t>(index)].id;
            this->onPicked(id);
        }
    }

    void move(int from, int to)
    {
        if (from < to)
        {
            std::rotate(this->tiles_.begin() + from,
                        this->tiles_.begin() + from + 1,
                        this->tiles_.begin() + to + 1);
        }
        else if (from > to)
        {
            std::rotate(this->tiles_.begin() + to, this->tiles_.begin() + from,
                        this->tiles_.begin() + from + 1);
        }
    }

    void fit()
    {
        const auto count = std::max<int>(1, static_cast<int>(
                                                this->tiles_.size()));
        auto height =
            qRound(this->slot(count - 1).y()) + this->px(38) + this->px(10);
        if (!this->tiles_.empty() && !this->name_.isEmpty())
        {
            height =
                std::max(height, this->namePlace().bottom() + 1 + this->px(10));
        }
        if (this->minimumHeight() != height || this->maximumHeight() != height)
        {
            this->setFixedHeight(height);
        }
    }

    void settle()
    {
        for (size_t i = 0; i < this->tiles_.size(); i++)
        {
            if (static_cast<int>(i) != this->lifted_)
            {
                this->tiles_[i].pos = this->slot(static_cast<int>(i));
            }
        }
        this->timer_.stop();
        this->update();
    }

    void start()
    {
        if (!getSettings()->smoothAnimations)
        {
            this->settle();
            return;
        }
        if (!this->timer_.isActive())
        {
            this->clock_.start();
            this->timer_.start();
        }
        this->update();
    }

    void slide()
    {
        const auto passed = static_cast<double>(this->clock_.restart());
        const auto part = 1 - std::exp(-passed / 45);
        bool moving = false;
        for (size_t i = 0; i < this->tiles_.size(); i++)
        {
            if (static_cast<int>(i) == this->lifted_)
            {
                continue;
            }
            auto &pos = this->tiles_[i].pos;
            const auto left = this->slot(static_cast<int>(i)) - pos;
            if (std::hypot(left.x(), left.y()) < 0.5)
            {
                pos += left;
                continue;
            }
            pos += left * part;
            moving = true;
        }
        if (!moving)
        {
            this->timer_.stop();
        }
        this->update();
    }

    void paintTile(QPainter &painter, int index)
    {
        const auto &tile = this->tiles_[static_cast<size_t>(index)];
        const bool lifted = index == this->lifted_;
        const auto size = double(this->px(38));
        QRectF rect(tile.pos, QSizeF(size, size));

        painter.save();
        if (lifted)
        {
            painter.translate(rect.center());
            painter.scale(1.12, 1.12);
            painter.translate(-rect.center());
        }
        const bool focused = index == this->focused_ && this->hasFocus();
        const bool missing = !tile.off && !tile.worn;
        painter.setOpacity(missing ? (lifted ? 0.8 : 0.4) : 1);
        painter.setPen(QPen(tile.off ? DANGER
                            : lifted || focused || index == this->hovered_
                                ? ACCENT
                                : this->line(),
                            focused ? 2 : 1));
        painter.setBrush(getTheme()->isLightTheme() ? QColor(0xff, 0xff, 0xff)
                                                    : QColor(0x1c, 0x1a, 0x24));
        painter.drawRoundedRect(rect.adjusted(.5, .5, -.5, -.5), this->px(9),
                                this->px(9));

        const auto inset = double(this->px(7));
        const auto place = rect.adjusted(inset, inset, -inset, -inset);
        if (tile.off)
        {
            painter.setOpacity(0.35);
        }
        if (const auto logo = logoOf(tile.id); !logo.isNull())
        {
            painter.drawPixmap(place, logo, logo.rect());
        }
        else
        {
            // newer than this app
            auto font = this->font();
            font.setPixelSize(this->px(17));
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(getTheme()->window.text);
            painter.drawText(place, Qt::AlignCenter,
                             tile.name.left(1).toUpper());
        }
        if (tile.off)
        {
            painter.setOpacity(1);
            painter.setPen(QPen(DANGER, this->px(3), Qt::SolidLine,
                                Qt::RoundCap));
            painter.drawLine(place.bottomLeft(), place.topRight());
        }
        painter.restore();
    }

    std::vector<Tile> tiles_;
    QString name_;
    std::shared_ptr<Paint> paint_;
    QColor color_;
    float scale_ = 1;
    int hovered_ = -1;
    int focused_ = -1;
    int pressed_ = -1;
    int lifted_ = -1;
    QPointF pressedAt_;
    QPointF grab_;
    QTimer timer_;
    QElapsedTimer clock_;
};

BadgeHQOrderView::BadgeHQOrderView(QWidget *parent)
    : QWidget(parent)
{
    const auto text = [this](const QString &value) {
        auto *label = new QLabel(value, this);
        label->setWordWrap(true);
        label->setTextFormat(Qt::RichText);
        return label;
    };

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 8, 8);
    layout->setSpacing(0);
    layout->addWidget(text(u"<b>Reorder:</b> drag the logos into the order you "
                           "want your badges in."_s));
    layout->addSpacing(4);
    layout->addWidget(text(u"<b>Disable:</b> click a logo to take that badge "
                           "off your name. Click it again to bring it "
                           "back."_s));
    layout->addSpacing(8);
    layout->addWidget(text(
        u"Once saved, everyone sees the change on your profile, in Discord and "
        "the chat bot, and in Twitch chat if they use BadgeHQ. Disabled badges "
        "still show on your profile as badges you own."_s));
    layout->addSpacing(12);

    const auto box = [this](const QString &name, bool on) {
        auto *check = new QCheckBox(name, this);
        check->setChecked(on);
        return check;
    };
    this->custom_ = box(u"Custom order"_s, false);
    this->custom_->setToolTip("When off, everyone sees your badges in the "
                              "normal order. Your own order is kept.");
    layout->addWidget(this->custom_);
    layout->addSpacing(8);

    this->hideOff_ = box(u"Hide disabled"_s, listView.hideOff);
    this->hideUnowned_ = box(u"Hide unowned"_s, listView.hideUnowned);
    this->hideNotWorn_ = box(u"Hide not wearing"_s, listView.hideNotWorn);
    auto *hide = new QHBoxLayout;
    hide->setSpacing(16);
    hide->addWidget(this->hideOff_);
    hide->addWidget(this->hideUnowned_);
    hide->addWidget(this->hideNotWorn_);
    hide->addStretch();
    layout->addLayout(hide);
    layout->addSpacing(10);

    this->row_ = new BadgeLogoRow(this);
    layout->addWidget(this->row_);
    layout->addSpacing(10);

    this->status_ = text({});
    this->status_->setObjectName(u"VanityHint"_s);
    this->status_->setTextFormat(Qt::PlainText);
    this->bringBack_ = new QPushButton("Bring it back", this);
    auto *said = new QHBoxLayout;
    said->setSpacing(10);
    said->addWidget(this->status_, 1);
    said->addWidget(this->bringBack_, 0, Qt::AlignTop);
    layout->addLayout(said);
    layout->addSpacing(14);

    auto *note = text(
        u"Chatterino, 7TV, FFZ and other apps draw their own badges, so people "
        "using them may still see ones you've disabled here."_s);
    note->setObjectName(u"VanityHint"_s);
    layout->addWidget(note);
    layout->addStretch();

    const auto look = [this](QCheckBox *check, bool &setting) {
        QObject::connect(check, &QCheckBox::toggled, this,
                         [this, &setting](bool on) {
                             setting = on;
                             this->say({});
                             this->refresh();
                         });
    };
    look(this->hideOff_, listView.hideOff);
    look(this->hideUnowned_, listView.hideUnowned);
    look(this->hideNotWorn_, listView.hideNotWorn);

    QObject::connect(this->custom_, &QCheckBox::toggled, this, [this](bool on) {
        this->look_.custom = on;
        this->say({});
        this->changed();
    });
    QObject::connect(this->bringBack_, &QPushButton::clicked, this, [this] {
        const auto id = this->vanished_;
        this->toggle(id);
    });
    this->row_->onMoved = [this](const QStringList &moved) {
        // hidden ones stay exactly where they were
        const auto base = this->look_.custom ? this->look_.order
                                             : this->sources_.normalOrder;
        this->look_.order = badgehq::putBack(base, moved);
        this->look_.custom = true;
        this->say({});
        this->changed();
    };
    this->row_->onPicked = [this](const QString &id) {
        this->toggle(id);
    };
    this->setMessage({});
}

void BadgeHQOrderView::setLook(Look look, Sources sources)
{
    this->sources_ = std::move(sources);
    look.order = look.order.isEmpty()
                     ? this->sources_.normalOrder
                     : badgehq::cleanOrder(look.order,
                                           this->sources_.normalOrder);
    // "homies" is saved for both kinds at once
    if (look.off.remove(u"homies"_s))
    {
        look.off.insert(u"homies-custom"_s);
        look.off.insert(u"homies-sup"_s);
    }
    this->look_ = std::move(look);
    this->saved_ = this->look_;
    this->loaded_ = true;
    this->say({});
    this->refresh();
}

void BadgeHQOrderView::setSaved(const Look &look)
{
    this->saved_ = look;
    this->say({});
}

const BadgeHQOrderView::Look &BadgeHQOrderView::look() const
{
    return this->look_;
}

bool BadgeHQOrderView::isLoaded() const
{
    return this->loaded_;
}

bool BadgeHQOrderView::orderChanged() const
{
    return this->look_.custom != this->saved_.custom ||
           (this->look_.custom && this->look_.order != this->saved_.order);
}

bool BadgeHQOrderView::offChanged() const
{
    return this->look_.off != this->saved_.off;
}

void BadgeHQOrderView::setMessage(const QString &message)
{
    this->said_ = message;
    this->vanished_.clear();
    this->refresh();
}

void BadgeHQOrderView::setName(const QString &name,
                               std::shared_ptr<Paint> paint,
                               const QColor &color)
{
    this->row_->setName(name, std::move(paint), color);
}

void BadgeHQOrderView::reset()
{
    this->look_.order = this->sources_.normalOrder;
    this->say(u"Back in the normal order. Press Save to keep it."_s);
    this->changed();
}

bool BadgeHQOrderView::canReset() const
{
    return this->loaded_ && this->look_.custom &&
           this->look_.order != this->sources_.normalOrder;
}

void BadgeHQOrderView::setUiScale(float scale)
{
    this->row_->setUiScale(scale);
}

bool BadgeHQOrderView::isWorn(const QString &id) const
{
    return this->sources_.worn.contains(id);
}

QStringList BadgeHQOrderView::shown() const
{
    QStringList ids;
    for (const auto &id : this->look_.custom ? this->look_.order
                                             : this->sources_.normalOrder)
    {
        const bool unsure =
            this->sources_.unchecked.contains(id) && !this->isWorn(id);
        const bool hidden =
            this->sources_.gone.contains(id) ||
            (listView.hideOff && this->look_.off.contains(offKey(id))) ||
            (listView.hideUnowned && this->sources_.unowned.contains(id) &&
             !this->isWorn(id)) ||
            (listView.hideNotWorn && !this->isWorn(id) && !unsure);
        if (!hidden)
        {
            ids.append(id);
        }
    }
    return ids;
}

void BadgeHQOrderView::toggle(const QString &id)
{
    if (!this->loaded_ || id.isEmpty())
    {
        return;
    }
    const auto name = this->sources_.names.value(id, id);
    if (id == u"twitch")
    {
        this->say(u"Twitch shows your Twitch badge itself, so it can't be "
                  "disabled here."_s);
        return;
    }
    if (id == u"badgehq")
    {
        this->say(u"Pick your BadgeHQ badge, or none, on the BadgeHQ tab."_s);
        return;
    }
    const auto key = offKey(id);
    if (this->look_.off.remove(key))
    {
        this->say(name + u" is back on."_s);
    }
    else if (!this->isWorn(id))
    {
        this->say(u"You're not wearing a badge from %1."_s.arg(name));
        return;
    }
    else
    {
        this->look_.off.insert(key);
        if (listView.hideOff)
        {
            this->say(
                name + u" is disabled, so it's hidden from this list."_s, id);
        }
        else
        {
            this->say(name +
                      u" is disabled. Click it again to bring it back."_s);
        }
    }
    this->changed();
}

void BadgeHQOrderView::say(const QString &text, const QString &vanished)
{
    this->said_ = text;
    this->vanished_ = vanished;
    this->status_->setText(text.isEmpty() ? this->hint() : text);
    this->bringBack_->setVisible(!vanished.isEmpty());
}

void BadgeHQOrderView::changed()
{
    this->refresh();
    if (this->onChanged)
    {
        this->onChanged();
    }
}

QString BadgeHQOrderView::hint() const
{
    if (!this->loaded_)
    {
        return {};
    }
    QStringList parts;
    const auto ids = this->shown();
    const auto hidden = this->sources_.normalOrder.size() -
                        this->sources_.gone.size() - ids.size();
    if (hidden > 0)
    {
        parts.append(hidden == 1
                         ? u"1 hidden. It keeps its place in your order."_s
                         : u"%1 hidden. They keep their place in your order."_s
                               .arg(hidden));
    }
    if (!this->look_.custom)
    {
        parts.append(u"Custom order is off, so everyone sees your badges in "
                     "the normal order. Drag a logo to start your own."_s);
    }
    else if (hidden == 0)
    {
        parts.append(u"Crossed out logos are disabled. Greyed out ones are "
                     "sources you're not wearing a badge from."_s);
    }
    return parts.join(u' ');
}

void BadgeHQOrderView::refresh()
{
    std::vector<BadgeLogoRow::Tile> tiles;
    if (this->loaded_)
    {
        for (const auto &id : this->shown())
        {
            tiles.push_back({
                .id = id,
                .name = this->sources_.names.value(id, id),
                .off = this->look_.off.contains(offKey(id)),
                .worn = this->isWorn(id),
                .pos = {},
            });
        }
    }
    this->row_->setTiles(std::move(tiles));
    const QSignalBlocker block(this->custom_);
    this->custom_->setChecked(this->look_.custom);
    for (auto *widget : std::initializer_list<QWidget *>{
             this->custom_, this->hideOff_, this->hideUnowned_,
             this->hideNotWorn_, this->row_})
    {
        widget->setEnabled(this->loaded_);
    }
    this->say(this->said_, this->vanished_);
}

}  // namespace chatterino
