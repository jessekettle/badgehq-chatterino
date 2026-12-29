#include "providers/badgehq/BadgeHQChatBadges.hpp"

#include "Application.hpp"
#include "messages/Emote.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "providers/bluzyrino/BluzyrinoBadges.hpp"
#include "providers/bttv/BttvBadges.hpp"
#include "providers/chatterino/ChatterinoBadges.hpp"
#include "providers/ffz/FfzBadges.hpp"
#include "providers/ffzap/FfzApBadges.hpp"
#include "providers/homies/HomiesBadges.hpp"
#include "providers/jilchat/JilChatBadges.hpp"
#include "providers/moltorino/MoltorinoSupporterBadges.hpp"
#include "providers/seventv/SeventvBadges.hpp"
#include "providers/twitch/TwitchChannel.hpp"
#include "providers/wydios/WydiosBadges.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace chatterino {
namespace {

/// Sources the app can look up itself, in its own order
const QStringList &nativeProviders()
{
    static const QStringList providers{
        "chatterino", "ffz",    "ffzap",     "bttv", "bluzyrino", "jilchat",
        "wydios",     "badgehq", "moltorino", "7tv",  "homies",    "homies-sup",
    };
    return providers;
}

void appendNative(std::vector<ChatBadge> &out, const QString &provider,
                  const ChatBadgeUser &user)
{
    auto *app = getApp();
    const UserId userID{user.userID};

    const auto add = [&](const EmotePtr &emote, MessageElementFlag flag,
                         const QColor &background = {}) {
        if (emote)
        {
            out.push_back({
                .provider = provider,
                .emote = emote,
                .flag = flag,
                .background = background,
            });
        }
    };

    if (provider == u"chatterino")
    {
        if (const auto badge = app->getChatterinoBadges()->getBadge(userID))
        {
            add(*badge, MessageElementFlag::BadgeChatterino);
        }
    }
    else if (provider == u"ffz")
    {
        for (const auto &badge : app->getFfzBadges()->getUserBadges(userID))
        {
            add(badge.emote, MessageElementFlag::BadgeFfz, badge.color);
        }
    }
    else if (provider == u"ffzap")
    {
        if (auto *badges = app->getFfzApBadges())
        {
            if (const auto badge = badges->getBadge(userID))
            {
                add(badge->emote, MessageElementFlag::BadgeFfzAp, badge->color);
            }
        }
    }
    else if (provider == u"bttv")
    {
        if (const auto badge = app->getBttvBadges()->getBadge(userID))
        {
            add(*badge, MessageElementFlag::BadgeBttv);
        }
    }
    else if (provider == u"bluzyrino")
    {
        if (auto *badges = app->getBluzyrinoBadges())
        {
            for (const auto &badge : badges->getBadges(userID))
            {
                add(badge, MessageElementFlag::BadgeBluzyrino);
            }
        }
    }
    else if (provider == u"jilchat")
    {
        if (auto *badges = app->getJilChatBadges())
        {
            for (const auto &badge : badges->getBadges(userID))
            {
                add(badge, MessageElementFlag::BadgeJilChat);
            }
        }
    }
    else if (provider == u"wydios")
    {
        if (auto *badges = app->getWydiosBadges())
        {
            for (const auto &badge : badges->getBadges(userID))
            {
                add(badge, MessageElementFlag::BadgeWydios);
            }
        }
    }
    else if (provider == u"badgehq")
    {
        if (auto *badges = app->getBadgeHQBadges())
        {
            for (const auto &badge : badges->getBadges(userID))
            {
                add(badge, MessageElementFlag::BadgeBadgeHQ);
            }
        }
    }
    else if (provider == u"moltorino")
    {
        if (auto *badges = app->getMoltorinoSupporterBadges())
        {
            for (const auto &badge : badges->getBadges(user.userID))
            {
                if (badge.emote)
                {
                    add(badge.emote, MessageElementFlag::BadgeMoltorino);
                    break;
                }
            }
        }
    }
    else if (provider == u"7tv")
    {
        if (const auto badge = app->getSeventvBadges()->getBadge(userID))
        {
            add(*badge, MessageElementFlag::BadgeSevenTV);
        }
    }
    else if (provider == u"homies" || provider == u"homies-sup")
    {
        auto *homies = app->getHomiesBadges();
        if (homies == nullptr)
        {
            return;
        }
        // the first one is the custom badge, the rest are supporter ones
        const auto badges = homies->getBadges(user.userID);
        if (provider == u"homies-sup")
        {
            for (size_t i = 1; i < badges.size(); ++i)
            {
                add(badges[i], MessageElementFlag::BadgeHomiesSupporter);
            }
            return;
        }
        auto *moltorino = app->getMoltorinoSupporterBadges();
        if (moltorino == nullptr ||
            moltorino->decorationsEnabledForUser(user.userID,
                                                 user.isCurrentUser))
        {
            add(badges[0], MessageElementFlag::BadgeHomiesCustom);
        }
    }
}

}  // namespace

std::vector<ChatBadge> ffzChannelChatBadges(const TwitchChannel *channel,
                                            const QString &userID)
{
    std::vector<ChatBadge> result;
    if (channel == nullptr)
    {
        return result;
    }
    for (const auto &badge : channel->ffzChannelBadges(userID))
    {
        result.push_back({
            .provider = QStringLiteral("ffz"),
            .emote = badge.emote,
            .flag = MessageElementFlag::BadgeFfz,
            .background = badge.color,
        });
    }
    return result;
}

std::vector<ChatBadge> resolveChatBadges(const BadgeHQBadges &provider,
                                         const ChatBadgeUser &user,
                                         const std::vector<ChatBadge> &extra,
                                         bool all)
{
    std::vector<ChatBadge> result;

    // switched off after this message arrived: the app's own badges, unsorted
    if (!provider.replacesProviders())
    {
        result = extra;
        for (const auto &native : nativeProviders())
        {
            appendNative(result, native, user);
        }
        return result;
    }

    const auto snapshot = provider.snapshot();
    const auto switches = all ? badgehq::Switches{} : provider.switches();

    const auto found = snapshot->badges(user.userID, user.login, switches);
    for (const auto &badge : found)
    {
        result.push_back({
            .provider = badge->provider,
            .emote = provider.emote(badge),
            .flag = MessageElementFlag::BadgeBadgeHQ,
            .background =
                badge->color.isEmpty() ? QColor{} : QColor(badge->color),
            .frame = badge->frame,
        });
    }

    for (const auto &native : nativeProviders())
    {
        // 7TV badges only ever come from 7TV
        const bool use =
            native == u"7tv"
                ? snapshot->allowed(native, user.userID, switches)
                : snapshot->needsNative(native, user.userID, found, switches);
        if (use)
        {
            appendNative(result, native, user);
        }
    }

    for (const auto &badge : extra)
    {
        if (snapshot->allowed(badge.provider, user.userID, switches))
        {
            result.push_back(badge);
        }
    }

    std::ranges::stable_sort(result, {}, [&](const ChatBadge &badge) {
        return snapshot->position(badge.provider, user.userID);
    });
    return result;
}

BadgeHQBadgesElement::BadgeHQBadgesElement(ChatBadgeUser user)
    : MessageElement(MessageElementFlag::BadgeBadgeHQ)
    , user_(std::move(user))
{
}

void BadgeHQBadgesElement::addExtra(const QString &provider,
                                    std::unique_ptr<MessageElement> element)
{
    this->extra_.push_back({
        .provider = provider,
        .element = std::move(element),
    });
}

std::vector<ChatBadge> BadgeHQBadgesElement::badges() const
{
    const auto *provider = getApp()->getBadgeHQBadges();
    if (provider == nullptr)
    {
        return {};
    }

    std::vector<ChatBadge> extra;
    for (const auto &[name, element] : this->extra_)
    {
        const auto *badge = dynamic_cast<const BadgeElement *>(element.get());
        extra.push_back({
            .provider = name,
            .emote = badge != nullptr ? badge->getEmote() : nullptr,
            .element = element.get(),
        });
    }
    return resolveChatBadges(*provider, this->user_, extra);
}

void BadgeHQBadgesElement::addToContainer(MessageLayoutContainer &container,
                                          const MessageLayoutContext &ctx)
{
    // every badge checks its own flag
    for (const auto &badge : this->badges())
    {
        this->elementFor(badge)->addToContainer(container, ctx);
    }
}

MessageElement *BadgeHQBadgesElement::elementFor(const ChatBadge &badge)
{
    if (badge.element != nullptr)
    {
        return badge.element;
    }

    const auto made =
        std::ranges::find_if(this->made_, [&](const auto &element) {
            return element->getEmote() == badge.emote &&
                   element->frame() == badge.frame &&
                   element->getFlags() == badge.flag;
        });
    if (made != this->made_.end())
    {
        return made->get();
    }

    if (badge.background.isValid())
    {
        this->made_.push_back(std::make_unique<FfzBadgeElement>(
            badge.emote, badge.flag, badge.background));
    }
    else
    {
        this->made_.push_back(
            std::make_unique<BadgeElement>(badge.emote, badge.flag));
        this->made_.back()->setFrame(badge.frame);
    }
    return this->made_.back().get();
}

QJsonObject BadgeHQBadgesElement::toJson() const
{
    auto base = MessageElement::toJson();
    base[QLatin1String("type")] = QStringLiteral("BadgeHQBadgesElement");
    base[QLatin1String("userId")] = this->user_.userID;

    QJsonArray extra;
    for (const auto &it : this->extra_)
    {
        extra.append(it.element->toJson());
    }
    base[QLatin1String("extra")] = extra;
    return base;
}

std::string_view BadgeHQBadgesElement::type() const
{
    return TYPE;
}

std::unique_ptr<MessageElement> BadgeHQBadgesElement::clone() const
{
    auto result = std::make_unique<BadgeHQBadgesElement>(this->user_);
    result->cloneFrom(*this);
    for (const auto &it : this->extra_)
    {
        result->addExtra(it.provider, it.element->clone());
    }
    return result;
}

}  // namespace chatterino
