#pragma once

#include "providers/twitch/TwitchBadge.hpp"

#include <QColor>
#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

namespace chatterino {

/// What a message was checked with, so it can be checked again when the
/// highlights change
struct HighlightSource {
    QString text;
    std::vector<TwitchBadge> badges;
    bool isSubscription = false;
    bool isReceivedWhisper = false;

    /// The color it has if nothing matches
    std::shared_ptr<QColor> ownColor;
    /// Highlighted even if nothing matches
    bool alwaysHighlighted = false;

    /// See HighlightController::refresh
    uint32_t version = 0;
};

}  // namespace chatterino
