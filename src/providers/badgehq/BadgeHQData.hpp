#pragma once

#include "util/QStringHash.hpp"  // IWYU pragma: keep

#include <boost/unordered/unordered_flat_map.hpp>
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

/// BadgeHQ's badge lists and the rules for who wears what in which order.
/// No network, images or settings in here.
namespace chatterino::badgehq {

/// The lists BadgeHQ serves
enum class Feed : size_t {
    BadgeHQ,
    Homies,
    HomiesSupport,
    Moltorino,
    ThirdParty,
};
constexpr size_t FEED_COUNT = 5;

struct Badge {
    /// Place in the badge order: "ffz", "homies", "homies-sup", "badgehq"...
    QString provider;
    QString tooltip;
    /// Only set for BadgeHQ's own badges
    QString id;
    /// 1x, 2x and 4x
    std::array<QString, 3> images;
    /// Background colour, empty for none
    QString color;
    /// Picture that goes on top at the same size, empty for none
    QString frame;

    bool isStreamNookMember() const;
};
using BadgePtr = std::shared_ptr<const Badge>;

struct OwnedBadge {
    QString id;
    QString title;
    QString description;
    QString image;
};

/// A heading and the badges under it that can be had right now
struct AvailableBadges {
    QString section;
    QStringList ids;
};

struct Source {
    QString id;
    QString name;
    QString site;
    QString icon;
    int order = 0;
    bool enabled = true;
};

struct List {
    using Owners = boost::unordered_flat_map<QString, std::vector<BadgePtr>>;

    /// By Twitch user ID
    Owners ids;
    /// By lowercase login, for sources that don't know IDs
    Owners logins;

    /// BadgeHQ list only
    QHash<QString, BadgePtr> byID;
    QHash<QString, QStringList> orders;
    QHash<QString, QStringList> hidden;
    /// Every badge there is
    std::vector<OwnedBadge> catalog;
    /// What the site offers right now, nullopt if it doesn't say
    std::optional<std::vector<AvailableBadges>> available;

    /// Third party list only
    std::vector<Source> sources;
};
using ListPtr = std::shared_ptr<const List>;

/// Returns null if the payload isn't a list of this kind
ListPtr parseList(Feed feed, const QByteArray &payload);

/// What an account owns and wears. An empty ID is no badge.
struct OwnBadges {
    std::vector<OwnedBadge> badges;
    std::vector<OwnedBadge> staffBadges;
    QString badge;
    QString staff;
    QSet<QString> animated;
    /// Empty while they use the normal order
    QStringList order;
    QStringList hidden;

    const OwnedBadge *find(const QString &id) const;
};

/// Returns nullopt if the payload isn't an account's badges
std::optional<OwnBadges> parseOwnBadges(const QByteArray &payload);

/// Partner is worn without any other BadgeHQ badge
bool isWornAlone(const QString &badge);

struct LockedBadge {
    OwnedBadge badge;
    /// Heading it goes under
    QString section;
};

/// Badges that can be had right now but aren't owned. `sales` are the limited
/// time sales that are on, for when the site doesn't say what's available.
std::vector<LockedBadge> lockedBadges(const List &list, const OwnBadges &own,
                                      const QSet<QString> &sales);

/// IDs in the badge list of what's worn, staff badge first
QStringList wornBadges(const OwnBadges &own, const QString &badge,
                       const QString &staff);

/// The next request needed to wear these, nullopt when they're worn
std::optional<QJsonObject> nextChange(const OwnBadges &own,
                                      const QString &badge,
                                      const QString &staff);

/// `list` with this user's badges replaced
ListPtr withWorn(const ListPtr &list, const QString &userID,
                 const QStringList &ids);

/// `list` with this user's order (empty for the normal one) and hidden sources
/// replaced
ListPtr withOrder(const ListPtr &list, const QString &userID,
                  const QStringList &order, const QStringList &hidden);

/// What the user switched off in the settings
struct Switches {
    QSet<QString> off;
    bool streamNookMember = true;
};

/// "channel" badges always stay in front, only "twitch" ones move
bool isChannelBadgeSet(QStringView setID);

/// The badge in `setIDs` that moves as "twitch". Twitch only shows one chosen
/// badge and it's the last, so any before it are channel ones.
std::optional<size_t> chosenTwitchBadge(const std::vector<QString> &setIDs);

const QStringList &builtinOrder();

/// Adds sources that aren't in `order`, each after the one it follows
QStringList withNewSources(QStringList order, std::vector<Source> sources);

/// Every provider once: unknown ones dropped, missing ones put after the one
/// they follow in `defaults`
QStringList cleanOrder(const QStringList &order, const QStringList &defaults);

/// `order` after the ones in `moved` were dragged around: they share the places
/// they had, everything else stays where it was
QStringList putBack(const QStringList &order, const QStringList &moved);

bool isHidden(const QStringList &hidden, QStringView provider);

/// All lists as they're currently known. Immutable.
class Snapshot
{
public:
    Snapshot();
    /// `chatOrder` is for everyone without an own order, empty for the normal one
    explicit Snapshot(std::array<ListPtr, FEED_COUNT> lists,
                      const QStringList &chatOrder = {});

    const std::array<ListPtr, FEED_COUNT> &lists() const;
    bool loaded(Feed feed) const;

    /// Sources in BadgeHQ's order
    const std::vector<Source> &sources() const;
    const QStringList &defaultOrder() const;

    /// False if `provider` is switched off by BadgeHQ (or gone from its list),
    /// the user or its owner
    bool allowed(QStringView provider, const QString &userID,
                 const Switches &switches) const;

    /// Everything to draw for this user from the lists, without duplicates
    std::vector<BadgePtr> badges(const QString &userID, const QString &login,
                                 const Switches &switches) const;

    /// Whether the app's own provider has to stand in for `provider`.
    /// `found` is what badges() returned.
    bool needsNative(const QString &provider, const QString &userID,
                     const std::vector<BadgePtr> &found,
                     const Switches &switches) const;

    /// Place of `provider` in this user's badges, lowest first
    int position(const QString &provider, const QString &userID) const;

private:
    /// Whether BadgeHQ took this source off its list
    bool removed(QStringView provider) const;

    using Ranks = QHash<QString, int>;

    std::array<ListPtr, FEED_COUNT> lists_;
    std::vector<Source> sources_;
    QStringList defaultOrder_;
    /// For people without an own order
    Ranks chatRanks_;
    QHash<QString, Ranks> userRanks_;
};
using SnapshotPtr = std::shared_ptr<const Snapshot>;

}  // namespace chatterino::badgehq
