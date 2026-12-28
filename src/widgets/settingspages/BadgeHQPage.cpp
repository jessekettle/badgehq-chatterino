#include "widgets/settingspages/BadgeHQPage.hpp"

#include "Application.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "singletons/Settings.hpp"
#include "widgets/dialogs/BadgeHQNews.hpp"
#include "widgets/settingspages/GeneralPageView.hpp"
#include "widgets/settingspages/SettingWidget.hpp"

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>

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
    this->allSources_ = new QCheckBox("All badges");
    this->allSources_->setToolTip("Turn every badge below on or off");
    this->sources_->addWidget(this->allSources_);
    this->sources_->addSpacing(8);
    QObject::connect(this->allSources_, &QCheckBox::clicked, this,
                     &BadgeHQPage::setAllSources);
    s.badgehqStreamNookMember.connect(
        [this] {
            this->updateAllSources();
        },
        this->managedConnections_, false);
    layout.addWidget(box, keywords << "all badges");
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
    SettingWidget::intInput("Usercard size", s.badgehqUsercardSize,
                            {
                                .min = 60,
                                .max = 200,
                                .singleStep = 10,
                                .suffix = "%",
                            })
        ->addKeywords({"usercard", "scale", "zoom", "bigger", "smaller"})
        ->setTooltip("How big a usercard is when you open one. 100% is the "
                     "same size as the rest of the app.")
        ->addTo(layout);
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
    SettingWidget::checkbox("Fade in once loaded", s.badgehqFadeUsercards)
        ->addKeywords({"usercard", "animate", "animations", "loading"})
        ->conditionallyEnabledBy(s.badgehqUsercards)
        ->addTo(layout);

    layout.addTitle("Tabs");
    SettingWidget::checkbox("Show channel names in their 7TV paint",
                            s.badgehqTabPaints)
        ->addKeywords({"paint", "tab", "tabs", "7tv"})
        ->addTo(layout);

    layout.addTitle("Chat box");
    SettingWidget::checkbox("Enter picks the top emote or name",
                            s.badgehqEnterPicks)
        ->addKeywords({"enter", "send", "completion", "suggestions"})
        ->setTooltip("When off, Enter always sends your message. Tab still "
                     "picks, and so does Enter after using the arrow keys.")
        ->addTo(layout);
    SettingWidget::checkbox("Suggest PotatBotat commands after #",
                            s.includePotatCommands)
        ->addKeywords({"potat", "commands"})
        ->addTo(layout);
    SettingWidget::checkbox("Include PotatBotat shortcuts such as #ga",
                            s.showPotatCommandAliases)
        ->conditionallyEnabledBy(s.includePotatCommands)
        ->addTo(layout);

    layout.addTitle("Vanity");
    SettingWidget::checkbox("BadgeHQ tab in /vanity", s.badgehqVanityTab)
        ->addTo(layout);

    layout.addTitle("Animations");
    SettingWidget::checkbox("Smooth animations", s.smoothAnimations)
        ->addTo(layout);
    SettingWidget::checkbox("Animate chat input", s.animateChatInput)
        ->addTo(layout);

    layout.addTitle("What's new");
    SettingWidget::checkbox("Show what's new after an update",
                            s.badgehqShowNews)
        ->addKeywords({"changelog", "changes", "news"})
        ->addTo(layout);
    layout.addButton("See what's new", [this] {
        showBadgeHQNews(this->window());
    });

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
    this->updateAllSources();
}

void BadgeHQPage::addSource(const QString &id, const QString &name)
{
    if (this->added_.contains(id))
    {
        return;
    }
    this->added_.insert(id);
    SettingWidget::customCheckbox(name, BadgeHQBadges::isSourceOn(id),
                                  [this, id](bool on) {
                                      BadgeHQBadges::setSourceOn(id, on);
                                      this->updateAllSources();
                                  })
        ->addToLayout(this->sources_);
}

void BadgeHQPage::updateAllSources()
{
    const bool all =
        getSettings()->badgehqStreamNookMember &&
        std::ranges::all_of(this->added_, &BadgeHQBadges::isSourceOn);
    this->allSources_->setChecked(all);
}

void BadgeHQPage::setAllSources(bool on)
{
    // saved in one go, every change makes chat redraw
    for (auto *box :
         this->allSources_->parentWidget()->findChildren<QCheckBox *>())
    {
        const QSignalBlocker block(box);
        box->setChecked(on);
    }
    BadgeHQBadges::setSourcesOn(QStringList(this->added_.values()), on);
    getSettings()->badgehqStreamNookMember = on;
}

}  // namespace chatterino
