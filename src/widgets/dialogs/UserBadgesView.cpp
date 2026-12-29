#include "widgets/dialogs/UserBadgesView.hpp"

#include "Application.hpp"
#include "common/Aliases.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Image.hpp"
#include "singletons/Fonts.hpp"
#include "singletons/Settings.hpp"
#include "singletons/Theme.hpp"
#include "singletons/WindowManager.hpp"
#include "util/IncognitoBrowser.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "providers/badgehq/BadgeHQData.hpp"
#include "widgets/BaseWidget.hpp"
#include "widgets/dialogs/BadgeHQLookView.hpp"
#include "widgets/Label.hpp"
#include "widgets/TooltipWidget.hpp"

#include <QCache>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

namespace chatterino {
namespace {

constexpr auto BADGEHQ_ORIGIN = "https://www.badgehq.xyz";
constexpr qsizetype MAX_PAYLOAD_SIZE = 4 * 1024 * 1024;
constexpr qsizetype MAX_BADGES_PER_SECTION = 2000;
constexpr qint64 CACHE_LIFETIME_MS = 5 * 60 * 1000;

struct CachedProfile {
    QByteArray payload;
    qint64 fetchedAt{};
};

QCache<QString, CachedProfile> &profileCache()
{
    static QCache<QString, CachedProfile> cache(24);
    return cache;
}

bool validLogin(const QString &login)
{
    return !login.isEmpty() && login.size() <= 25 &&
           std::ranges::all_of(login, [](QChar c) {
               return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) ||
                      (c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
                      c == QLatin1Char('_');
           });
}

QUrl profileUrl(const QString &login)
{
    return QUrl(QString::fromLatin1(BADGEHQ_ORIGIN) + QStringLiteral("/u/") +
                login);
}

void openExternalUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty())
    {
        return;
    }
    if (getSettings()->openLinksIncognito && supportsIncognitoLinks())
    {
        openLinkIncognito(url.toString());
        return;
    }
    QDesktopServices::openUrl(url);
}

/// BadgeHQ lists images from every badge provider's own CDN, and its own
/// images as paths on its site. Only plain https URLs are loaded.
QString imageUrl(const QString &value)
{
    if (value.isEmpty() || value.size() > 2048)
    {
        return {};
    }
    const auto absolute = value.startsWith(QLatin1Char('/')) &&
                                  !value.startsWith(QStringLiteral("//"))
                              ? QString::fromLatin1(BADGEHQ_ORIGIN) + value
                              : value;
    const QUrl url(absolute, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QStringLiteral("https") ||
        url.host().isEmpty() || !url.userInfo().isEmpty())
    {
        return {};
    }
    return absolute;
}

}  // namespace

class UserBadgesGrid final : public BaseWidget
{
public:
    struct Badge {
        ImagePtr image;
        /// Drawn over the badge, null for none
        ImagePtr frame;
        QString tooltip;
        QColor background;
        bool worn = false;
        /// When the picture arrived, if it wasn't there from the start
        qint64 arrived = -1;
        bool waited = false;
    };

    struct Section {
        QString title;
        QString emptyText;
        std::vector<Badge> badges;
    };

    explicit UserBadgesGrid(QWidget *parent)
        : BaseWidget(parent)
    {
        this->setMouseTracking(true);
        this->clock_.start();
        this->timer_.setInterval(33);
        QObject::connect(&this->timer_, &QTimer::timeout, this, [this] {
            this->update();
        });
    }

    void setSections(std::vector<Section> sections)
    {
        this->hideTooltip();
        this->sections_ = std::move(sections);
        this->relayout();
    }

    void setLoading(bool loading)
    {
        this->loading_ = loading;
        this->relayout();
    }

    int sectionTop(size_t section) const
    {
        return section < this->tops_.size() ? this->tops_[section] : 0;
    }

    void setStyle(float scale, const QFont &font, const QColor &textColor,
                  bool seeThrough)
    {
        this->gridScale_ = scale;
        this->textColor_ = textColor;
        this->seeThrough_ = seeThrough;
        this->tiles_ = {};
        this->setFont(font);
        this->relayout();
    }

    std::array<qsizetype, 3> counts() const
    {
        std::array<qsizetype, 3> counts{};
        for (size_t i = 0; i < std::min(counts.size(), this->sections_.size());
             i++)
        {
            counts[i] = static_cast<qsizetype>(this->sections_[i].badges.size());
        }
        return counts;
    }

    bool hasAnimatedBadges() const
    {
        return std::ranges::any_of(this->sections_, [](const auto &section) {
            return std::ranges::any_of(section.badges, [](const Badge &badge) {
                return badge.image->animated() ||
                       (badge.frame && badge.frame->animated());
            });
        });
    }

protected:
    // Hovering a badge shows what it is, the same way badges in chat do.
    void mouseMoveEvent(QMouseEvent *event) override
    {
        const auto *badge = this->badgeAt(event->pos());
        if (badge != this->hoveredBadge_)
        {
            this->update();
        }
        if (badge == nullptr || badge->tooltip.isEmpty())
        {
            this->hideTooltip();
            return;
        }

        if (this->tooltipWidget_ == nullptr)
        {
            this->tooltipWidget_ = new TooltipWidget(this);
        }
        if (badge != this->hoveredBadge_)
        {
            this->hoveredBadge_ = badge;
            this->tooltipWidget_->setOne(TooltipEntry::scaled(
                badge->image, badge->tooltip, 1.0F, TOOLTIP_IMAGE_SIZE));
            // Badge descriptions run to a full sentence, so they wrap
            // instead of stretching the tooltip across the screen.
            this->tooltipWidget_->setMaximumWidth(
                qRound(LOGICAL_TOOLTIP_WIDTH * this->gridScale_));
            this->tooltipWidget_->setWordWrap(true);
        }
        this->tooltipWidget_->moveTo(
            event->globalPosition().toPoint() + QPoint(16, 16),
            widgets::BoundsChecking::CursorPosition);
        this->tooltipWidget_->show();
    }

    void leaveEvent(QEvent *event) override
    {
        this->hideTooltip();
        this->update();
        BaseWidget::leaveEvent(event);
    }

    void hideEvent(QHideEvent *event) override
    {
        this->hideTooltip();
        BaseWidget::hideEvent(event);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        BaseWidget::resizeEvent(event);
        this->relayout();
    }

    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        const auto view =
            this->parentWidget()->rect().translated(-this->pos());
        const bool fades = getSettings()->badgehqFadeUsercards;

        if (this->loading_)
        {
            const auto secs = static_cast<double>(this->clock_.elapsed()) / 1000;
            const auto way =
                fades ? 0.5 - (0.5 * std::cos(secs * 2 * std::numbers::pi /
                                              1.6))
                      : 0.5;
            painter.setOpacity(0.55 + (0.45 * way));
            const auto bar = this->px(14);
            auto colour = this->textColor_;
            colour.setAlphaF(0.12F);
            painter.setPen(Qt::NoPen);
            painter.setBrush(colour);
            painter.drawRoundedRect(this->px(LOGICAL_MARGIN),
                                    (this->titleHeight() - bar) / 2,
                                    this->px(130), bar, this->px(4),
                                    this->px(4));
            for (int i = 0; i < PLACEHOLDERS; i++)
            {
                const auto rect = this->tileRect(i, this->titleHeight());
                if (rect.intersects(view))
                {
                    painter.drawPixmap(rect.topLeft(), this->tile(TILE));
                }
            }
            return;
        }
        bool moving = false;
        for (size_t i = 0; i < this->sections_.size(); i++)
        {
            moving |= this->paintSection(painter, this->sections_[i],
                                         this->tops_[i], view, fades);
        }
        this->setMoving(moving);
    }

private:
    static constexpr int TILE_SIZE = 32;
    static constexpr int BADGE_SIZE = 22;
    static constexpr int TILE_GAP = 4;
    static constexpr int SECTION_GAP = 10;
    static constexpr int LOGICAL_TITLE_HEIGHT = 32;
    static constexpr int LOGICAL_MARGIN = 10;
    static constexpr int TOOLTIP_IMAGE_SIZE = 72;
    static constexpr int LOGICAL_TOOLTIP_WIDTH = 260;
    static constexpr int PLACEHOLDERS = 72;
    static constexpr int FADE_MS = 200;

    enum TileKind : uint8_t { TILE, HOVERED, WORN };

    int px(int size) const
    {
        return std::max(1, qRound(size * this->gridScale_));
    }

    /// True while badges are still fading in
    bool paintSection(QPainter &painter, const Section &section, int top,
                      const QRect &view, bool fades)
    {
        const auto margin = this->px(LOGICAL_MARGIN);
        const auto count = QLocale().toString(
            static_cast<qlonglong>(section.badges.size()));
        auto titleFont = this->font();
        titleFont.setPixelSize(this->px(15));
        titleFont.setBold(true);
        const QRect title(margin, top, this->width() - (2 * margin),
                          this->titleHeight());
        painter.setFont(titleFont);
        painter.setPen(this->textColor_);
        painter.drawText(title, Qt::AlignLeft | Qt::AlignVCenter,
                         section.title);
        auto soft = this->textColor_;
        soft.setAlphaF(0.72F);
        auto countFont = this->font();
        countFont.setPixelSize(this->px(13));
        painter.setFont(countFont);
        painter.setPen(soft);
        painter.drawText(
            title.adjusted(QFontMetrics(titleFont)
                                   .horizontalAdvance(section.title) +
                               this->px(8),
                           0, 0, 0),
            Qt::AlignLeft | Qt::AlignVCenter, count);

        if (section.badges.empty())
        {
            painter.drawText(QRect(margin, top + this->titleHeight(),
                                   this->width() - (2 * margin), this->px(32)),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             section.emptyText);
            return false;
        }

        const auto now = this->clock_.elapsed();
        const auto inset = (this->px(TILE_SIZE) - this->px(BADGE_SIZE)) / 2;
        bool moving = false;
        for (size_t i = 0; i < section.badges.size(); i++)
        {
            const auto rect =
                this->tileRect(static_cast<int>(i), top + this->titleHeight());
            if (!rect.intersects(view))
            {
                continue;
            }
            const auto &badge = section.badges[i];
            painter.drawPixmap(rect.topLeft(),
                               this->tile(badge.worn ? WORN
                                          : &badge == this->hoveredBadge_
                                              ? HOVERED
                                              : TILE));
            const auto pixmap = badge.image->pixmapOrLoad();
            auto &state = const_cast<Badge &>(badge);
            if (!pixmap)
            {
                state.waited = true;
                continue;
            }
            if (state.arrived < 0)
            {
                state.arrived = state.waited && fades ? now : now - FADE_MS;
            }
            const auto shown =
                std::min(1.0, static_cast<double>(now - state.arrived) /
                                  FADE_MS);
            moving |= shown < 1;
            painter.setOpacity(shown);
            const auto place = rect.adjusted(inset, inset, -inset, -inset);
            if (badge.background.isValid())
            {
                painter.setPen(Qt::NoPen);
                painter.setBrush(badge.background);
                painter.drawRoundedRect(place, this->px(3), this->px(3));
            }
            QRectF target(QPointF{}, QSizeF(pixmap->size())
                                         .scaled(place.size(),
                                                 Qt::KeepAspectRatio));
            target.moveCenter(QRectF(place).center());
            painter.drawPixmap(target, *pixmap, pixmap->rect());
            if (const auto frame =
                    badge.frame ? badge.frame->pixmapOrLoad() : std::nullopt)
            {
                painter.drawPixmap(target, *frame, frame->rect());
            }
            painter.setOpacity(1);
        }
        return moving;
    }

    int titleHeight() const
    {
        return this->px(LOGICAL_TITLE_HEIGHT);
    }

    int columns() const
    {
        const auto step = this->px(TILE_SIZE) + this->px(TILE_GAP);
        return std::max(1, (this->width() - (2 * this->px(LOGICAL_MARGIN)) +
                            this->px(TILE_GAP)) /
                               step);
    }

    QRect tileRect(int index, int top) const
    {
        const auto columns = this->columns();
        const auto size = this->px(TILE_SIZE);
        const auto margin = this->px(LOGICAL_MARGIN);
        // spare width is shared between the columns, like on the site
        const auto step =
            columns > 1 ? static_cast<double>(this->width() - (2 * margin) -
                                              size) /
                              (columns - 1)
                        : 0.0;
        return {margin + qRound(step * (index % columns)),
                top + ((index / columns) * (size + this->px(TILE_GAP))), size,
                size};
    }

    const QPixmap &tile(TileKind kind)
    {
        auto &tile = this->tiles_[kind];
        if (tile.isNull())
        {
            const bool light = getTheme()->isLightTheme();
            const auto dpr = this->devicePixelRatioF();
            const auto size = this->px(TILE_SIZE);
            tile = QPixmap(QSize(size, size) * dpr);
            tile.setDevicePixelRatio(dpr);
            tile.fill(Qt::transparent);
            QPainter painter(&tile);
            painter.setRenderHint(QPainter::Antialiasing);
            auto fill = light ? QColor(0, 0, 0, 13)
                        : this->seeThrough_ ? QColor(10, 9, 14, 128)
                                            : QColor(255, 255, 255, 13);
            auto line = light ? QColor(0, 0, 0, 31) : QColor(255, 255, 255, 26);
            if (kind != TILE)
            {
                fill = QColor(169, 112, 255, kind == WORN ? 64 : 36);
                line = QColor(169, 112, 255, kind == WORN ? 255 : 128);
            }
            painter.setPen(QPen(line, 1));
            painter.setBrush(fill);
            const auto radius = this->px(7);
            painter.drawRoundedRect(
                QRectF(0, 0, size, size).adjusted(0.5, 0.5, -0.5, -0.5), radius,
                radius);
        }
        return tile;
    }

    const Badge *badgeAt(const QPoint &position) const
    {
        if (this->loading_)
        {
            return nullptr;
        }
        for (size_t s = 0; s < this->sections_.size(); s++)
        {
            const auto &badges = this->sections_[s].badges;
            for (size_t i = 0; i < badges.size(); i++)
            {
                if (this->tileRect(static_cast<int>(i),
                                   this->tops_[s] + this->titleHeight())
                        .contains(position))
                {
                    return &badges[i];
                }
            }
        }
        return nullptr;
    }

    void hideTooltip()
    {
        this->hoveredBadge_ = nullptr;
        if (this->tooltipWidget_ != nullptr)
        {
            this->tooltipWidget_->hide();
        }
    }

    void setMoving(bool moving)
    {
        if (moving && !this->timer_.isActive())
        {
            this->timer_.start();
        }
        else if (!moving && this->timer_.isActive())
        {
            this->timer_.stop();
        }
    }

    void relayout()
    {
        // cut off at the bottom while loading, it shouldn't scroll
        auto height = 1;
        this->tops_.clear();
        for (const auto &section : this->sections_)
        {
            const auto top =
                this->tops_.empty() ? 0 : height + this->px(SECTION_GAP);
            this->tops_.push_back(top);
            height = top + this->titleHeight() +
                     (section.badges.empty()
                          ? this->px(28)
                          : this->tileRect(
                                    static_cast<int>(section.badges.size()) - 1,
                                    0)
                                    .bottom() +
                                1);
        }
        height = this->loading_ ? 1 : height + this->px(LOGICAL_MARGIN);
        if (this->minimumHeight() != height)
        {
            this->setMinimumHeight(height);
        }
        this->setMoving(this->loading_ && getSettings()->badgehqFadeUsercards);
        this->update();
    }

    std::vector<Section> sections_;
    std::vector<int> tops_;
    bool loading_ = false;
    bool seeThrough_ = false;
    QColor textColor_;
    std::array<QPixmap, 3> tiles_;
    QTimer timer_;
    QElapsedTimer clock_;
    TooltipWidget *tooltipWidget_ = nullptr;
    const Badge *hoveredBadge_ = nullptr;
    float gridScale_ = 1.0F;
};

namespace {

QString badgeTooltip(const QString &title, const QString &description)
{
    auto tooltip = QStringLiteral("<b>%1</b>").arg(title.toHtmlEscaped());
    if (!description.isEmpty() &&
        description.compare(title, Qt::CaseInsensitive) != 0)
    {
        tooltip += QStringLiteral("<br>") + description.toHtmlEscaped();
    }
    return tooltip;
}

/// Adds the badges of one source. `provider` goes under their name.
void addBadges(UserBadgesGrid::Section &section, const QJsonValue &value,
               const QSet<QString> &worn, const QString &provider = {})
{
    for (const auto &entry : value.toArray())
    {
        if (std::cmp_greater_equal(section.badges.size(),
                                   MAX_BADGES_PER_SECTION))
        {
            break;
        }
        const auto object = entry.toObject();
        auto url = imageUrl(object.value("image").toString());
        auto name = object.value("title").toString();
        if (name.isEmpty())
        {
            name = object.value("name").toString();
        }
        if (object.value("id").toString() == u"founder")
        {
            // The site animates this one itself
            url = imageUrl(QStringLiteral("/badges/founder.webp"));
        }
        name = name.left(256);
        if (url.isEmpty() || name.isEmpty())
        {
            continue;
        }

        // FrankerFaceZ badges are transparent glyphs drawn on a colour.
        QColor background;
        if (const auto color = object.value("color").toString();
            color.size() <= 9 && color.startsWith(QLatin1Char('#')))
        {
            background = QColor(color);
        }

        const auto frame = imageUrl(object.value("frame").toString());
        const auto description =
            object.value("description").toString().left(512);
        section.badges.push_back({
            .image = BadgeHQBadges::cardImage(url),
            .frame =
                frame.isEmpty() ? nullptr : BadgeHQBadges::cardImage(frame),
            .tooltip =
                badgeTooltip(name, provider.isEmpty() ? description : provider),
            .background = background,
            .worn = worn.contains(url) ||
                    (provider.isEmpty() && object.value("active").toBool()),
        });
    }
}

/// Twitch's pictures come in a few sizes, the last part says which
QString withoutSize(const QString &url)
{
    return url.contains(u"jtvnw.net/badges/") ? url.left(url.lastIndexOf(u'/'))
                                              : url;
}

}  // namespace

UserBadgesView::UserBadgesView(QWidget *parent)
    : QWidget(parent)
{
    this->setAttribute(Qt::WA_NoMousePropagation);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);

    auto *statusRow = new QHBoxLayout;
    statusRow->setContentsMargins(0, 0, 0, 0);
    statusRow->setSpacing(5);
    this->statusLabel_ = new Label;
    this->statusLabel_->setPadding({9, 0, 0, 0});
    this->statusLabel_->setShouldElide(true);
    this->statusLabel_->setSizePolicy(QSizePolicy::Expanding,
                                      QSizePolicy::Preferred);
    statusRow->addWidget(this->statusLabel_, 1);
    this->retryButton_ = new QPushButton("Retry", this);
    this->retryButton_->setAutoDefault(false);
    this->retryButton_->hide();
    statusRow->addWidget(this->retryButton_);
    this->profileButton_ = new QPushButton("Open BadgeHQ Profile", this);
    this->profileButton_->setAutoDefault(false);
    this->profileButton_->setToolTip("Open this user's BadgeHQ profile");
    statusRow->addWidget(this->profileButton_);
    layout->addLayout(statusRow);

    auto *sectionRow = new QHBoxLayout;
    sectionRow->setContentsMargins(9, 0, 9, 0);
    sectionRow->setSpacing(8);
    for (size_t i = 0; i < this->sectionButtons_.size(); i++)
    {
        auto *button = new QPushButton(this);
        button->setAutoDefault(false);
        button->setCheckable(true);
        QObject::connect(button, &QPushButton::clicked, this, [this, i] {
            this->showSection(static_cast<BadgeSection>(i));
        });
        this->sectionButtons_[i] = button;
        sectionRow->addWidget(button);
    }
    layout->addLayout(sectionRow);

    this->scrollArea_ = new QScrollArea(this);
    this->scrollArea_->setFrameShape(QFrame::NoFrame);
    this->scrollArea_->setWidgetResizable(true);
    this->scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->grid_ = new UserBadgesGrid(this->scrollArea_);
    this->scrollArea_->setWidget(this->grid_);
    layout->addWidget(this->scrollArea_, 1);

    // which section they scrolled to
    QObject::connect(
        this->scrollArea_->verticalScrollBar(), &QScrollBar::valueChanged, this,
        [this](int value) {
            if (this->jumping_ || !this->loaded_)
            {
                return;
            }
            size_t at = 0;
            const auto *bar = this->scrollArea_->verticalScrollBar();
            for (size_t i = 1; i < this->sectionButtons_.size(); i++)
            {
                if (this->grid_->sectionTop(i) <= value + (bar->pageStep() / 4) ||
                    value == bar->maximum())
                {
                    at = i;
                }
            }
            this->setSection(static_cast<BadgeSection>(at));
        });

    QObject::connect(this->retryButton_, &QPushButton::clicked, this, [this] {
        this->load();
    });
    QObject::connect(this->profileButton_, &QPushButton::clicked, this, [this] {
        this->openProfile();
    });

    // Badge images arrive after the first paint, and some of them animate.
    this->signalHolder_.managedConnect(getApp()->getWindows()->layoutRequested,
                                       [this](Channel *) {
                                           if (this->isVisible())
                                           {
                                               this->grid_->update();
                                           }
                                       });
    this->signalHolder_.managedConnect(
        getApp()->getWindows()->gifRepaintRequested, [this] {
            if (this->isVisible() && this->grid_->hasAnimatedBadges())
            {
                this->grid_->update();
            }
        });

    this->setMinimumSize(430, 275);
    this->updateStatus();
}

void UserBadgesView::setContext(const QString &login)
{
    const auto normalized = login.trimmed().toLower();
    if (this->login_ == normalized)
    {
        return;
    }
    this->login_ = normalized;
    this->reset();
    if (this->activated_)
    {
        this->load();
    }
}

void UserBadgesView::activate()
{
    this->activated_ = true;
    if (!this->loaded_ && !this->loading_)
    {
        this->load();
    }
}

void UserBadgesView::deactivate()
{
    this->activated_ = false;
}

void UserBadgesView::prefetch()
{
    if (!this->loaded_ && !this->loading_ && validLogin(this->login_))
    {
        this->load();
    }
}

void UserBadgesView::setSeeThrough(bool seeThrough)
{
    this->seeThrough_ = seeThrough;
    this->refreshStyle(this->scale_);
}

void UserBadgesView::refreshStyle(float scale)
{
    this->scale_ = scale;
    const auto font = getApp()->getFonts()->getFont(FontStyle::UiMedium, scale);
    const auto *theme = getTheme();
    auto palette = this->palette();
    palette.setColor(QPalette::Window, theme->window.background);
    palette.setColor(QPalette::WindowText, theme->window.text);
    palette.setColor(QPalette::Base, theme->messages.backgrounds.regular);
    palette.setColor(QPalette::Text, theme->messages.textColors.regular);
    palette.setColor(QPalette::Button,
                     theme->tabs.selected.backgrounds.regular);
    palette.setColor(QPalette::ButtonText, theme->window.text);
    this->setPalette(palette);
    this->setAutoFillBackground(!this->seeThrough_);

    for (auto *widget : this->findChildren<QWidget *>())
    {
        widget->setFont(font);
        widget->setPalette(palette);
    }
    this->setFont(font);

    // The collection sits on the same background as the messages it replaces.
    auto gridPalette = palette;
    gridPalette.setColor(QPalette::Window, theme->messages.backgrounds.regular);
    this->scrollArea_->viewport()->setPalette(gridPalette);
    this->scrollArea_->viewport()->setAutoFillBackground(!this->seeThrough_);
    this->grid_->setPalette(gridPalette);
    // a scroll area turns this on for its widget
    this->grid_->setAutoFillBackground(!this->seeThrough_);

    this->grid_->setStyle(scale, font, theme->messages.textColors.regular,
                          this->seeThrough_);
}

void UserBadgesView::reset()
{
    this->generation_++;
    this->error_.clear();
    this->loaded_ = false;
    this->loading_ = false;
    this->section_ = {};
    this->grid_->setSections({});
    this->updateStatus();
    this->globalBadgeCountChanged.invoke(-1);
    this->profileChanged.invoke({});
}

void UserBadgesView::load()
{
    if (this->loading_ || !validLogin(this->login_))
    {
        this->updateStatus();
        return;
    }

    if (const auto *cached = profileCache().object(this->login_);
        cached != nullptr &&
        QDateTime::currentMSecsSinceEpoch() - cached->fetchedAt <
            CACHE_LIFETIME_MS)
    {
        this->applyProfile(cached->payload);
        return;
    }

    this->error_.clear();
    this->loading_ = true;
    this->updateStatus();
    this->loadingChanged.invoke(true);

    const auto generation = ++this->generation_;
    const auto login = this->login_;
    NetworkRequest(QString::fromLatin1(BADGEHQ_ORIGIN) +
                   QStringLiteral("/api/user/") + login)
        .header("Accept", "application/json")
        .maximumResponseSize(MAX_PAYLOAD_SIZE)
        .timeout(15000)
        .caller(this)
        .onSuccess([this, generation, login](const NetworkResult &result) {
            const auto payload = result.getData();
            profileCache().insert(
                login, new CachedProfile{
                           .payload = payload,
                           .fetchedAt = QDateTime::currentMSecsSinceEpoch(),
                       });
            if (generation != this->generation_)
            {
                return;
            }
            this->loading_ = false;
            this->applyProfile(payload);
        })
        .onError([this, generation](const NetworkResult &result) {
            if (generation != this->generation_)
            {
                return;
            }
            qCWarning(chatterinoApp)
                << "[BadgeHQ] Profile request failed:" << result.formatError();
            this->loading_ = false;
            this->error_ = result.status() == 404
                               ? QStringLiteral("BadgeHQ has no profile for "
                                                "this user")
                               : QStringLiteral("Couldn't load badges from "
                                                "BadgeHQ");
            this->updateStatus();
            this->loadingChanged.invoke(false);
        })
        .execute();
}

void UserBadgesView::applyProfile(const QByteArray &payload)
{
    const auto document = QJsonDocument::fromJson(payload);
    if (!document.isObject())
    {
        profileCache().remove(this->login_);
        this->error_ = QStringLiteral("BadgeHQ sent an unexpected response");
        this->updateStatus();
        this->loadingChanged.invoke(false);
        return;
    }
    const auto root = document.object();

    QSet<QString> worn;
    for (const auto &badge : BadgeHQLookView::wornBadges(root))
    {
        worn.insert(badge.image->url().string);
    }
    QSet<QString> wornTwitch;
    for (const auto &badge : root.value("displayTwitchBadges").toArray())
    {
        wornTwitch.insert(withoutSize(badge.toObject().value("image").toString()));
    }

    // Same sections and order as a profile on BadgeHQ.
    std::vector<UserBadgesGrid::Section> sections(3);
    sections[0].title = "Twitch badges";
    sections[0].emptyText = "No global Twitch badges.";
    auto twitch = root.value("twitchBadges").toArray();
    addBadges(sections[0], twitch, {});
    for (size_t i = 0; i < sections[0].badges.size(); i++)
    {
        auto &badge = sections[0].badges[i];
        badge.worn =
            wornTwitch.contains(withoutSize(badge.image->url().string));
    }

    sections[1].title = "BadgeHQ badges";
    sections[1].emptyText = "No BadgeHQ badges.";
    addBadges(sections[1], root.value("badgehqOwned"), worn);

    auto &third = sections[2];
    third.title = "3rd party badges";
    third.emptyText = "No 3rd party badges.";
    addBadges(third, root.value("seventv").toObject().value("badges"), worn,
              "7TV");
    QMap<QString, QString> names;
    QStringList order{
        "ffz",      "ffzap",     "bttv",   "chatterino", "chatty",
        "dankchat", "chatsen",   "homies", "moltorino",  "bluzyrino",
        "bchat",    "limerino",  "solrino", "streamnook", "jiltv",
        "chatlee",  "wydios",
    };
    for (const auto &source : getApp()->getBadgeHQBadges()->snapshot()->sources())
    {
        names[source.id] = source.name;
        if (!order.contains(source.id) && source.id != u"jilchat")
        {
            order.append(source.id);
        }
    }
    order.append("jilchat");
    for (const auto &id : order)
    {
        addBadges(third, root.value(id + "Badges"), worn,
                  names.value(id, id));
    }

    this->error_.clear();
    this->loaded_ = true;
    this->grid_->setSections(std::move(sections));
    this->updateStatus();
    this->globalBadgeCountChanged.invoke(
        root.value("twitchBadges").toArray().size());
    this->profileChanged.invoke(root);
}

void UserBadgesView::showSection(BadgeSection section)
{
    // the last ones may not reach the top
    this->jumping_ = true;
    this->scrollArea_->widget()->resize(
        this->scrollArea_->widget()->width(),
        std::max(this->scrollArea_->viewport()->height(),
                 this->grid_->minimumHeight()));
    this->scrollArea_->verticalScrollBar()->setValue(
        this->grid_->sectionTop(static_cast<size_t>(section)));
    this->jumping_ = false;
    this->setSection(section);
}

void UserBadgesView::setSection(BadgeSection section)
{
    if (this->section_ != section)
    {
        this->section_ = section;
        this->updateStatus();
        this->sectionChanged.invoke();
    }
}

BadgeSection UserBadgesView::section() const
{
    return this->section_;
}

std::array<qsizetype, 3> UserBadgesView::counts() const
{
    return this->grid_->counts();
}

void UserBadgesView::setCompact(bool compact)
{
    this->compact_ = compact;
    this->updateStatus();
}

bool UserBadgesView::isLoading() const
{
    return this->loading_;
}

void UserBadgesView::updateStatus()
{
    const bool hasLogin = validLogin(this->login_);
    const bool failed = !this->error_.isEmpty();
    this->grid_->setLoading(hasLogin && !failed && !this->loaded_);

    this->profileButton_->setVisible(hasLogin && !this->compact_);
    this->retryButton_->setVisible(failed && hasLogin);
    this->statusLabel_->setText(
        hasLogin ? this->error_
                 : QStringLiteral("Badges are unavailable for this user"));
    this->statusLabel_->setVisible(failed || !hasLogin || !this->compact_);

    static const std::array<QString, 3> names{"Twitch badges", "BadgeHQ badges",
                                              "3rd party badges"};
    const auto counts = this->counts();
    for (size_t i = 0; i < this->sectionButtons_.size(); i++)
    {
        auto *button = this->sectionButtons_[i];
        button->setVisible(this->loaded_ && !this->compact_);
        button->setChecked(static_cast<size_t>(this->section_) == i);
        button->setText(names[i] + ' ' +
                        QLocale().toString(static_cast<qlonglong>(counts[i])));
    }
}

void UserBadgesView::openProfile() const
{
    if (validLogin(this->login_))
    {
        openExternalUrl(profileUrl(this->login_));
    }
}

}  // namespace chatterino
