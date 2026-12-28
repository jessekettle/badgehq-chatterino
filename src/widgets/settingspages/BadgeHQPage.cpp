#include "widgets/settingspages/BadgeHQPage.hpp"

#include "Application.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "singletons/Settings.hpp"
#include "widgets/settingspages/GeneralPageView.hpp"
#include "widgets/settingspages/SettingWidget.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QStringList>
#include <QVBoxLayout>

namespace chatterino {

BadgeHQPage::BadgeHQPage()
{
    auto *y = new QVBoxLayout;
    auto *x = new QHBoxLayout;
    this->view_ = GeneralPageView::withNavigation(this);
    x->addWidget(this->view_);
    auto *z = new QFrame;
    z->setLayout(x);
    y->addWidget(z);
    this->setLayout(y);

    this->initLayout(*this->view_);
}

bool BadgeHQPage::filterElements(const QString &query)
{
    return this->view_->filterElements(query) || query.isEmpty();
}

void BadgeHQPage::initLayout(GeneralPageView &layout)
{
    auto &s = *getSettings();

    layout.addTitle("Badges");
    SettingWidget::checkbox("Show every badge from BadgeHQ",
                            s.badgehqChatBadges)
        ->addKeywords({"badgehq", "badges", "sources"})
        ->setTooltip("Shows badges from every source BadgeHQ supports, in the "
                     "order each person picked on badgehq.xyz. When off, only "
                     "the sources Moltorino has built in are shown.")
        ->addTo(layout);

    layout.addTitle("Sources");
    auto *box = new QWidget;
    this->sources_ = new QVBoxLayout(box);
    this->sources_->setContentsMargins(0, 0, 0, 0);

    QStringList keywords{"badges", "sources", "homies supporter"};
    if (const auto *badges = getApp()->getBadgeHQBadges())
    {
        const auto snapshot = badges->snapshot();
        for (const auto &source : snapshot->sources())
        {
            keywords.append(source.name);
        }
    }
    layout.addWidget(box, keywords);
    this->addSources();
    if (auto *badges = getApp()->getBadgeHQBadges())
    {
        // the list might not be here yet, or get new sources
        this->managedConnections_.managedConnect(badges->badgesUpdated, [this] {
            this->addSources();
        });
    }

    SettingWidget::checkbox("StreamNook Member", s.badgehqStreamNookMember)
        ->conditionallyEnabledBy(s.badgehqChatBadges)
        ->setTooltip("The badge every StreamNook user gets")
        ->addTo(layout);

    layout.addTitle("Badge looks");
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
    SettingWidget::checkbox("Use Moltorino badge layouts",
                            s.useCustomBadgeLayouts)
        ->setTooltip("Use the badge order each Moltorino user picked. Only "
                     "used while \"Show every badge from BadgeHQ\" is off, "
                     "BadgeHQ has its own order.")
        ->addTo(layout);

    layout.addTitle("Usercards");
    SettingWidget::checkbox("Show BadgeHQ looks", s.badgehqUsercards)
        ->addKeywords({"usercard", "backdrop", "border", "profile"})
        ->setTooltip("People's worn badges, painted name, leaderboard place, "
                     "backdrop and border from badgehq.xyz")
        ->addTo(layout);
    SettingWidget::checkbox("Move backdrops, borders and effects",
                            s.badgehqMovingUsercards)
        ->addKeywords({"usercard", "animate", "animations"})
        ->conditionallyEnabledBy(s.badgehqUsercards)
        ->addTo(layout);

    layout.addTitle("Animations");
    SettingWidget::checkbox("Smooth animations", s.smoothAnimations)
        ->addTo(layout);
    SettingWidget::checkbox("Animate chat input", s.animateChatInput)
        ->addTo(layout);

    layout.addStretch();
}

void BadgeHQPage::addSources()
{
    this->addSource("badgehq", "BadgeHQ");
    this->addSource("7tv", "7TV");

    const auto *badges = getApp()->getBadgeHQBadges();
    if (badges == nullptr)
    {
        return;
    }
    const auto snapshot = badges->snapshot();
    for (const auto &source : snapshot->sources())
    {
        if (!source.enabled)
        {
            continue;
        }
        this->addSource(source.id, source.name);
        if (source.id == u"homies")
        {
            this->addSource("homies-sup", "Homies Supporter");
        }
    }
}

void BadgeHQPage::addSource(const QString &id, const QString &name)
{
    if (this->added_.contains(id))
    {
        return;
    }
    this->added_.insert(id);
    SettingWidget::customCheckbox(name, BadgeHQBadges::isSourceOn(id),
                                  [id](bool on) {
                                      BadgeHQBadges::setSourceOn(id, on);
                                  })
        ->addToLayout(this->sources_);
}

}  // namespace chatterino
