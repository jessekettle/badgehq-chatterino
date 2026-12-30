#include "widgets/settingspages/BadgeProvidersPage.hpp"

#include "Application.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "singletons/Settings.hpp"
#include "widgets/settingspages/GeneralPageView.hpp"
#include "widgets/settingspages/SettingWidget.hpp"

#include <QAbstractItemModel>
#include <QHash>
#include <QHBoxLayout>
#include <QIcon>
#include <QListWidget>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

using namespace chatterino;

constexpr int ID_ROLE = Qt::UserRole;

QStringList savedOrder(const QStringList &normal)
{
    return badgehq::cleanOrder(
        getSettings()->badgehqChatOrder.getValue().split(u',',
                                                         Qt::SkipEmptyParts),
        normal);
}

}  // namespace

namespace chatterino {

BadgeProvidersPage::BadgeProvidersPage()
{
    auto *layout = new QVBoxLayout(this);
    this->view_ = GeneralPageView::withNavigation(this);
    layout->addWidget(this->view_);
    this->initLayout(*this->view_);
}

bool BadgeProvidersPage::filterElements(const QString &query)
{
    return this->view_->filterElements(query) || query.isEmpty();
}

void BadgeProvidersPage::initLayout(GeneralPageView &layout)
{
    auto &s = *getSettings();

    layout.addTitle("Badges in your chat");
    layout.addDescription(
        "Untick a badge to hide it. Drag the rows to change the order badges "
        "show in your chat. Anyone who set their own order on BadgeHQ keeps "
        "theirs.");

    auto *box = new QWidget;
    auto *column = new QVBoxLayout(box);
    column->setContentsMargins(0, 0, 0, 0);
    auto *buttons = new QHBoxLayout;
    const auto button = [&](const QString &text, auto clicked) {
        auto *made = new QPushButton(text);
        QObject::connect(made, &QPushButton::clicked, this, clicked);
        buttons->addWidget(made);
        return made;
    };
    button("All on", [this] {
        this->setAll(true);
    });
    button("All off", [this] {
        this->setAll(false);
    });
    buttons->addStretch();
    this->reset_ = button("Reset order", [this] {
        getSettings()->badgehqChatOrder = QString{};
        this->updateList();
    });
    column->addLayout(buttons);

    this->list_ = new QListWidget;
    this->list_->setDragDropMode(QAbstractItemView::InternalMove);
    this->list_->setDefaultDropAction(Qt::MoveAction);
    this->list_->setIconSize({18, 18});
    this->list_->setUniformItemSizes(true);
    this->list_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    column->addWidget(this->list_);

    QObject::connect(this->list_, &QListWidget::itemChanged, this,
                     [](QListWidgetItem *item) {
                         const auto id = item->data(ID_ROLE).toString();
                         const bool on = item->checkState() == Qt::Checked;
                         if (item->data(Qt::CheckStateRole).isValid() &&
                             BadgeHQBadges::isSourceOn(id) != on)
                         {
                             BadgeHQBadges::setSourceOn(id, on);
                         }
                     });
    // once the drop is over
    QObject::connect(
        this->list_->model(), &QAbstractItemModel::rowsMoved, this,
        [this] {
            this->saveOrder();
        },
        Qt::QueuedConnection);

    this->updateList();
    QStringList keywords{"badges", "sources", "providers", "order", "reorder"};
    for (int i = 0; i < this->list_->count(); i++)
    {
        keywords.append(this->list_->item(i)->text());
    }
    layout.addWidget(box, keywords);

    if (auto *badges = getApp()->getBadgeHQBadges())
    {
        // sources come and go on badgehq.xyz
        this->managedConnections_.managedConnect(badges->badgesUpdated, [this] {
            this->updateList();
        });
    }

    layout.addTitle("Badge looks");
    SettingWidget::checkbox("Show the StreamNook Member badge",
                            s.badgehqStreamNookMember)
        ->setTooltip("The badge every StreamNook user has. Turn it off to see "
                     "only their other StreamNook badges.")
        ->addTo(layout);
    SettingWidget::checkbox("Animate 7TV badges", s.animateSevenTVBadges)
        ->addTo(layout);
    SettingWidget::checkbox("Use custom FrankerFaceZ moderator badges",
                            s.useCustomFfzModeratorBadges)
        ->addKeywords({"ffz"})
        ->addTo(layout);
    SettingWidget::checkbox("Use custom FrankerFaceZ VIP badges",
                            s.useCustomFfzVipBadges)
        ->addKeywords({"ffz"})
        ->addTo(layout);
    layout.addStretch();
}

void BadgeProvidersPage::updateList()
{
    const auto *badges = getApp()->getBadgeHQBadges();
    if (badges == nullptr)
    {
        return;
    }
    const auto snapshot = badges->snapshot();

    QHash<QString, QString> names{
        {"twitch", "Twitch"},
        {"7tv", "7TV"},
        {"badgehq", "BadgeHQ"},
    };
    for (const auto &source : snapshot->sources())
    {
        if (source.enabled)
        {
            names[source.id] = source.name;
        }
    }
    if (names.contains("homies"))
    {
        names["homies-sup"] = "Chatterino Homies, supporter badges";
        names["homies"] = "Chatterino Homies, custom badges";
    }

    const auto order = savedOrder(snapshot->defaultOrder());
    this->reset_->setEnabled(order != snapshot->defaultOrder());
    QStringList shown;
    for (const auto &id : order)
    {
        if (names.contains(id))
        {
            shown << id << names[id]
                  << QString::number(badges->logo(id).isNull())
                  << QString::number(BadgeHQBadges::isSourceOn(id));
        }
    }
    if (shown == this->shown_)
    {
        return;
    }
    this->shown_ = shown;

    const QSignalBlocker block(this->list_);
    this->list_->clear();
    for (const auto &id : order)
    {
        if (!names.contains(id))
        {
            continue;
        }
        auto logo = badges->logo(id);
        if (logo.isNull())
        {
            // its name still lines up
            logo = QPixmap(18, 18);
            logo.fill(Qt::transparent);
        }
        auto *item = new QListWidgetItem(QIcon(logo), names[id], this->list_);
        item->setData(ID_ROLE, id);
        // no dropping onto a row, only between them
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                       Qt::ItemIsDragEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(BadgeHQBadges::isSourceOn(id) ? Qt::Checked
                                                          : Qt::Unchecked);
    }
    const auto rows = this->list_->count();
    this->list_->setFixedHeight(
        (rows * std::max(1, this->list_->sizeHintForRow(0))) +
        (2 * this->list_->frameWidth()) + 2);
}

void BadgeProvidersPage::saveOrder()
{
    QStringList rows;
    for (int i = 0; i < this->list_->count(); i++)
    {
        rows.append(this->list_->item(i)->data(ID_ROLE).toString());
    }
    const auto normal =
        getApp()->getBadgeHQBadges()->snapshot()->defaultOrder();
    // the ones that aren't listed keep their place
    const auto order = badgehq::putBack(savedOrder(normal), rows);
    getSettings()->badgehqChatOrder =
        order == normal ? QString{} : order.join(u',');
    this->updateList();
}

void BadgeProvidersPage::setAll(bool on)
{
    // saved in one go, every change makes chat redraw
    QStringList ids;
    for (int i = 0; i < this->list_->count(); i++)
    {
        ids.append(this->list_->item(i)->data(ID_ROLE).toString());
    }
    BadgeHQBadges::setSourcesOn(ids, on);
    this->updateList();
}

}  // namespace chatterino
