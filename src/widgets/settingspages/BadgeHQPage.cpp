#include "widgets/settingspages/BadgeHQPage.hpp"

#include "singletons/Settings.hpp"
#include "widgets/dialogs/BadgeHQNews.hpp"
#include "widgets/dialogs/SettingsDialog.hpp"
#include "widgets/helper/SettingsDialogTab.hpp"
#include "widgets/settingspages/GeneralPageView.hpp"
#include "widgets/settingspages/SettingWidget.hpp"
#include "widgets/settingspages/UsercardSettingsSection.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QTimer>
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

void BadgeHQPage::showUsercards()
{
    QTimer::singleShot(0, this, [this] {
        this->view_->scrollToTitle(this->usercardsTitle_);
    });
}

void BadgeHQPage::initLayout(GeneralPageView &layout)
{
    auto &s = *getSettings();

    this->usercardsTitle_ = layout.addTitle("Usercards");
    auto *other = layout.addDescription(
        "While these are on, they override the <a "
        "href=\"moltorino\">Moltorino usercards</a>. Each has its own "
        "settings, so changing one never changes the other.");
    other->setOpenExternalLinks(false);
    QObject::connect(other, &QLabel::linkActivated, this, [this] {
        if (auto *dialog = dynamic_cast<SettingsDialog *>(this->window()))
        {
            dialog->showUsercards(SettingsTabId::Moltorino);
        }
    });
    SettingWidget::checkbox("Show BadgeHQ usercards", s.badgehqUsercards)
        ->addKeywords({"usercard", "backdrop", "border", "profile"})
        ->setTooltip("Usercards look like people's BadgeHQ profile. When off, "
                     "you get the normal ones.")
        ->addTo(layout);
    auto *size =
        SettingWidget::sliderInput("Usercard size", s.badgehqUsercardSize,
                                   {
                                       .min = 25,
                                       .max = 200,
                                       .suffix = "%",
                                   },
                                   100)
            ->addKeywords({"usercard", "scale", "zoom", "bigger", "smaller"})
            ->setTooltip("100% is the same size as the rest of the app. Type a "
                         "number to go up to 200%.");
    size->greyedOutWithout(s.badgehqUsercards);
    size->addTo(layout);
    addUsercardSettings(layout, s.badgehqCard, &s.badgehqUsercards);

    layout.addTitle("Tabs");
    SettingWidget::checkbox("Show channel names in their 7TV paint",
                            s.badgehqTabPaints)
        ->addKeywords({"paint", "tab", "tabs", "7tv"})
        ->addTo(layout);
    SettingWidget::checkbox("Show channel names in their chat colour",
                            s.badgehqTabColors)
        ->addKeywords({"color", "colour", "tab", "tabs", "name"})
        ->setTooltip("Paints take priority. If someone has a 7TV paint, you "
                     "see that instead of their chat colour.")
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

    layout.addTitle("Animations");
    SettingWidget::checkbox("Animate pages and tabs", s.smoothAnimations)
        ->addTo(layout);
    SettingWidget::checkbox("Animate typing", s.animateChatInput)
        ->addKeywords({"chat input", "cursor", "smooth"})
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

}  // namespace chatterino
