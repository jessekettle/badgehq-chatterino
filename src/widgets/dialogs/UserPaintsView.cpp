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

QPixmap paintedName(const QString &name, const Paint *paint, const QFont &font,
                    const QColor &plain, QSize size, qreal dpr)
{
    // room for the shadow
    constexpr int LEFT = 3;
    const QFontMetrics metrics(font);
    const auto text =
        metrics.elidedText(name, Qt::ElideRight, size.width() - LEFT);
    QPixmap picture((QSizeF(size) * dpr).toSize());
    picture.setDevicePixelRatio(dpr);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    const auto top = (size.height() - metrics.height()) / 2.0;
    if (paint == nullptr)
    {
        painter.setFont(font);
        painter.setPen(plain);
        painter.drawText(QPointF(LEFT, top + metrics.ascent()), text);
        return picture;
    }
    // with its shadow, like in chat
    const auto margins = paint->getShadowMargins(1);
    const QSizeF whole(
        metrics.horizontalAdvance(text) + margins.left() + margins.right() + 1,
        metrics.height() + margins.top() + margins.bottom());
    painter.drawPixmap(
        QPointF(LEFT - margins.left(), top - margins.top()),
        paint->getPixmap(text, font, plain, whole, 1, static_cast<float>(dpr),
                         margins, false));
    return picture;
}

class UserPaintsList final : public QWidget
{
public:
    struct Row {
        std::shared_ptr<Paint> paint;
        bool worn = false;
        QRect rect;
        /// Drawn once, for paints that don't move
        QPixmap name;
    };

    struct Group {
        QString title;
        QString logo;
        std::vector<Row> rows;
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

    void setStyle(float scale, const QColor &text)
    {
        this->scale_ = scale;
        this->text_ = text;
        for (auto &group : this->groups_)
        {
            for (auto &row : group.rows)
            {
                row.name = {};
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
            for (const auto &row : group.rows)
            {
                if (row.rect.intersects(view) && row.paint->animated())
                {
                    region += row.rect;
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
        const auto margin = this->px(6);
        auto soft = this->text_;
        soft.setAlphaF(0.72F);

        if (this->groups_.empty())
        {
            painter.setFont(this->textFont(false));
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
            for (auto &row : group.rows)
            {
                if (event->region().intersects(row.rect))
                {
                    this->paintRow(painter, row);
                }
            }
        }
    }

private:
    static constexpr int TITLE_HEIGHT = 22;
    static constexpr int ROW_HEIGHT = 18;

    int px(double size) const
    {
        return std::max(1, qRound(size * this->scale_));
    }

    QFont textFont(bool bold) const
    {
        auto font =
            getApp()->getFonts()->getFont(FontStyle::UiMedium, this->scale_);
        font.setPixelSize(this->px(13));
        font.setBold(bold);
        return font;
    }

    void paintTitle(QPainter &painter, const Group &group, const QRect &rect,
                    const QColor &soft)
    {
        const auto size = this->px(14);
        const QPixmap logo(u":/badgehq/sources/%1.png"_s.arg(group.logo));
        const QRect place(rect.left(), rect.center().y() - (size / 2), size,
                          size);
        painter.drawPixmap(place, logo);

        const auto titleFont = this->textFont(true);
        auto left = place.right() + this->px(5);
        painter.setFont(titleFont);
        painter.setPen(this->text_);
        painter.drawText(rect.adjusted(left - rect.left(), 0, 0, 0),
                         Qt::AlignLeft | Qt::AlignVCenter, group.title);
        left += QFontMetrics(titleFont).horizontalAdvance(group.title) +
                this->px(5);
        painter.setFont(this->textFont(false));
        painter.setPen(soft);
        painter.drawText(rect.adjusted(left - rect.left(), 0, 0, 0),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QLocale().toString(
                             static_cast<qlonglong>(group.rows.size())));
    }

    void paintRow(QPainter &painter, Row &row)
    {
        const auto dpr = this->devicePixelRatioF();
        if (row.name.isNull() || row.name.devicePixelRatio() != dpr)
        {
            auto text = row.paint->getName();
            if (row.worn)
            {
                text += u" (worn)"_s;
            }
            row.name = paintedName(text, row.paint.get(), this->textFont(true),
                                   this->text_, row.rect.size(), dpr);
        }
        painter.drawPixmap(row.rect.topLeft(), row.name);
        if (!row.paint->loaded() || row.paint->animated())
        {
            row.name = {};
        }
    }

    void relayout()
    {
        const auto margin = this->px(6);
        const auto tall = this->px(ROW_HEIGHT);
        const auto width = std::max(tall, this->width() - (2 * margin));
        const int columns = std::max(1, width / this->px(150));
        const auto wide = width / columns;
        int y = 0;
        for (auto &group : this->groups_)
        {
            group.top = y;
            y += this->px(TITLE_HEIGHT);
            // the worn one gets a line of its own
            const bool worn = !group.rows.empty() && group.rows.front().worn;
            if (worn)
            {
                auto &row = group.rows.front();
                row.rect = QRect(margin, y, width, tall);
                row.name = {};
                y += tall;
            }
            for (size_t i = worn ? 1 : 0; i < group.rows.size(); i++)
            {
                auto &row = group.rows[i];
                const auto at = static_cast<int>(i) - (worn ? 1 : 0);
                const QRect rect(margin + ((at % columns) * wide),
                                 y + ((at / columns) * tall),
                                 wide - this->px(6), tall);
                if (rect.size() != row.rect.size())
                {
                    row.name = {};
                }
                row.rect = rect;
            }
            const auto count = static_cast<int>(group.rows.size()) - (worn ? 1 : 0);
            y += ((count + columns - 1) / columns) * tall + this->px(4);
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
                group.rows.push_back(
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
        if (!group.rows.empty())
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
    this->list_->setStyle(scale, theme->messages.textColors.regular);
}

}  // namespace chatterino
