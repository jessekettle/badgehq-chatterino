// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common/FlagsEnum.hpp"
#include "common/UniqueAccess.hpp"
#include "controllers/highlights/HighlightCheck.hpp"
#include "messages/Message.hpp"
#include "singletons/Settings.hpp"

#include <pajlada/settings.hpp>
#include <pajlada/settings/settinglistener.hpp>
#include <pajlada/signals/signal.hpp>
#include <pajlada/signals/signalholder.hpp>
#include <QColor>
#include <QObject>
#include <QUrl>

#include <atomic>
#include <cstdint>
#include <utility>
#include <vector>

namespace chatterino {

class TwitchBadge;
struct Message;
struct MessageParseArgs;
class AccountController;
enum class MessageFlag : std::int64_t;
using MessageFlags = FlagsEnum<MessageFlag>;

class HighlightController final
{
public:
    HighlightController(Settings &settings, AccountController *accounts);

    [[nodiscard]] std::pair<bool, HighlightResult> check(
        const MessageParseArgs &args,
        const std::vector<TwitchBadge> &twitchBadges, const QString &senderName,
        const QString &originalMessage, const MessageFlags &messageFlags,
        MessagePlatform platform = MessagePlatform::AnyOrTwitch,
        const QString &senderID = {}, const QString &channelName = {},
        bool forceMatchRanges = false) const;

    /// Keeps what `message` is about to be checked with
    void remember(const Message &message, const MessageParseArgs &args,
                  const std::vector<TwitchBadge> &twitchBadges,
                  const QString &text) const;

    /// Checks a message again if the highlights changed since the last time.
    /// Never plays a sound.
    void refresh(const Message &message) const;

    /// The messages that already exist need a #refresh
    pajlada::Signals::NoArgSignal changed;

private:

    void rebuildChecks(Settings &settings);

    UniqueAccess<std::vector<HighlightCheck>> checks_;
    std::atomic<uint32_t> version_{1};

    QObject lifetimeGuard_;
    pajlada::SettingListener rebuildListener_;
    pajlada::Signals::SignalHolder signalHolder_;
};

}
