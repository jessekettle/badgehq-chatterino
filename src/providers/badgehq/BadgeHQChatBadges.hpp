#pragma once

#include "messages/MessageElement.hpp"
#include "providers/badgehq/BadgeHQData.hpp"

#include <QColor>
#include <QSet>
#include <QString>

#include <memory>
#include <vector>

namespace chatterino {

class BadgeHQBadges;
class TwitchChannel;

struct ChatBadge {
    /// Place in the badge order, see badgehq::Badge
    QString provider;
    EmotePtr emote;
    MessageElementFlag flag = MessageElementFlag::BadgeBadgeHQ;
    /// Drawn behind the badge if valid
    QColor background;
    /// Picture drawn over the badge, empty for none
    QString frame;
    /// Set if this badge already has an element
    MessageElement *element = nullptr;
};

struct ChatBadgeUser {
    QString userID;
    QString login;
    bool isCurrentUser = false;
};

/// FFZ badges that only exist in this channel
std::vector<ChatBadge> ffzChannelChatBadges(const TwitchChannel *channel,
                                            const QString &userID);

/// Changes to a look that aren't saved yet
struct ChatBadgeChanges {
    /// Used instead of the provider's one if set
    badgehq::SnapshotPtr snapshot;
    /// Sources that only have the badges in `extra`
    QSet<QString> replaced;
};

/// All badges to draw for a user, in order. `extra` are badges that aren't in
/// any list, like the Twitch one ("twitch"), they're sorted in with the rest.
/// `all` is with the ones that are switched off in the settings.
std::vector<ChatBadge> resolveChatBadges(const BadgeHQBadges &provider,
                                         const ChatBadgeUser &user,
                                         const std::vector<ChatBadge> &extra,
                                         bool all = false,
                                         const ChatBadgeChanges &changes = {});

/// A user's badges from every source. They're looked up on layout, so messages
/// that are already in chat follow the settings and list updates.
class BadgeHQBadgesElement final : public MessageElement
{
public:
    static constexpr std::string_view TYPE = "badgehq-badges";

    explicit BadgeHQBadgesElement(ChatBadgeUser user);

    /// Adds a badge that isn't in any list
    void addExtra(const QString &provider,
                  std::unique_ptr<MessageElement> element);

    std::vector<ChatBadge> badges() const;

    void addToContainer(MessageLayoutContainer &container,
                        const MessageLayoutContext &ctx) override;

    QJsonObject toJson() const override;
    std::string_view type() const override;
    std::unique_ptr<MessageElement> clone() const override;

private:
    struct Extra {
        QString provider;
        std::unique_ptr<MessageElement> element;
    };

    MessageElement *elementFor(const ChatBadge &badge);

    ChatBadgeUser user_;
    std::vector<Extra> extra_;
    /// Layouts point to these, so they're kept as long as the message
    std::vector<std::unique_ptr<BadgeElement>> made_;
};

}  // namespace chatterino
