#include "widgets/settingspages/UsercardSettingsSection.hpp"

#include "singletons/Settings.hpp"
#include "widgets/settingspages/GeneralPageView.hpp"
#include "widgets/settingspages/SettingWidget.hpp"

namespace chatterino {

void addUsercardSettings(GeneralPageView &view, UsercardSettings &s,
                         BoolSetting *onlyWith)
{
    const auto add = [&view, onlyWith](SettingWidget *widget) {
        if (onlyWith != nullptr)
        {
            widget->greyedOutWithout(*onlyWith);
        }
        widget->addTo(view);
    };

    view.addSubtitle("Profile details");

    add(SettingWidget::checkbox("Show badges", s.showUsercardBadges)
            ->setTooltip(
                "Show the user's badges in usercards. Which badges show "
                "is set in General and BadgeHQ."));
    add(SettingWidget::checkbox("Show 7TV paint name",
                                s.showUsercardSevenTVPaint)
            ->setTooltip(
                "Show the user's 7TV paint name and link to 7Database when "
                "available."));
    add(SettingWidget::checkbox("Show follower count",
                                s.showUsercardFollowerCount));
    add(SettingWidget::checkbox("Show account creation date",
                                s.showUsercardCreatedDate));
    add(SettingWidget::checkbox("Show when the user was last live",
                                s.showUsercardLastLive)
            ->setTooltip(
                "Show when the user was last live. Hover over it to see the "
                "stream title."));
    add(SettingWidget::checkbox("Show user color", s.showUsercardColor)
            ->setTooltip("Show the user's Twitch chat color."));
    add(SettingWidget::checkbox("Show Twitch status", s.showUsercardStatus)
            ->setTooltip(
                "Show whether the user is Staff, a verified bot, a Partner, "
                "an Affiliate, or not an Affiliate."));

    add(SettingWidget::checkbox("Show chatter count",
                                s.showUsercardChatterCount)
            ->setTooltip("Show the current chatter count when available."));
    add(SettingWidget::checkbox("Show follow date", s.showUsercardFollowage)
            ->setTooltip("Show when the user started following the channel."));
    add(SettingWidget::checkbox("Show follow duration",
                                s.showUsercardFollowageRelativeTime)
            ->setTooltip(
                "Show how long the user has followed next to the date, "
                "such as (1y 3m), (3 weeks), or (12 days)."));
    add(SettingWidget::checkbox("Show subscription length",
                                s.showUsercardSubage)
            ->setTooltip("Show how many months the user has been subscribed."));
    add(SettingWidget::checkbox("Show subscription duration",
                                s.showUsercardSubageRelativeTime)
            ->setTooltip(
                "Show a compact year and month value alongside the total "
                "months after the first year."));
    add(SettingWidget::checkbox("Show who gifted the subscription",
                                s.showUsercardSubGiftSource)
            ->setTooltip(
                "Show the gifter when the current subscription was gifted."));
    add(SettingWidget::checkbox("Show name history button",
                                s.showUsercardNameHistoryButton)
            ->setTooltip(
                "Show a compact usercard button for previous Twitch names."));
    add(SettingWidget::checkbox("Show usercard banners", s.showUsercardBanners)
            ->setTooltip("Show the user's profile banner on their usercard if "
                         "they have one."));
    const std::vector<std::pair<QString, QVariant>> bannerDisplayModes{
        {"Above usercard", "above"}, {"Behind profile", "background"}};
    add(SettingWidget::dropdown("Banner display", s.usercardBannerDisplayMode,
                                bannerDisplayModes)
            ->setTooltip("Choose where the user's profile banner is displayed.")
            ->conditionallyEnabledBy(s.showUsercardBanners));

    add(SettingWidget::checkbox("Show follow button in usercards",
                                s.showFollowButtonInUsercard)
            ->setTooltip(
                "Show a button for following or unfollowing the channel "
                "below the profile picture on Twitch usercards."));

    view.addSubtitle("Actions");
    view.addDescription(
        "Put each action in the usercard bar, keep it in More, or hide it.");
    view.addDescription(
        "For custom buttons, add a usercard label to a command in Settings > "
        "Commands. "
        "Commands can open URLs or run actions for the selected user.");
    const std::vector<std::pair<QString, QVariant>> actionPlacements{
        {"Action bar", "bar"}, {"More menu", "menu"}, {"Hidden", "hidden"}};
    add(SettingWidget::dropdown("Moderator comments",
                                s.usercardCommentsActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Logs view", s.usercardLogsActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Roles", s.usercardRolesActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Badges", s.usercardBadgesActionPlacement,
                                actionPlacements)
            ->setTooltip("Show every badge a user owns, loaded from their "
                         "BadgeHQ profile when you open it."));
    add(SettingWidget::dropdown("Paints", s.usercardPaintsActionPlacement,
                                actionPlacements)
            ->setTooltip(
                "Show every 7TV and JilTV paint a user has, loaded from "
                "their BadgeHQ profile."));
    add(SettingWidget::dropdown("Notes", s.usercardNotesActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Block user", s.usercardBlockActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Hide user", s.usercardHideActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Ignore highlights",
                                s.usercardIgnoreHighlightsActionPlacement,
                                actionPlacements));
    add(SettingWidget::dropdown("Cross ban", s.usercardCrossBanActionPlacement,
                                actionPlacements)
            ->setTooltip(
                "Ban a user across channels available to your saved account."));
    add(SettingWidget::dropdown("Cross unban",
                                s.usercardCrossUnbanActionPlacement,
                                actionPlacements)
            ->setTooltip("Unban a user across channels available to your saved "
                         "account."));
    add(SettingWidget::checkbox(
            "Show cross ban and cross unban in channels you don't moderate",
            s.showCrossActionsInUnmoderatedChannels)
            ->setTooltip(
                "Use your saved account's channels even when you cannot "
                "moderate the channel you are viewing."));
    add(SettingWidget::dropdown("Usercard", s.usercardUsercardActionPlacement,
                                actionPlacements)
            ->setTooltip(
                "Open Twitch's web usercard or the user's YouTube channel."));

    view.addSubtitle("Message history");

    add(SettingWidget::checkbox("Show a button to load older messages",
                                s.showUsercardLoadMoreMessagesButton)
            ->setTooltip(
                "Show a usercard button for loading older messages when "
                "your saved Moltorino login can moderate the channel."));
    add(SettingWidget::checkbox("Load older messages automatically",
                                s.alwaysLoadMoreUsercardMessages)
            ->setTooltip(
                "Start loading older usercard messages without waiting for "
                "a click."));

    view.addSubtitle("Logs view");
    add(SettingWidget::checkbox("Show newest logs at the bottom",
                                s.userLogsNewestAtBottom));
    add(SettingWidget::checkbox("Show dates in user logs", s.showUserLogsDate)
            ->setTooltip(
                "Show the message date alongside its time in user logs."));
    add(SettingWidget::dropdown(
            "User log date style", s.userLogsDateStyle,
            {{"Compact (Aug 21)", "compact"},
             {"ISO (2026-08-21)", "iso"},
             {"Month first (Aug 21, 2026)", "month-first"},
             {"Day first (21 Aug 2026)", "day-first"},
             {"Numeric month first (08/21/2026)", "numeric-month-first"},
             {"Numeric day first (21/08/2026)", "numeric-day-first"}})
            ->conditionallyEnabledBy(s.showUserLogsDate));
    add(SettingWidget::dropdown(
        "User log time style", s.userLogsTimeStyle,
        {{"24 hour (14:05)", "24h-minute"},
         {"24 hour with seconds (14:05:09)", "24h-second"},
         {"12 hour (2:05 PM)", "12h-minute"},
         {"12 hour with seconds (2:05:09 PM)", "12h-second"}}));

    view.addSubtitle("Role controls");
    add(SettingWidget::checkbox("Show role buttons as a lead moderator",
                                s.showLeadModRoleButtons)
            ->setTooltip(
                "Show role buttons on usercards when Twitch confirms you "
                "are a lead moderator."));
    add(SettingWidget::checkbox("Show the editor and lead moderator menu",
                                s.showUsercardRoleManagementMenu)
            ->setTooltip(
                "Show a usercard menu for adding or removing editor and lead "
                "moderator roles. These actions still require a saved "
                "broadcaster "
                "login."));
}

}  // namespace chatterino
