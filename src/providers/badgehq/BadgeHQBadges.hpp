#pragma once

#include "common/Aliases.hpp"
#include "providers/badgehq/BadgeHQData.hpp"
#include "util/QStringHash.hpp"  // IWYU pragma: keep

#include <utility>
#include <optional>
#include <boost/unordered/unordered_flat_map.hpp>
#include <pajlada/signals/signal.hpp>
#include <pajlada/signals/signalholder.hpp>
#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <array>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <vector>

namespace chatterino {

struct Emote;
class Image;
using ImagePtr = std::shared_ptr<Image>;

/// Badges from BadgeHQ: its own ones and every source it supports.
class BadgeHQBadges final : public QObject
{
public:
    BadgeHQBadges();

    void initialize();

    /// BadgeHQ's own badges only
    std::vector<std::shared_ptr<const Emote>> getBadges(
        const UserId &userID) const;

    badgehq::SnapshotPtr snapshot() const;
    badgehq::Switches switches() const;
    std::shared_ptr<const Emote> emote(const badgehq::BadgePtr &badge) const;

    /// One of BadgeHQ's own badges, null if it isn't in the list
    std::shared_ptr<const Emote> ownBadge(const QString &id) const;

    /// Shows a badge change right away, the list takes a while to have it
    void setWorn(const QString &userID, const QStringList &ids);
    /// An own order (empty for the normal one) and hidden sources just saved
    void setOrder(const QString &userID, const QStringList &order,
                  const QStringList &hidden);

    /// A badge for usercards. Some are huge GIFs that only fit in the memory
    /// limit once they're shrunk.
    static ImagePtr cardImage(const QString &url);

    /// A source's logo, null if it isn't here (yet)
    QPixmap logo(const QString &source) const;

    static bool isSourceOn(const QString &provider);
    static void setSourceOn(const QString &provider, bool on);
    static void setSourcesOn(const QStringList &providers, bool on);

    pajlada::Signals::NoArgSignal badgesUpdated;

private:
    /// Puts own changes in the list that's known now
    void applyOwn();
    struct FeedState {
        QString version;
        QElapsedTimer lastLoad;
        bool inFlight = false;
    };

    void loadCached();
    void poll();
    void request(badgehq::Feed feed, const QString &version);
    void apply(badgehq::Feed feed, const QString &version,
               const badgehq::ListPtr &list);
    /// Gets the logos of sources that are newer than this build
    void loadLogos();
    void updateSwitches();
    void queueUpdate();

    FeedState &state(badgehq::Feed feed);

    struct Worn {
        std::optional<QStringList> ids;
        /// Order and hidden sources
        std::optional<std::pair<QStringList, QStringList>> look;
        QElapsedTimer since;
    };
    /// Own changes that the list may not have yet, by user ID
    QHash<QString, Worn> worn_;

    mutable std::shared_mutex mutex_;
    badgehq::SnapshotPtr snapshot_;
    badgehq::Switches switches_;

    /// Emotes are only made for badges that are seen, and kept across reloads
    mutable std::mutex emotesMutex_;
    mutable boost::unordered_flat_map<QString, std::shared_ptr<const Emote>>
        emotes_;

    std::array<FeedState, badgehq::FEED_COUNT> feeds_;
    mutable QHash<QString, QPixmap> logos_;
    QSet<QString> requestedLogos_;
    bool versionsInFlight_ = false;
    bool cacheLoaded_ = false;
    QTimer pollTimer_;
    QTimer updateTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
