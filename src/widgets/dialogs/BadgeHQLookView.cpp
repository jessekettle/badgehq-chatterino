#include "widgets/dialogs/BadgeHQLookView.hpp"

#include "Application.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "providers/badgehq/BadgeHQCardStyle.hpp"
#include "providers/badgehq/BadgeHQData.hpp"
#include "providers/seventv/paints/Paint.hpp"
#include "providers/seventv/paints/PaintDropShadow.hpp"
#include "singletons/Fonts.hpp"
#include "singletons/Settings.hpp"
#include "singletons/Theme.hpp"
#include "widgets/dialogs/UserBadgesView.hpp"
#include "widgets/TooltipWidget.hpp"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QSvgRenderer>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace chatterino {

using namespace Qt::StringLiterals;

namespace {

constexpr int LEADERBOARD_SIZE = 500;
constexpr size_t MAX_BADGES = 64;
constexpr int TOOLTIP_IMAGE_SIZE = 72;
constexpr int NO_PLACE = 50;
constexpr int FADE_MS = 380;
constexpr std::array SECTION_NAMES{"Twitch badges", "BadgeHQ badges",
                                   "3rd party badges"};
const QColor LIGHT_TEXT{0xef, 0xed, 0xf5};
const QColor SOFT_TEXT{0xb8, 0xb4, 0xc6};

QString imageUrl(const QString &value)
{
    const auto absolute = value.startsWith(u'/') && !value.startsWith(u"//"_s)
                              ? u"https://www.badgehq.xyz"_s + value
                              : value;
    const QUrl url(absolute, QUrl::StrictMode);
    return url.isValid() && url.scheme() == u"https"_s && !url.host().isEmpty()
               ? absolute
               : QString{};
}

/// A 7TV or JilTV paint as BadgeHQ describes it, layers from the bottom up
class LayeredPaint final : public Paint
{
public:
    explicit LayeredPaint(const QJsonObject &json)
        : Paint(json["name"_L1].toString().left(128),
                json["id"_L1].toString().left(128))
    {
        for (const auto &value : json["layers"_L1].toArray())
        {
            const auto object = value.toObject();
            Layer layer;
            layer.kind = object["kind"_L1].toString();
            layer.color =
                badgehq::parseCssColor(object["color"_L1].toString());
            layer.angle = object["angle"_L1].toDouble();
            layer.repeating = object["repeating"_L1].toBool();
            layer.circle = object["shape"_L1].toString().compare(
                               u"circle"_s, Qt::CaseInsensitive) == 0;
            for (const auto &stop : object["stops"_L1].toArray())
            {
                layer.stops.append(
                    {std::clamp(stop["at"_L1].toDouble(), 0.0, 1.0),
                     badgehq::parseCssColor(stop["color"_L1].toString())});
            }
            auto url = imageUrl(object["imageUrl"_L1].toString());
            if (url.isEmpty())
            {
                url = imageUrl(object["staticImageUrl"_L1].toString());
            }
            if (!url.isEmpty())
            {
                layer.image = Image::fromUrl(Url{url});
            }
            this->layers_.push_back(std::move(layer));
        }
        for (const auto &shadow : json["shadows"_L1].toArray())
        {
            this->shadows_.emplace_back(
                static_cast<float>(shadow["offsetX"_L1].toDouble()),
                static_cast<float>(shadow["offsetY"_L1].toDouble()),
                static_cast<float>(shadow["blur"_L1].toDouble()),
                badgehq::parseCssColor(shadow["color"_L1].toString()));
        }
    }

    bool empty() const
    {
        return this->layers_.empty();
    }

    bool animated() const override
    {
        return std::ranges::any_of(this->layers_, [](const auto &layer) {
            return layer.image && layer.image->animated();
        });
    }

    bool loaded() const override
    {
        return std::ranges::all_of(this->layers_, [](const auto &layer) {
            return !layer.image || layer.image->pixmapOrLoad();
        });
    }

    const std::vector<PaintDropShadow> &getDropShadows() const override
    {
        return this->shadows_;
    }

    QBrush asBrush(QColor userColor, QRectF rect) const override
    {
        // twice the size, for sharp text on scaled screens
        constexpr double DETAIL = 2;
        QPixmap picture((rect.size() * DETAIL).toSize().expandedTo({1, 1}));
        picture.fill(userColor);
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF area(picture.rect());
        for (const auto &layer : this->layers_)
        {
            layer.draw(painter, area);
        }
        painter.end();

        QBrush brush(picture);
        brush.setTransform(QTransform::fromScale(1 / DETAIL, 1 / DETAIL)
                               .translate(rect.x() * DETAIL,
                                          rect.y() * DETAIL));
        return brush;
    }

private:
    struct Layer {
        QString kind;
        QColor color;
        double angle = 0;
        bool repeating = false;
        bool circle = false;
        QGradientStops stops;
        ImagePtr image;

        void draw(QPainter &painter, const QRectF &area) const
        {
            if (this->kind == u"color"_s && this->color.isValid())
            {
                painter.fillRect(area, this->color);
            }
            else if (this->kind == u"image"_s && this->image)
            {
                if (const auto pixmap = this->image->pixmapOrLoad())
                {
                    const auto size = QSizeF(pixmap->size())
                                          .scaled(area.size(),
                                                  Qt::KeepAspectRatioByExpanding);
                    QRectF target(QPointF{}, size);
                    target.moveCenter(area.center());
                    painter.drawPixmap(target, *pixmap, pixmap->rect());
                }
            }
            else if (this->kind == u"linear"_s && !this->stops.isEmpty())
            {
                const auto line = badgehq::cssGradientLine(area, this->angle);
                auto stops = this->stops;
                auto from = line.p1();
                auto to = line.p2();
                if (this->repeating)
                {
                    this->fitToStops(stops, from, to);
                }
                QLinearGradient gradient(from, to);
                gradient.setStops(stops);
                gradient.setSpread(this->repeating ? QGradient::RepeatSpread
                                                   : QGradient::PadSpread);
                painter.fillRect(area, gradient);
            }
            else if (this->kind == u"radial"_s && !this->stops.isEmpty())
            {
                // out to the corners
                const auto reach = std::numbers::sqrt2 / 2;
                const auto rx = this->circle
                                    ? std::hypot(area.width(), area.height()) / 2
                                    : area.width() * reach;
                const auto ry = this->circle ? rx : area.height() * reach;
                auto stops = this->stops;
                QPointF from(0, 0);
                QPointF to(1, 0);
                if (this->repeating)
                {
                    // starts again after the last stop
                    const auto end = std::max(0.001, stops.last().first);
                    for (auto &stop : stops)
                    {
                        stop.first = std::min(1.0, stop.first / end);
                    }
                    to.setX(end);
                }
                QRadialGradient gradient(from, to.x());
                gradient.setStops(stops);
                gradient.setSpread(this->repeating ? QGradient::RepeatSpread
                                                   : QGradient::PadSpread);
                painter.save();
                painter.translate(area.center());
                painter.scale(rx, ry);
                painter.fillRect(QRectF(-1, -1, 2, 2), gradient);
                painter.restore();
            }
        }

        /// Repeats from the first stop to the last, not from edge to edge
        static void fitToStops(QGradientStops &stops, QPointF &from,
                               QPointF &to)
        {
            const auto first = stops.first().first;
            const auto length = stops.last().first - first;
            if (length <= 0)
            {
                return;
            }
            const auto way = to - from;
            from += way * first;
            to = from + (way * length);
            for (auto &stop : stops)
            {
                stop.first =
                    std::clamp((stop.first - first) / length, 0.0, 1.0);
            }
        }
    };

    std::vector<Layer> layers_;
    std::vector<PaintDropShadow> shadows_;
};

void drawBox(QPainter &painter, const QRect &rect, double radius,
             const QColor &fill, const QColor &line)
{
    painter.setPen(QPen(line, 1));
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5),
                            radius, radius);
}

void drawPicture(QPainter &painter, const QPixmap &pixmap, const QRectF &rect,
                 qreal radius)
{
    auto target = QRectF(QPointF{}, QSizeF(pixmap.size())
                                        .scaled(rect.size(),
                                                Qt::KeepAspectRatio));
    target.moveCenter(rect.center());
    if (radius <= 0)
    {
        painter.drawPixmap(target, pixmap, pixmap.rect());
        return;
    }
    QBrush brush(pixmap);
    brush.setTransform(QTransform::fromTranslate(target.x(), target.y())
                           .scale(target.width() / pixmap.width(),
                                  target.height() / pixmap.height()));
    painter.setPen(Qt::NoPen);
    painter.setBrush(brush);
    painter.drawRoundedRect(target, radius, radius);
}

}  // namespace

std::shared_ptr<Paint> badgeHQPaint(const QJsonObject &json)
{
    auto paint = std::make_shared<LayeredPaint>(json);
    return paint->empty() ? nullptr : paint;
}

BadgeHQLookView::BadgeHQLookView(QWidget *parent)
    : BaseWidget(parent)
{
    this->setMouseTracking(true);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    this->fade_.setStartValue(0.0);
    this->fade_.setEndValue(1.0);
    this->fade_.setDuration(FADE_MS);
    this->fade_.setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(&this->fade_, &QVariantAnimation::valueChanged, this,
                     [this](const QVariant &value) {
                         this->shown_ = value.toReal();
                         this->relayout();
                     });
    this->pulse_.setInterval(33);
    QObject::connect(&this->pulse_, &QTimer::timeout, this, [this] {
        if (this->isVisible() && getSettings()->badgehqFadeUsercards)
        {
            this->update();
        }
    });
}

int BadgeHQLookView::px(double size) const
{
    return qRound(size * this->scale());
}

QFont BadgeHQLookView::font(double size, bool bold) const
{
    auto font = getApp()->getFonts()->getFont(
        bold ? FontStyle::UiMediumBold : FontStyle::UiMedium, this->scale());
    font.setPixelSize(std::max(1, this->px(size)));
    font.setBold(bold);
    return font;
}

std::vector<BadgeHQLookView::Badge> BadgeHQLookView::wornBadges(
    const QJsonObject &profile, bool all)
{
    std::vector<Badge> badges;

    const auto snapshot = getApp()->getBadgeHQBadges()->snapshot();

    // what they turned off on their profile, and what's off in here unless
    // usercards show everything
    QSet<QString> off;
    for (const auto &id : profile["disabledSources"_L1].toArray())
    {
        off.insert(id.toString());
    }
    if (!getSettings()->badgehqUsercardAllBadges)
    {
        for (const auto &id :
             getSettings()->badgehqOffSources.getValue().split(
                 u',', Qt::SkipEmptyParts))
        {
            off.insert(id.trimmed());
        }
        if (!getSettings()->showBadgesBadgeHQ)
        {
            off.insert(u"badgehq"_s);
        }
    }
    if (off.contains(u"homies"_s))
    {
        off.insert(u"homies-sup"_s);
    }
    if (off.contains(u"homies-custom"_s))
    {
        off.insert(u"homies"_s);
    }
    if (all)
    {
        off.clear();
    }

    const auto add = [&](const QJsonObject &badge, const QString &source) {
        auto image = badge["image"_L1].toString();
        auto title = badge["title"_L1].toString();
        if (title.isEmpty())
        {
            title = badge["name"_L1].toString();
        }
        if (badge["founder"_L1].toBool())
        {
            title = u"BadgeHQ Founder"_s;
            image = u"/badges/founder.webp"_s;
        }
        const auto url = imageUrl(image);
        const auto frame = imageUrl(badge["frame"_L1].toString());
        if (url.isEmpty() || off.contains(source) ||
            badges.size() >= MAX_BADGES)
        {
            return;
        }
        badges.push_back({
            .image = BadgeHQBadges::cardImage(url),
            .frame =
                frame.isEmpty() ? nullptr : BadgeHQBadges::cardImage(frame),
            .title = title.left(256),
            .source = source,
            .background = badgehq::parseCssColor(badge["color"_L1].toString()),
            .rect = {},
        });
    };
    const auto list = [&](const QString &id) {
        return profile[id + u"Badges"_s].toArray();
    };
    const auto addWorn = [&](const QString &source, bool needsActive) {
        for (const auto &value : list(source))
        {
            const auto badge = value.toObject();
            if (badge["active"_L1].toBool(!needsActive))
            {
                add(badge, source);
                return;
            }
        }
    };

    for (const auto &badge : profile["displayTwitchBadges"_L1].toArray())
    {
        add(badge.toObject(), u"twitch"_s);
    }
    for (const auto *id :
         {"ffz", "ffzap", "bttv", "chatterino", "chatty", "dankchat"})
    {
        addWorn(QString::fromLatin1(id), false);
    }
    for (const auto &value : list(u"homies"_s))
    {
        const auto badge = value.toObject();
        const auto title = badge["title"_L1].toString();
        const bool supporter =
            title.contains(u"supporter"_s, Qt::CaseInsensitive) ||
            title.compare(u"homies founder"_s, Qt::CaseInsensitive) == 0 ||
            title.compare(u"homies developer"_s, Qt::CaseInsensitive) == 0;
        add(badge, supporter ? u"homies-sup"_s : u"homies"_s);
    }
    addWorn(u"moltorino"_s, true);
    for (const auto &value : list(u"bluzyrino"_s))
    {
        if (value["active"_L1].toBool())
        {
            add(value.toObject(), u"bluzyrino"_s);
        }
    }
    for (const auto &value : list(u"bchat"_s))
    {
        add(value.toObject(), u"bchat"_s);
    }
    QStringList known{u"twitch"_s,     u"ffz"_s,       u"ffzap"_s,
                      u"bttv"_s,       u"chatterino"_s, u"chatty"_s,
                      u"dankchat"_s,   u"homies"_s,    u"homies-sup"_s,
                      u"moltorino"_s,  u"bluzyrino"_s, u"bchat"_s,
                      u"badgehq"_s,    u"7tv"_s};
    for (const auto *id : {"limerino", "solrino", "streamnook", "jiltv",
                           "chatlee", "jilchat"})
    {
        known.append(QString::fromLatin1(id));
        addWorn(known.last(), true);
    }
    for (const auto &source : snapshot->sources())
    {
        if (!known.contains(source.id))
        {
            addWorn(source.id, false);
        }
    }
    const auto seventv = profile["seventv"_L1].toObject();
    add(seventv["activeBadge"_L1].toObject(), u"7tv"_s);
    // staff badge first
    add(profile["developerBadge"_L1].toObject(), u"badgehq"_s);
    add(profile["contributorBadge"_L1].toObject(), u"badgehq"_s);
    add(list(u"badgehq"_s).at(0).toObject(), u"badgehq"_s);

    if (const auto saved = profile["badgeOrder"_L1]; saved.isArray())
    {
        QStringList wanted;
        for (const auto &id : saved.toArray())
        {
            wanted.append(id.toString());
        }
        const auto order =
            badgehq::cleanOrder(wanted, snapshot->defaultOrder());
        std::ranges::stable_sort(
            badges, {}, [&](const Badge &badge) {
                const auto at = order.indexOf(badge.source);
                return at < 0 ? qsizetype{NO_PLACE} : at;
            });
    }

    return badges;
}

void BadgeHQLookView::setLoading()
{
    this->hideTooltip();
    this->fade_.stop();
    this->loading_ = true;
    this->shown_ = 0;
    this->badges_.clear();
    this->name_.clear();
    this->paint_.reset();
    this->rank_ = 0;
    this->counts_ = {};
    this->clock_.start();
    this->pulse_.start();
    this->relayout();
}

void BadgeHQLookView::setProfile(const QJsonObject &profile)
{
    this->hideTooltip();
    const bool fade = this->loading_ && this->isVisible() &&
                      getSettings()->badgehqFadeUsercards;
    this->heightFrom_ = this->height();
    this->badges_ = wornBadges(profile);

    this->name_ = profile["displayName"_L1].toString();
    if (this->name_.isEmpty())
    {
        this->name_ = profile["login"_L1].toString();
    }
    this->name_ = this->name_.left(64);
    this->nameColor_ =
        badgehq::parseCssColor(profile["chatColor"_L1].toString());
    if (!this->nameColor_.isValid())
    {
        this->nameColor_ = LIGHT_TEXT;
    }

    this->paint_.reset();
    auto paint = profile["namePaint"_L1].toObject();
    if (paint.isEmpty())
    {
        paint = profile["seventv"_L1]["activePaint"_L1].toObject();
    }
    if (!paint.isEmpty() && getSettings()->displaySevenTVPaints)
    {
        this->paint_ = badgeHQPaint(paint);
    }

    const auto rank = profile["rank"_L1].toInt();
    this->rank_ = rank > 0 && rank <= LEADERBOARD_SIZE ? rank : 0;

    this->loading_ = false;
    this->pulse_.stop();
    this->fade_.stop();
    this->shown_ = fade ? 0 : 1;
    this->relayout();
    if (fade)
    {
        this->fade_.start();
    }
}

void BadgeHQLookView::setCounts(const std::array<qsizetype, 3> &counts)
{
    this->counts_ = counts;
    this->update();
}

void BadgeHQLookView::setOpenSection(std::optional<BadgeSection> section)
{
    this->open_ = section;
    this->update();
}

void BadgeHQLookView::setStyled(bool styled)
{
    this->styled_ = styled;
    this->update();
}

bool BadgeHQLookView::hasAnimatedImages() const
{
    return (this->paint_ && this->paint_->animated()) ||
           std::ranges::any_of(this->badges_, [](const Badge &badge) {
               return badge.image->animated() ||
                      (badge.frame && badge.frame->animated());
           });
}

void BadgeHQLookView::relayout()
{
    const auto margin = this->px(10);
    const auto width = this->width();
    const auto left = margin + this->px(12);

    const auto right = width - left;
    const auto gap = this->px(4);
    const auto badge = this->px(22);

    auto x = left;
    auto y = this->px(2) + this->px(10);
    const auto wrap = [&](int needed) {
        if (x > left && x + needed > right)
        {
            x = left;
            y += badge + gap;
        }
    };
    for (auto &b : this->badges_)
    {
        wrap(badge);
        b.rect = QRect(x, y, badge, badge);
        x += badge + gap;
    }
    const QFontMetrics nameMetrics(this->font(18, true));
    const auto nameWidth = nameMetrics.horizontalAdvance(this->name_) + 2;
    x += this->badges_.empty() ? 0 : this->px(3);
    wrap(nameWidth);
    const auto nameHeight = nameMetrics.height();
    this->nameRect_ =
        QRect(x, y + ((badge - nameHeight) / 2),
              std::min(nameWidth, std::max(1, right - x)), nameHeight);
    y += badge + this->px(10);
    // a second row opens up along with the fade
    const auto below = this->px(8) + this->px(44) + this->px(10);
    if (this->shown_ < 1 && !this->loading_)
    {
        y -= qRound((y + below - this->heightFrom_) * (1 - this->shown_));
    }
    this->panel_ = QRect(margin, this->px(2), width - (2 * margin),
                         y - this->px(2));

    y += this->px(8);
    const auto tall = this->px(44);
    const auto gutter = this->px(6);
    // the badges, then the rank and the button to their profile
    const auto square = this->px(40);
    this->profileRect_ = QRect(width - margin - square, y, square, tall);
    auto end = this->profileRect_.left() - gutter;
    // there may not be a rank, its place closes up during the fade
    const auto room = this->px(44);
    const auto wide =
        this->rank_ > 0
            ? std::max(room, QFontMetrics(this->font(13, true))
                                     .horizontalAdvance(this->rankText()) +
                                 this->px(14))
            : 0;
    const auto taken = this->loading_
                           ? room
                           : qRound(room + ((wide - room) * this->shown_));
    this->rankRect_ = {};
    if (this->rank_ > 0)
    {
        this->rankRect_ = QRect(end - taken, y, taken, tall);
    }
    if (taken > 0)
    {
        end -= taken + qRound(gutter * std::min(1.0, double(taken) / room));
    }
    const auto each = (end - margin - (2 * gutter)) / 3.0;
    for (size_t i = 0; i < this->sectionRects_.size(); i++)
    {
        const auto from = qRound(margin + ((each + gutter) * double(i)));
        const auto to = qRound(margin + ((each + gutter) * double(i)) + each);
        this->sectionRects_[i] = QRect(from, y, to - from, tall);
    }
    y += tall + this->px(10);

    if (this->minimumHeight() != y || this->maximumHeight() != y)
    {
        this->setFixedHeight(y);
    }
    this->update();
}

QString BadgeHQLookView::rankText() const
{
    return u"#%1"_s.arg(this->rank_);
}

void BadgeHQLookView::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    // names and paints are made for dark backgrounds, so the panel stays dark
    drawBox(painter, this->panel_, this->px(10),
            this->styled_                 ? QColor(10, 9, 14, 128)
            : getTheme()->isLightTheme()  ? QColor(0x18, 0x16, 0x20)
                                          : QColor(12, 11, 16, 140),
            this->styled_ ? QColor(255, 255, 255, 61)
                          : QColor(244, 242, 255, 23));
    if (this->shown_ < 1)
    {
        this->paintPlaceholder(painter);
    }
    if (!this->loading_)
    {
        painter.setOpacity(this->shown_);
        if (this->shown_ < 1)
        {
            painter.setClipRect(this->panel_);
        }
        this->paintLook(painter);
        painter.setClipping(false);
    }
    painter.setOpacity(1);
    this->paintButtons(painter);
}

void BadgeHQLookView::paintPlaceholder(QPainter &painter)
{
    // breathes slowly
    const auto secs = static_cast<double>(this->clock_.elapsed()) / 1000;
    const auto way =
        getSettings()->badgehqFadeUsercards
            ? 0.5 - (0.5 * std::cos(secs * 2 * std::numbers::pi / 1.6))
            : 0.5;
    painter.setOpacity((1 - this->shown_) * (0.08 + (0.09 * way)));
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);

    const auto badge = this->px(22);
    auto x = this->px(22);
    const auto y = this->px(12);
    for (int i = 0; i < 4; i++)
    {
        painter.drawRoundedRect(x, y, badge, badge, this->px(4), this->px(4));
        x += badge + this->px(4);
    }
    x += this->px(3);
    const auto line = this->px(14);
    painter.drawRoundedRect(x, y + ((badge - line) / 2), this->px(110), line,
                            this->px(4), this->px(4));
}

void BadgeHQLookView::paintLook(QPainter &painter)
{
    for (const auto &badge : this->badges_)
    {
        // BadgeHQ's own art already has the corners
        const auto radius = badge.source == u"badgehq"_s ? 0 : this->px(4);
        if (badge.background.isValid())
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(badge.background);
            painter.drawRoundedRect(badge.rect, radius, radius);
        }
        if (const auto pixmap = badge.image->pixmapOrLoad())
        {
            drawPicture(painter, *pixmap, badge.rect, radius);
            if (const auto frame =
                    badge.frame ? badge.frame->pixmapOrLoad() : std::nullopt)
            {
                drawPicture(painter, *frame, badge.rect, 0);
            }
        }
    }

    const auto nameFont = this->font(18, true);
    const auto name = QFontMetrics(nameFont).elidedText(
        this->name_, Qt::ElideRight, this->nameRect_.width());
    if (this->paint_)
    {
        const auto scale = this->scale();
        auto margins = this->paint_->getShadowMargins(scale);
        const auto limit = [&](double size) {
            return std::clamp(size, 0.0, 10.0 * scale);
        };
        margins = {limit(margins.left()), limit(margins.top()),
                   limit(margins.right()), limit(margins.bottom())};
        const auto area = QRectF(this->nameRect_).marginsAdded(margins);
        painter.drawPixmap(
            area.topLeft(),
            this->paint_->getPixmap(name, nameFont, this->nameColor_,
                                    area.size(), scale,
                                    static_cast<float>(
                                        this->devicePixelRatioF()),
                                    margins, false));
    }
    else
    {
        painter.setFont(nameFont);
        painter.setPen(this->nameColor_);
        painter.drawText(this->nameRect_, Qt::AlignLeft | Qt::AlignVCenter,
                         name);
    }
}

void BadgeHQLookView::paintButtons(QPainter &painter)
{
    const bool light = !this->styled_ && getTheme()->isLightTheme();
    const auto text = light ? QColor(0x1c, 0x18, 0x26) : LIGHT_TEXT;
    const auto soft = light           ? QColor(0x4a, 0x45, 0x58)
                      : this->styled_ ? QColor(0xda, 0xd6, 0xe4)
                                      : SOFT_TEXT;
    const auto fillOf = [&](bool hovered) {
        return light           ? QColor(0, 0, 0, hovered ? 26 : 13)
               : this->styled_ ? QColor(10, 9, 14, hovered ? 70 : 128)
                               : QColor(255, 255, 255, hovered ? 26 : 13);
    };
    const auto line = light           ? QColor(0, 0, 0, 38)
                      : this->styled_ ? QColor(255, 255, 255, 61)
                                      : QColor(244, 242, 255, 31);

    if (this->rank_ > 0)
    {
        painter.setOpacity(this->shown_);
        drawBox(painter, this->rankRect_, this->px(8),
                fillOf(this->hovered_ == Spot::Rank), line);
        painter.setFont(this->font(13, true));
        painter.setPen(text);
        painter.drawText(this->rankRect_, Qt::AlignCenter, this->rankText());
        painter.setOpacity(1);
    }

    // the logo is white
    const bool onProfile = this->hovered_ == Spot::Profile;
    drawBox(painter, this->profileRect_, this->px(8),
            light ? QColor(onProfile ? 0x8d5be8 : 0x7440d6)
                  : QColor(169, 112, 255, onProfile ? 150 : 80),
            line);
    const auto dpr = this->devicePixelRatioF();
    // whole pixels on both sides
    const QSize box = (QSizeF(this->profileRect_.size()) * dpr).toSize();
    auto icon = QSize(1, 1) * qRound(this->px(20) * dpr);
    icon.rwidth() += (box.width() - icon.width()) % 2;
    icon.rheight() = icon.width();
    if (this->mark_.size() != icon)
    {
        this->mark_ = QPixmap(icon);
        this->mark_.fill(Qt::transparent);
        QPainter inner(&this->mark_);
        QSvgRenderer(u":/settings/badgehq.svg"_s).render(&inner);
    }
    const auto size = QSizeF(icon) / dpr;
    painter.drawPixmap(
        QRectF(QPointF(this->profileRect_.left() +
                           ((this->profileRect_.width() - size.width()) / 2),
                       this->profileRect_.top() +
                           ((this->profileRect_.height() - size.height()) / 2)),
               size),
        this->mark_, this->mark_.rect());

    // small enough for the longest title
    auto points = 12.5;
    auto nameFont = this->font(points, true);
    const auto space = this->sectionRects_[0].width() - this->px(8);
    while (points > 9 &&
           std::ranges::any_of(SECTION_NAMES, [&](const char *name) {
               return QFontMetrics(nameFont).horizontalAdvance(
                          QString::fromLatin1(name)) > space;
           }))
    {
        points -= 0.5;
        nameFont = this->font(points, true);
    }
    const auto countFont = this->font(13, false);
    for (size_t i = 0; i < this->sectionRects_.size(); i++)
    {
        const auto &rect = this->sectionRects_[i];
        const bool on =
            this->open_ && static_cast<size_t>(*this->open_) == i;
        drawBox(painter, rect, this->px(8),
                on ? QColor(169, 112, 255, light ? 60 : 90)
                   : fillOf(this->hovered_ == Spot::Section &&
                            this->section_ == i),
                on ? QColor(0xa9, 0x70, 0xff) : line);

        const auto middle = rect.top() + (rect.height() / 2);
        painter.setFont(nameFont);
        painter.setPen(text);
        painter.drawText(QRect(rect.left(), rect.top() + this->px(4),
                               rect.width(), middle - rect.top() - this->px(3)),
                         Qt::AlignCenter, QString::fromLatin1(SECTION_NAMES[i]));
        const QRect number(rect.left(), middle, rect.width(),
                           rect.bottom() - middle - this->px(3));
        if (this->loading_)
        {
            const QSize bar(this->px(24), this->px(9));
            QRect place(QPoint{}, bar);
            place.moveCenter(number.center());
            painter.setOpacity(0.14);
            painter.setPen(Qt::NoPen);
            painter.setBrush(text);
            painter.drawRoundedRect(place, this->px(3), this->px(3));
            painter.setOpacity(1);
            continue;
        }
        painter.setOpacity(this->shown_);
        painter.setFont(countFont);
        painter.setPen(soft);
        painter.drawText(
            number, Qt::AlignCenter,
            QLocale().toString(static_cast<qlonglong>(this->counts_[i])));
        painter.setOpacity(1);
    }
}

std::pair<BadgeHQLookView::Spot, size_t> BadgeHQLookView::spotAt(
    const QPoint &pos) const
{
    if (this->rankRect_.contains(pos))
    {
        return {Spot::Rank, 0};
    }
    if (this->profileRect_.contains(pos))
    {
        return {Spot::Profile, 0};
    }
    for (size_t i = 0; i < this->sectionRects_.size(); i++)
    {
        if (this->sectionRects_[i].contains(pos))
        {
            return {Spot::Section, i};
        }
    }
    return {Spot::None, 0};
}

void BadgeHQLookView::mouseMoveEvent(QMouseEvent *event)
{
    const auto [spot, section] = this->spotAt(event->pos());
    if (spot != this->hovered_ || section != this->section_)
    {
        this->hovered_ = spot;
        this->section_ = section;
        this->setCursor(spot == Spot::None ? Qt::ArrowCursor
                                           : Qt::PointingHandCursor);
        this->setToolTip(spot == Spot::Profile ? u"Open BadgeHQ profile"_s
                         : spot == Spot::Rank
                             ? u"Place on the BadgeHQ leaderboard"_s
                             : QString{});
        this->update();
    }

    const auto badge =
        std::ranges::find_if(this->badges_, [&](const Badge &b) {
            return b.rect.contains(event->pos());
        });
    if (badge == this->badges_.end() || badge->title.isEmpty())
    {
        this->hideTooltip();
        return;
    }
    if (this->tooltip_ == nullptr)
    {
        this->tooltip_ = new TooltipWidget(this);
    }
    if (&*badge != this->hoveredBadge_)
    {
        this->hoveredBadge_ = &*badge;
        this->tooltip_->setOne(TooltipEntry::scaled(
            badge->image, badge->title.toHtmlEscaped(), 1.0F,
            TOOLTIP_IMAGE_SIZE));
        this->tooltip_->setWordWrap(true);
    }
    this->tooltip_->moveTo(event->globalPosition().toPoint() + QPoint(16, 16),
                           widgets::BoundsChecking::CursorPosition);
    this->tooltip_->show();
}

void BadgeHQLookView::mousePressEvent(QMouseEvent *event)
{
    this->pressed_ = event->button() == Qt::LeftButton
                         ? this->spotAt(event->pos()).first
                         : Spot::None;
    if (this->pressed_ == Spot::None)
    {
        // drags the card
        event->ignore();
    }
}

void BadgeHQLookView::mouseReleaseEvent(QMouseEvent *event)
{
    const auto pressed = std::exchange(this->pressed_, Spot::None);
    const auto [spot, section] = this->spotAt(event->pos());
    if (pressed == Spot::None || pressed != spot)
    {
        return;
    }
    if (spot == Spot::Section)
    {
        if (this->onSectionClicked)
        {
            this->onSectionClicked(static_cast<BadgeSection>(section));
        }
        return;
    }
    const auto &action =
        spot == Spot::Rank ? this->onRankClicked : this->onProfileClicked;
    if (action)
    {
        action();
    }
}

void BadgeHQLookView::leaveEvent(QEvent *event)
{
    this->hovered_ = Spot::None;
    this->hideTooltip();
    this->update();
    BaseWidget::leaveEvent(event);
}

void BadgeHQLookView::hideEvent(QHideEvent *event)
{
    this->hideTooltip();
    BaseWidget::hideEvent(event);
}

void BadgeHQLookView::resizeEvent(QResizeEvent *event)
{
    BaseWidget::resizeEvent(event);
    this->relayout();
}

void BadgeHQLookView::scaleChangedEvent(float scale)
{
    BaseWidget::scaleChangedEvent(scale);
    this->relayout();
}

void BadgeHQLookView::hideTooltip()
{
    this->hoveredBadge_ = nullptr;
    if (this->tooltip_ != nullptr)
    {
        this->tooltip_->hide();
    }
}

CardEdge::CardEdge(QWidget *parent)
    : QWidget(parent)
{
    this->setAttribute(Qt::WA_TransparentForMouseEvents);
    this->hide();
}

void CardEdge::paintEvent(QPaintEvent * /*event*/)
{
    if (this->draw)
    {
        QPainter painter(this);
        this->draw(painter);
    }
}

}  // namespace chatterino
