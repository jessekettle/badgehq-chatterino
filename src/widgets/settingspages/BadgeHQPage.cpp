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
#include <QIcon>
#include <QPixmap>
#include <QSignalBlocker>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>

namespace {

using namespace chatterino;

void addLogo(SettingWidget *row, const QString &id)
{
    constexpr int size = 20;
    const auto *badges = getApp()->getBadgeHQBadges();
    auto logo = badges != nullptr ? badges->logo(id) : QPixmap();
    if (logo.isNull())
    {
        // its name still lines up
        logo = QPixmap(size, size);
        logo.fill(Qt::transparent);
    }
    if (auto *box = row->findChild<QCheckBox *>())
    {
        QIcon icon(logo);
        // still in colour while the switch is greyed out
        icon.addPixmap(logo, QIcon::Disabled);
        box->setIcon(icon);
        box->setIconSize({size, size});
    }
}

}  // namespace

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
    auto *box = new QWidget;
    this->sources_ = new QVBoxLayout(box);
    this->sources_->setContentsMargins(0, 0, 0, 0);

    QStringList keywords{"badges", "sources", "homies supporter",
                         "streamnook member"};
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
    this->updateSources();
    if (auto *badges = getApp()->getBadgeHQBadges())
    {
        // sources come and go on badgehq.xyz
        this->managedConnections_.managedConnect(badges->badgesUpdated, [this] {
            this->updateSources();
        });
    }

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
    SettingWidget::checkbox("Show badges you turned off in chat",
                            s.badgehqUsercardAllBadges)
        ->addKeywords({"usercard", "all badges", "sources"})
        ->setTooltip("The top of a usercard shows someone's badges the way "
                     "they set them up, whatever is switched off "
                     "above. Their messages still follow your chat.")
        ->addTo(layout);
    SettingWidget::checkbox("Round profile pictures", s.badgehqRoundPictures)
        ->addKeywords({"usercard", "avatar", "pfp", "circle", "square"})
        ->setTooltip("JilTV frames are made for round pictures")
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
    SettingWidget::checkbox("Show channel names in their chat colour",
                            s.badgehqTabColors)
        ->addKeywords({"color", "colour", "tab", "tabs", "name"})
        ->setTooltip("A 7TV paint goes first when they have one")
        ->addTo(layout);

    layout.addTitle("Chat");
    SettingWidget::checkbox("Load older messages when you scroll up",
                            s.badgehqScrollBack)
        ->addKeywords({"history", "logs", "scroll", "older", "zonian"})
        ->setTooltip("Keeps going back for as long as the public logs on "
                     "logs.zonian.dev have the channel's chat")
        ->addTo(layout);

    layout.addTitle("Chat box");
    SettingWidget::checkbox("Show emotes while typing", s.badgehqInputEmotes)
        ->addKeywords({"emote", "emoji", "preview", "input", "text box"})
        ->setTooltip("Emotes turn into their picture once you move on to the "
                     "next word. Move the cursor back to edit the name.")
        ->addTo(layout);
    SettingWidget::checkbox("Enter picks the top emote or name",
                            s.badgehqEnterPicks)
        ->addKeywords({"enter", "send", "completion", "suggestions"})
        ->setTooltip("When off, Enter always sends your message. Tab still "
                     "picks, and so does Enter after using the arrow keys.")
        ->addTo(layout);

    layout.addTitle("Vanity");
    SettingWidget::checkbox("Moltorino in /vanity", s.moltorinoVanity)
        ->addKeywords({"moltorino", "vanity"})
        ->setTooltip("The Moltorino badge tab, and sending your badge order "
                     "to Moltorino. BadgeHQ keeps your order either way.")
        ->addTo(layout);

    layout.addTitle("Animations");
    SettingWidget::checkbox("Smooth animations", s.smoothAnimations)
        ->addTo(layout);
    SettingWidget::checkbox("Animate chat input", s.animateChatInput)
        ->addTo(layout);

    layout.addTitle("Changelog");
    SettingWidget::checkbox("Show changelog after an update",
                            s.badgehqShowNews)
        ->addKeywords({"changelog", "changes", "news"})
        ->addTo(layout);
    layout.addButton("View changelog", [this] {
        showBadgeHQNews(this->window());
    });

    layout.addStretch();
}

void BadgeHQPage::updateSources()
{
    const auto *badges = getApp()->getBadgeHQBadges();
    if (badges == nullptr)
    {
        return;
    }
    const auto snapshot = badges->snapshot();

    QStringList shown;
    for (const auto &source : snapshot->sources())
    {
        if (source.enabled)
        {
            shown << source.id << source.name
                  << QString::number(badges->logo(source.id).isNull());
        }
    }
    if (!this->added_.isEmpty() && shown == this->shown_)
    {
        return;
    }
    this->shown_ = shown;
    this->added_.clear();

    // everything below "All badges" and its gap
    while (auto *item = this->sources_->takeAt(2))
    {
        delete item->widget();
        delete item;
    }

    this->addSource("badgehq", "BadgeHQ");
    this->addSource("7tv", "7TV");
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
        if (source.id == u"streamnook")
        {
            this->addStreamNookMember();
        }
    }
    this->updateAllSources();
}

void BadgeHQPage::addSource(const QString &id, const QString &name)
{
    this->added_.insert(id);
    auto *row = SettingWidget::customCheckbox(
        name, BadgeHQBadges::isSourceOn(id), [this, id](bool on) {
            BadgeHQBadges::setSourceOn(id, on);
            this->updateAllSources();
        });
    addLogo(row, id);
    row->addToLayout(this->sources_);
}

void BadgeHQPage::addStreamNookMember()
{
    auto &s = *getSettings();
    auto *row =
        SettingWidget::checkbox("StreamNook Member", s.badgehqStreamNookMember)
            ->setTooltip("The badge every StreamNook user gets");
    addLogo(row, "streamnook");
    row->addToLayout(this->sources_);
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
