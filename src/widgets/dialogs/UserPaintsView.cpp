#include "widgets/dialogs/UserPaintsView.hpp"

#include "Application.hpp"
#include "providers/seventv/paints/Paint.hpp"
#include "singletons/Fonts.hpp"
#include "singletons/Theme.hpp"
#include "singletons/WindowManager.hpp"
#include "widgets/dialogs/BadgeHQLookView.hpp"

#include <QFontMetrics>
#include <QJsonArray>
#include <QLocale>
#include <QPainter>
#include <QPaintEvent>
#include <QScrollBar>

#include <algorithm>
#include <memory>
#include <vector>

namespace chatterino {

using namespace Qt::Literals::StringLiterals;

class UserPaintsList final : public QWidget
{
public:
    struct Pill {
        std::shared_ptr<Paint> paint;
        bool worn = false;
        QRect rect;
        /// Drawn once, for paints that don't move
        QPixmap name;
    };

    struct Group {
        QString title;
        QString logo;
        std::vector<Pill> pills;
        int top = 0;
    };

    using QWidget::QWidget;

    void setGroups(std::vector<Group> groups)
    {
        this->groups_ = std::move(groups);
        this->relayout();
    }

    void setMessage(const QString &message)
    {
        this->message_ = message;
        this->update();
    }

    void setStyle(float scale, const QColor &text, bool light)
    {
        this->scale_ = scale;
        this->text_ = text;
        this->light_ = light;
        for (auto &group : this->groups_)
        {
            for (auto &pill : group.pills)
            {
                pill.name = {};
            }
        }
        this->relayout();
    }

    /// The part of the list with moving paints in it
    QRegion moving() const
    {
        const auto view = this->visibleRegion().boundingRect();
        QRegion region;
        for (const auto &group : this->groups_)
        {
            for (const auto &pill : group.pills)
            {
                if (pill.rect.intersects(view) && pill.paint->animated())
                {
                    region += pill.rect;
                }
            }
        }
        return region;
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        this->relayout();
    }

    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto margin = this->px(10);
        auto soft = this->text_;
        soft.setAlphaF(0.72F);

        if (this->groups_.empty())
        {
            painter.setFont(this->textFont(13, false));
            painter.setPen(soft);
            painter.drawText(QRect(margin, 0, this->width() - (2 * margin),
                                   this->px(40)),
                             Qt::AlignLeft | Qt::AlignVCenter, this->message_);
            return;
        }

        for (auto &group : this->groups_)
        {
            const QRect title(margin, group.top, this->width() - (2 * margin),
                              this->px(TITLE_HEIGHT));
            if (title.intersects(event->rect()))
            {
                this->paintTitle(painter, group, title, soft);
            }
            for (auto &pill : group.pills)
            {
                if (event->region().intersects(pill.rect))
                {
                    this->paintPill(painter, pill);
                }
            }
        }
    }

private:
    static constexpr int TITLE_HEIGHT = 36;
    static constexpr int PILL_HEIGHT = 30;
    static constexpr int GAP = 6;

    int px(double size) const
    {
        return std::max(1, qRound(size * this->scale_));
    }

    QFont textFont(int pixels, bool bold) const
    {
        auto font =
            getApp()->getFonts()->getFont(FontStyle::UiMedium, this->scale_);
        font.setPixelSize(this->px(pixels));
        font.setBold(bold);
        return font;
    }

    void paintTitle(QPainter &painter, const Group &group, const QRect &rect,
                    const QColor &soft)
    {
        const auto size = this->px(18);
        const QPixmap logo(u":/badgehq/sources/%1.png"_s.arg(group.logo));
        const QRect place(rect.left(), rect.center().y() - (size / 2), size,
                          size);
        painter.drawPixmap(place, logo);

        const auto titleFont = this->textFont(15, true);
        auto left = place.right() + this->px(8);
        painter.setFont(titleFont);
        painter.setPen(this->text_);
        painter.drawText(rect.adjusted(left - rect.left(), 0, 0, 0),
                         Qt::AlignLeft | Qt::AlignVCenter, group.title);
        left += QFontMetrics(titleFont).horizontalAdvance(group.title) +
                this->px(8);
        painter.setFont(this->textFont(13, false));
        painter.setPen(soft);
        painter.drawText(rect.adjusted(left - rect.left(), 0, 0, 0),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QLocale().toString(
                             static_cast<qlonglong>(group.pills.size())));
    }

    void paintPill(QPainter &painter, Pill &pill)
    {
        const QRectF box = QRectF(pill.rect).adjusted(1, 1, -1, -1);
        // paints are made for dark chats
        painter.setPen(QPen(pill.worn      ? QColor(0xa9, 0x70, 0xff)
                            : this->light_ ? QColor(0, 0, 0, 60)
                                           : QColor(244, 242, 255, 31),
                            pill.worn ? this->px(2) : 1));
        painter.setBrush(QColor(9, 8, 13, this->light_ ? 225 : 158));
        painter.drawRoundedRect(box, box.height() / 2, box.height() / 2);

        const auto inner =
            pill.rect.adjusted(this->px(12), 0, -this->px(12), 0);
        const auto dpr = this->devicePixelRatioF();
        if (!pill.name.isNull() && pill.name.devicePixelRatio() == dpr)
        {
            painter.drawPixmap(inner.topLeft(), pill.name);
            return;
        }

        const auto font = this->textFont(13, true);
        const QFontMetrics metrics(font);
        const auto text = metrics.elidedText(pill.paint->getName(),
                                             Qt::ElideRight, inner.width());
        QPixmap name((QSizeF(inner.size()) * dpr).toSize());
        name.setDevicePixelRatio(dpr);
        name.fill(Qt::transparent);
        {
            const QRectF area(0, (inner.height() - metrics.height()) / 2.0,
                              metrics.horizontalAdvance(text),
                              metrics.height());
            QPainter inside(&name);
            inside.setFont(font);
            QPen pen;
            pen.setBrush(
                pill.paint->asBrush(QColor(0xef, 0xed, 0xf5), area));
            inside.setPen(pen);
            inside.drawText(QPointF(0, area.top() + metrics.ascent()), text);
        }
        painter.drawPixmap(inner.topLeft(), name);
        if (pill.paint->loaded() && !pill.paint->animated())
        {
            pill.name = name;
        }
    }

    void relayout()
    {
        const auto margin = this->px(10);
        const auto gap = this->px(GAP);
        const auto tall = this->px(PILL_HEIGHT);
        const auto widest = std::max(tall, this->width() - (2 * margin));
        const QFontMetrics metrics(this->textFont(13, true));
        int y = 0;
        for (auto &group : this->groups_)
        {
            group.top = y;
            y += this->px(TITLE_HEIGHT);
            int x = margin;
            for (auto &pill : group.pills)
            {
                const auto wide = std::min(
                    widest, metrics.horizontalAdvance(pill.paint->getName()) +
                                this->px(26));
                if (x > margin && x + wide > margin + widest)
                {
                    x = margin;
                    y += tall + gap;
                }
                if (wide != pill.rect.width())
                {
                    pill.name = {};
                }
                pill.rect = QRect(x, y, wide, tall);
                x += wide + gap;
            }
            y += tall + this->px(10);
        }
        if (this->minimumHeight() != y)
        {
            this->setMinimumHeight(y);
        }
        this->update();
    }

    std::vector<Group> groups_;
    QString message_;
    QColor text_;
    float scale_ = 1;
    bool light_ = false;
};

UserPaintsView::UserPaintsView(QWidget *parent)
    : QScrollArea(parent)
{
    this->setAttribute(Qt::WA_NoMousePropagation);
    this->setFrameShape(QFrame::NoFrame);
    this->setWidgetResizable(true);
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->list_ = new UserPaintsList(this);
    this->setWidget(this->list_);

    // pictures come in later, and some of them move
    this->signalHolder_.managedConnect(getApp()->getWindows()->layoutRequested,
                                       [this](Channel *) {
                                           if (this->isVisible())
                                           {
                                               this->list_->update();
                                           }
                                       });
    this->signalHolder_.managedConnect(
        getApp()->getWindows()->gifRepaintRequested, [this] {
            if (this->isVisible())
            {
                this->list_->update(this->list_->moving());
            }
        });
    this->setProfile({});
}

void UserPaintsView::setProfile(const QJsonObject &profile)
{
    this->profile_ = profile;
    this->built_ = false;
    this->list_->setGroups({});
    this->list_->setMessage(profile.isEmpty()
                                ? u"Couldn't load paints from BadgeHQ."_s
                                : u"No paints."_s);
    if (this->isVisible())
    {
        this->build();
    }
}

void UserPaintsView::setLoading(bool loading)
{
    if (loading)
    {
        this->setProfile({});
        this->list_->setMessage(u"Loading paints..."_s);
    }
    else if (this->profile_.isEmpty())
    {
        this->setProfile({});
    }
}

void UserPaintsView::build()
{
    if (this->built_)
    {
        return;
    }
    this->built_ = true;

    std::vector<UserPaintsList::Group> groups;
    const auto add = [&](const QString &title, const QString &logo,
                         const QJsonObject &worn, const QJsonArray &rest) {
        UserPaintsList::Group group{.title = title, .logo = logo};
        // the one they wear goes first
        const auto wornID = worn["id"_L1].toString();
        const auto push = [&](const QJsonObject &json, bool isWorn) {
            if (auto paint = badgeHQPaint(json);
                paint && !paint->getName().isEmpty())
            {
                group.pills.push_back(
                    {.paint = std::move(paint), .worn = isWorn});
            }
        };
        if (!worn.isEmpty())
        {
            push(worn, true);
        }
        for (const auto &value : rest)
        {
            const auto json = value.toObject();
            if (worn.isEmpty() || json["id"_L1].toString() != wornID)
            {
                push(json, false);
            }
        }
        if (!group.pills.empty())
        {
            groups.push_back(std::move(group));
        }
    };
    const auto seventv = this->profile_["seventv"_L1].toObject();
    add(u"7TV paints"_s, u"7tv"_s, seventv["activePaint"_L1].toObject(),
        seventv["paints"_L1].toArray());
    add(u"JilTV paints"_s, u"jiltv"_s, this->profile_["jiltvPaint"_L1].toObject(),
        this->profile_["jiltvPaints"_L1].toArray());
    this->list_->setGroups(std::move(groups));
}

void UserPaintsView::showEvent(QShowEvent *event)
{
    QScrollArea::showEvent(event);
    this->build();
}

void UserPaintsView::setSeeThrough(bool seeThrough)
{
    this->seeThrough_ = seeThrough;
    this->refreshStyle(this->scale_);
}

void UserPaintsView::refreshStyle(float scale)
{
    this->scale_ = scale;
    const auto *theme = getTheme();
    auto palette = this->palette();
    // the scroll bar takes these
    palette.setColor(QPalette::Window, theme->window.background);
    palette.setColor(QPalette::WindowText, theme->window.text);
    palette.setColor(QPalette::Base, theme->messages.backgrounds.regular);
    palette.setColor(QPalette::Text, theme->messages.textColors.regular);
    palette.setColor(QPalette::Button,
                     theme->tabs.selected.backgrounds.regular);
    palette.setColor(QPalette::ButtonText, theme->window.text);
    this->setPalette(palette);
    this->verticalScrollBar()->setPalette(palette);
    palette.setColor(QPalette::Window, theme->messages.backgrounds.regular);
    this->viewport()->setPalette(palette);
    this->viewport()->setAutoFillBackground(!this->seeThrough_);
    this->list_->setPalette(palette);
    this->list_->setAutoFillBackground(!this->seeThrough_);
    this->list_->setStyle(scale, theme->messages.textColors.regular,
                          theme->isLightTheme());
}

}  // namespace chatterino
