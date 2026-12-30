#include "providers/badgehq/BadgeHQData.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QUrl>

#include <algorithm>
#include <limits>
#include <utility>

namespace chatterino::badgehq {
namespace {

constexpr auto ORIGIN = "https://www.badgehq.xyz";

QString toId(const QJsonValue &value)
{
    return value.isDouble() ? QString::number(value.toInteger())
                            : value.toString();
}

QString webUrl(const QString &value)
{
    const QUrl url(value);
    if (value.size() > 2048 || !url.isValid() || url.host().isEmpty() ||
        (url.scheme() != QStringLiteral("https") &&
         url.scheme() != QStringLiteral("http")))
    {
        return {};
    }
    return value;
}

/// The list can still name an old host, the images are always on this one
QString badgehqUrl(const QString &value)
{
    const QUrl url(value, QUrl::StrictMode);
    if (value.isEmpty() || value.size() > 2048 || !url.isValid() ||
        !url.path().startsWith(QStringLiteral("/badges/")))
    {
        return {};
    }
    auto result = QString::fromLatin1(ORIGIN) + url.path(QUrl::FullyEncoded);
    if (url.hasQuery())
    {
        result += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
    }
    return result;
}

/// Null if there's nothing to draw. Missing sizes use the next smaller one.
BadgePtr makeBadge(Badge badge)
{
    if (badge.tooltip.isEmpty() || badge.tooltip.size() > 256 ||
        badge.images[0].isEmpty())
    {
        return nullptr;
    }
    for (size_t i = 1; i < badge.images.size(); ++i)
    {
        if (badge.images[i].isEmpty())
        {
            badge.images[i] = badge.images[i - 1];
        }
    }
    return std::make_shared<const Badge>(std::move(badge));
}

void addOwner(List::Owners &owners, const QString &key, const BadgePtr &badge)
{
    if (key.isEmpty())
    {
        return;
    }
    auto &owned = owners[key];
    if (std::ranges::find(owned, badge) == owned.end())
    {
        owned.push_back(badge);
    }
}

QHash<QString, QStringList> parseStringLists(const QJsonValue &value)
{
    QHash<QString, QStringList> result;
    const auto object = value.toObject();
    for (auto it = object.begin(); it != object.end(); ++it)
    {
        QStringList entries;
        for (const auto &entry : it.value().toArray())
        {
            entries.append(entry.toString());
        }
        if (!entries.isEmpty())
        {
            result.insert(it.key(), entries);
        }
    }
    return result;
}

bool parseBadgeHQ(const QJsonObject &root, List &list)
{
    if (!root.value("users").isObject())
    {
        return false;
    }

    auto &badges = list.byID;
    for (const auto &value : root.value("badges").toArray())
    {
        const auto object = value.toObject();
        const auto images = object.value("images").toObject();
        const auto id = object.value("id").toString();
        auto badge = makeBadge({
            .provider = QStringLiteral("badgehq"),
            .tooltip = object.value("tooltip").toString(),
            .id = id,
            .images = {badgehqUrl(images.value("1x").toString()),
                       badgehqUrl(images.value("2x").toString()),
                       badgehqUrl(images.value("3x").toString())},
            .color = {},
        });
        if (badge && !id.isEmpty())
        {
            badges.insert(id, badge);
            auto title = badge->tooltip;
            if (title.startsWith(QStringLiteral("BadgeHQ ")))
            {
                title.remove(0, 8);
            }
            list.catalog.push_back({
                .id = id,
                .title = title,
                .description = object.value("description").toString(),
                .image = badge->images[1],
            });
        }
    }

    const auto users = root.value("users").toObject();
    for (auto it = users.begin(); it != users.end(); ++it)
    {
        for (const auto &id : it.value().toObject().value("badges").toArray())
        {
            if (const auto badge = badges.value(id.toString()))
            {
                addOwner(list.ids, it.key(), badge);
            }
        }
    }

    if (root.value("available").isArray())
    {
        auto &available = list.available.emplace();
        for (const auto &value : root.value("available").toArray())
        {
            const auto object = value.toObject();
            AvailableBadges section{
                .section = object.value("section").toString(),
                .ids = {},
            };
            for (const auto &id : object.value("badges").toArray())
            {
                section.ids.append(id.toString());
            }
            available.push_back(std::move(section));
        }
    }

    list.orders = parseStringLists(root.value("orders"));
    list.hidden = parseStringLists(root.value("hidden"));
    return true;
}

bool parseHomies(const QJsonObject &root, List &list, bool support)
{
    for (const auto &value : root.value("badges").toArray())
    {
        const auto object = value.toObject();
        const auto badge = makeBadge({
            .provider = support ? QStringLiteral("homies-sup")
                                : QStringLiteral("homies"),
            .tooltip = object.value("tooltip").toString(),
            .id = {},
            .images = {webUrl(object.value("image1").toString()),
                       webUrl(object.value("image2").toString()),
                       webUrl(object.value("image3").toString())},
            .color = {},
        });
        if (!badge)
        {
            continue;
        }
        if (support)
        {
            for (const auto &user : object.value("users").toArray())
            {
                addOwner(list.ids, toId(user), badge);
            }
        }
        else
        {
            addOwner(list.ids, toId(object.value("userId")), badge);
        }
    }
    return true;
}

bool parseMoltorino(const QJsonObject &root, List &list)
{
    if (!root.value("users").isObject())
    {
        return false;
    }

    struct Entry {
        BadgePtr badge;
        int priority;
    };
    QHash<QString, Entry> badges;
    for (const auto &value : root.value("badges").toArray())
    {
        const auto object = value.toObject();
        const auto images = object.value("images").toObject();
        const auto badge = makeBadge({
            .provider = QStringLiteral("moltorino"),
            .tooltip = object.value("tooltip").toString(),
            .id = {},
            .images = {webUrl(images.value("1x").toString()),
                       webUrl(images.value("2x").toString()),
                       webUrl(images.value("3x").toString())},
            .color = {},
        });
        if (badge)
        {
            badges.insert(object.value("id").toString(),
                          {badge, object.value("priority").toInt(999)});
        }
    }

    const auto users = root.value("users").toObject();
    for (auto it = users.begin(); it != users.end(); ++it)
    {
        const auto user = it.value().toObject();
        if (user.value("hidden").toArray().contains(QStringLiteral("m")))
        {
            continue;
        }

        // the one they picked, else their highest one
        const auto active = badges.constFind(user.value("activeBadge").toString());
        if (active != badges.constEnd())
        {
            addOwner(list.ids, it.key(), active->badge);
            continue;
        }
        const Entry *best = nullptr;
        for (const auto &id : user.value("badges").toArray())
        {
            const auto owned = badges.constFind(id.toString());
            if (owned != badges.constEnd() &&
                (best == nullptr || owned->priority < best->priority))
            {
                best = &*owned;
            }
        }
        if (best != nullptr)
        {
            addOwner(list.ids, it.key(), best->badge);
        }
    }
    return true;
}

bool parseThirdParty(const QJsonObject &root, List &list)
{
    QSet<QString> known;
    for (const auto &value : root.value("sources").toArray())
    {
        const auto object = value.toObject();
        Source source{
            .id = object.value("id").toString(),
            .name = object.value("name").toString(),
            .site = webUrl(object.value("site").toString()),
            .icon = webUrl(object.value("icon").toString()),
            .order = object.value("order").toInt(),
            .enabled = object.value("enabled").toBool(true),
        };
        // the switches are saved as a comma separated list
        if (source.id.isEmpty() || source.id.contains(QLatin1Char(',')))
        {
            continue;
        }
        if (source.name.isEmpty())
        {
            source.name = source.id;
        }
        known.insert(source.id);
        list.sources.push_back(std::move(source));
    }
    std::ranges::stable_sort(list.sources, {}, &Source::order);

    for (const auto &value : root.value("badges").toArray())
    {
        const auto object = value.toObject();
        const auto provider = object.value("s").toString();
        if (!known.contains(provider) && !builtinOrder().contains(provider))
        {
            continue;
        }
        const auto badge = makeBadge({
            .provider = provider,
            .tooltip = object.value("t").toString(),
            .id = {},
            .images = {webUrl(object.value("i1").toString()),
                       webUrl(object.value("i2").toString()),
                       webUrl(object.value("i3").toString())},
            .color = object.value("c").toString(),
            .frame = {},
        });
        if (!badge)
        {
            continue;
        }
        // not everyone with this badge has the same frame
        const auto frames = object.value("frames").toObject();
        for (const auto &user : object.value("users").toArray())
        {
            const auto id = toId(user);
            const auto frame = webUrl(frames.value(id).toString());
            if (frame.isEmpty())
            {
                addOwner(list.ids, id, badge);
                continue;
            }
            auto framed = std::make_shared<Badge>(*badge);
            framed->frame = frame;
            addOwner(list.ids, id, framed);
        }
        for (const auto &login : object.value("logins").toArray())
        {
            addOwner(list.logins, login.toString().toLower(), badge);
        }
    }
    return true;
}

Feed feedOf(QStringView provider)
{
    if (provider == u"badgehq")
    {
        return Feed::BadgeHQ;
    }
    if (provider == u"homies")
    {
        return Feed::Homies;
    }
    if (provider == u"homies-sup")
    {
        return Feed::HomiesSupport;
    }
    if (provider == u"moltorino")
    {
        return Feed::Moltorino;
    }
    return Feed::ThirdParty;
}

QHash<QString, int> ranksOf(const QStringList &order)
{
    QHash<QString, int> ranks;
    for (qsizetype i = 0; i < order.size(); ++i)
    {
        ranks.insert(order.at(i), static_cast<int>(i));
    }
    return ranks;
}

}  // namespace

bool Badge::isStreamNookMember() const
{
    return this->provider == u"streamnook" &&
           (this->tooltip == u"StreamNook Member" ||
            this->images[0].contains(u"streamnook-logo.png"));
}

ListPtr parseList(Feed feed, const QByteArray &payload)
{
    const auto document = QJsonDocument::fromJson(payload);
    const auto root = document.object();
    if (!document.isObject() || !root.value("badges").isArray())
    {
        return nullptr;
    }

    auto list = std::make_shared<List>();
    bool ok = false;
    switch (feed)
    {
        case Feed::BadgeHQ:
            ok = parseBadgeHQ(root, *list);
            break;
        case Feed::Homies:
            ok = parseHomies(root, *list, false);
            break;
        case Feed::HomiesSupport:
            ok = parseHomies(root, *list, true);
            break;
        case Feed::Moltorino:
            ok = parseMoltorino(root, *list);
            break;
        case Feed::ThirdParty:
            ok = parseThirdParty(root, *list);
            break;
    }
    if (!ok)
    {
        return nullptr;
    }
    return list;
}

const OwnedBadge *OwnBadges::find(const QString &id) const
{
    for (const auto *owned : {&this->badges, &this->staffBadges})
    {
        const auto it = std::ranges::find(*owned, id, &OwnedBadge::id);
        if (it != owned->end())
        {
            return &*it;
        }
    }
    return nullptr;
}

std::optional<OwnBadges> parseOwnBadges(const QByteArray &payload)
{
    const auto root = QJsonDocument::fromJson(payload).object();
    if (!root.value("badge").isObject())
    {
        return std::nullopt;
    }

    const auto parseOwned = [](const QJsonObject &slot) {
        std::vector<OwnedBadge> owned;
        for (const auto &value : slot.value("owned").toArray())
        {
            const auto object = value.toObject();
            const auto id = object.value("id").toString();
            if (!id.isEmpty())
            {
                owned.push_back({
                    .id = id,
                    .title = object.value("title").toString(id),
                    .description = object.value("description").toString(),
                    .image = webUrl(object.value("image").toString()),
                });
            }
        }
        return owned;
    };

    const auto badge = root.value("badge").toObject();
    const auto staff = root.value("staff").toObject();
    OwnBadges own{
        .badges = parseOwned(badge),
        .staffBadges = parseOwned(staff),
        .badge = badge.value("selected").toString(),
        .staff = staff.value("selected").toString(),
        .animated = {},
        .order = {},
        .hidden = {},
    };
    for (const auto &id : root.value("order").toArray())
    {
        own.order.append(id.toString());
    }
    for (const auto &id : root.value("hidden").toArray())
    {
        own.hidden.append(id.toString());
    }
    const auto animated = root.value("animated").toObject();
    for (auto it = animated.begin(); it != animated.end(); ++it)
    {
        if (it.value().toBool())
        {
            own.animated.insert(it.key());
        }
    }
    return own;
}

std::vector<LockedBadge> lockedBadges(const List &list, const OwnBadges &own,
                                      const QSet<QString> &sales)
{
    if (list.available)
    {
        std::vector<LockedBadge> locked;
        for (const auto &[section, ids] : *list.available)
        {
            for (const auto &id : ids)
            {
                const auto it =
                    std::ranges::find(list.catalog, id, &OwnedBadge::id);
                if (it != list.catalog.end() && own.find(id) == nullptr)
                {
                    locked.push_back({*it, section});
                }
            }
        }
        return locked;
    }

    static const QStringList tiers{"supporter", "super_supporter",
                                   "mega_supporter", "top_supporter"};
    static const QHash<QString, QString> saleOf{
        {"miami_sunset", "miami"},
        {"xmas_fireplace", "christmas"},
        {"xmas_tree", "christmas"},
        {"discord_snowman", "christmas"},
    };
    static const QStringList sections{
        QStringLiteral("Supporter badges"), QStringLiteral("Limited time"),
        QStringLiteral("Gemstone badges"),  QStringLiteral("Flag badges"),
        QStringLiteral("Free badges"),
    };
    const auto rank = [](const QString &id) -> std::pair<int, int> {
        if (const auto tier = tiers.indexOf(id); tier >= 0)
        {
            return {0, static_cast<int>(tier)};
        }
        if (saleOf.contains(id))
        {
            return {1, 0};
        }
        if (id.startsWith(u"gem_"))
        {
            return {2, id == u"gem_holographic" ? 1 : 0};
        }
        if (id.startsWith(u"flag_"))
        {
            return {3, 0};
        }
        if (id == u"one_year_cake" || id == u"bug_reporter")
        {
            return {4, 0};
        }
        // staff, or gone for good
        return {-1, 0};
    };

    std::vector<LockedBadge> locked;
    for (const auto &badge : list.catalog)
    {
        const auto section = rank(badge.id).first;
        const auto sale = saleOf.constFind(badge.id);
        if (section < 0 || own.find(badge.id) != nullptr ||
            (sale != saleOf.constEnd() && !sales.contains(*sale)))
        {
            continue;
        }
        locked.push_back({badge, sections[section]});
    }
    std::ranges::stable_sort(locked, {}, [&](const LockedBadge &it) {
        return rank(it.badge.id);
    });
    return locked;
}

bool isWornAlone(const QString &badge)
{
    return badge == u"partner";
}

QStringList wornBadges(const OwnBadges &own, const QString &badge,
                       const QString &staff)
{
    QStringList ids;
    if (!staff.isEmpty() && !isWornAlone(badge))
    {
        ids.append(staff);
    }
    if (!badge.isEmpty())
    {
        // stays still next to a staff badge
        const bool animated = ids.isEmpty() && own.animated.contains(badge);
        ids.append(animated ? badge + QStringLiteral("_animated") : badge);
    }
    return ids;
}

std::optional<QJsonObject> nextChange(const OwnBadges &own,
                                      const QString &badge,
                                      const QString &staff)
{
    const auto toValue = [](const QString &id) {
        return id.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(id);
    };
    // the badge goes first, a staff badge can't be set next to Partner
    if (own.badge != badge)
    {
        return QJsonObject{{"badge", toValue(badge)}};
    }
    if (own.staff != staff && !isWornAlone(badge))
    {
        return QJsonObject{{"staff", toValue(staff)}};
    }
    return std::nullopt;
}

ListPtr withWorn(const ListPtr &list, const QString &userID,
                 const QStringList &ids)
{
    std::vector<BadgePtr> worn;
    for (const auto &id : ids)
    {
        if (const auto badge = list->byID.value(id))
        {
            worn.push_back(badge);
        }
    }
    auto changed = std::make_shared<List>(*list);
    if (worn.empty())
    {
        changed->ids.erase(userID);
    }
    else
    {
        changed->ids[userID] = std::move(worn);
    }
    return changed;
}

ListPtr withOrder(const ListPtr &list, const QString &userID,
                  const QStringList &order, const QStringList &hidden)
{
    auto changed = std::make_shared<List>(*list);
    if (order.isEmpty())
    {
        changed->orders.remove(userID);
    }
    else
    {
        changed->orders[userID] = order;
    }
    if (hidden.isEmpty())
    {
        changed->hidden.remove(userID);
    }
    else
    {
        changed->hidden[userID] = hidden;
    }
    return changed;
}

bool isChannelBadgeSet(QStringView setID)
{
    static const QSet<QString> sets{
        "channel",         "broadcaster",     "moderator",
        "lead_moderator",  "vip",             "artist-badge",
        "staff",           "admin",           "global_mod",
        "bot-badge",       "subscriber",      "founder",
        "sub-gifter",      "sub-gift-leader", "gifter-leader",
        "bits",            "bits-leader",     "anonymous-cheerer",
        "hype-train",      "predictions",     "moments",
        "clip-champ",      "clips-leader",    "no_audio",
        "no_video",
    };
    return sets.contains(setID.toString()) || setID.startsWith(u"pinata-");
}

std::optional<size_t> chosenTwitchBadge(const std::vector<QString> &setIDs)
{
    for (auto i = setIDs.size(); i > 0; --i)
    {
        const auto &setID = setIDs[i - 1];
        if (!setID.isEmpty() && !isChannelBadgeSet(setID))
        {
            return i - 1;
        }
    }
    return std::nullopt;
}

const QStringList &builtinOrder()
{
    static const QStringList order{
        "twitch",    "ffz",       "ffzap",      "bttv",       "chatterino",
        "chatty",    "dankchat",  "homies",     "homies-sup", "moltorino",
        "bluzyrino", "bchat",     "limerino",   "solrino",    "streamnook",
        "jiltv",     "chatlee",   "jilchat",    "7tv",        "badgehq",
    };
    return order;
}

QStringList withNewSources(QStringList order, std::vector<Source> sources)
{
    std::ranges::stable_sort(sources, {}, &Source::order);
    QString previous;
    for (const auto &source : sources)
    {
        if (!order.contains(source.id))
        {
            const auto at = previous.isEmpty()
                                ? order.indexOf(QStringLiteral("7tv"))
                                : order.indexOf(previous) + 1;
            order.insert(std::max<qsizetype>(at, 0), source.id);
        }
        previous = source.id;
    }
    return order;
}

QStringList cleanOrder(const QStringList &order, const QStringList &defaults)
{
    QStringList result;
    for (const auto &provider : order)
    {
        if (defaults.contains(provider) && !result.contains(provider))
        {
            result.append(provider);
        }
    }
    for (qsizetype i = 0; i < defaults.size(); ++i)
    {
        if (result.contains(defaults.at(i)))
        {
            continue;
        }
        qsizetype at = 0;
        for (auto j = i - 1; j >= 0; --j)
        {
            const auto found = result.indexOf(defaults.at(j));
            if (found != -1)
            {
                at = found + 1;
                break;
            }
        }
        result.insert(at, defaults.at(i));
    }
    return result;
}

QStringList putBack(const QStringList &order, const QStringList &moved)
{
    auto result = order;
    qsizetype next = 0;
    for (auto &id : result)
    {
        if (moved.contains(id))
        {
            id = moved.at(next++);
        }
    }
    return result;
}

bool isHidden(const QStringList &hidden, QStringView provider)
{
    if (hidden.contains(provider))
    {
        return true;
    }
    if (provider == u"homies")
    {
        return hidden.contains(QStringLiteral("homies-custom"));
    }
    // "homies" is both kinds
    return provider == u"homies-sup" && hidden.contains(QStringLiteral("homies"));
}

Snapshot::Snapshot()
    : Snapshot(std::array<ListPtr, FEED_COUNT>{})
{
}

Snapshot::Snapshot(std::array<ListPtr, FEED_COUNT> lists,
                   const QStringList &chatOrder)
    : lists_(std::move(lists))
{
    if (const auto &third = this->lists_[size_t(Feed::ThirdParty)])
    {
        this->sources_ = third->sources;
    }
    this->defaultOrder_ = withNewSources(builtinOrder(), this->sources_);
    this->defaultOrder_.removeIf([this](const auto &id) {
        return this->removed(id);
    });
    this->chatRanks_ = ranksOf(cleanOrder(chatOrder, this->defaultOrder_));

    if (const auto &own = this->lists_[size_t(Feed::BadgeHQ)])
    {
        for (auto it = own->orders.begin(); it != own->orders.end(); ++it)
        {
            this->userRanks_.insert(
                it.key(), ranksOf(cleanOrder(it.value(), this->defaultOrder_)));
        }
    }
}

const std::array<ListPtr, FEED_COUNT> &Snapshot::lists() const
{
    return this->lists_;
}

bool Snapshot::loaded(Feed feed) const
{
    return this->lists_[size_t(feed)] != nullptr;
}

const std::vector<Source> &Snapshot::sources() const
{
    return this->sources_;
}

const QStringList &Snapshot::defaultOrder() const
{
    return this->defaultOrder_;
}

bool Snapshot::removed(QStringView provider) const
{
    // these aren't on the list
    if (this->sources_.empty() || provider == u"twitch" ||
        provider == u"7tv" || provider == u"badgehq")
    {
        return false;
    }
    const auto id =
        provider == u"homies-sup" ? QStringView(u"homies") : provider;
    return std::ranges::none_of(this->sources_, [&](const auto &source) {
        return source.id == id;
    });
}

bool Snapshot::allowed(QStringView provider, const QString &userID,
                       const Switches &switches) const
{
    if (switches.off.contains(provider.toString()) || this->removed(provider))
    {
        return false;
    }

    const auto sourceID =
        provider == u"homies-sup" ? QStringView(u"homies") : provider;
    const auto source =
        std::ranges::find_if(this->sources_, [&](const auto &it) {
            return it.id == sourceID;
        });
    if (source != this->sources_.end() && !source->enabled)
    {
        return false;
    }

    const auto &own = this->lists_[size_t(Feed::BadgeHQ)];
    if (own)
    {
        const auto hidden = own->hidden.constFind(userID);
        if (hidden != own->hidden.constEnd() && isHidden(*hidden, provider))
        {
            return false;
        }
    }
    return true;
}

std::vector<BadgePtr> Snapshot::badges(const QString &userID,
                                       const QString &login,
                                       const Switches &switches) const
{
    std::vector<BadgePtr> result;
    const auto take = [&](const List::Owners &owners, const QString &key) {
        if (key.isEmpty())
        {
            return;
        }
        const auto found = owners.find(key);
        if (found == owners.end())
        {
            return;
        }
        for (const auto &badge : found->second)
        {
            const auto duplicate =
                std::ranges::any_of(result, [&](const auto &other) {
                    return other->provider == badge->provider &&
                           other->tooltip == badge->tooltip;
                });
            if (duplicate ||
                (!switches.streamNookMember && badge->isStreamNookMember()) ||
                !this->allowed(badge->provider, userID, switches))
            {
                continue;
            }
            result.push_back(badge);
        }
    };

    const auto lowerLogin = login.toLower();
    for (const auto &list : this->lists_)
    {
        if (list)
        {
            take(list->ids, userID);
            take(list->logins, lowerLogin);
        }
    }

    std::ranges::stable_sort(result, {}, [&](const auto &badge) {
        return this->position(badge->provider, userID);
    });
    return result;
}

bool Snapshot::needsNative(const QString &provider, const QString &userID,
                           const std::vector<BadgePtr> &found,
                           const Switches &switches) const
{
    if (!this->allowed(provider, userID, switches))
    {
        return false;
    }
    if (!this->loaded(feedOf(provider)))
    {
        return true;
    }
    // BTTV only announces Pro badges live, so BadgeHQ can't know them all
    return provider == u"bttv" &&
           std::ranges::none_of(found, [&](const auto &badge) {
               return badge->provider == provider;
           });
}

int Snapshot::position(const QString &provider, const QString &userID) const
{
    const auto user = this->userRanks_.constFind(userID);
    const auto &ranks =
        user != this->userRanks_.constEnd() ? *user : this->chatRanks_;
    return ranks.value(provider, std::numeric_limits<int>::max());
}

}  // namespace chatterino::badgehq
