#include "providers/badgehq/BadgeHQBadges.hpp"

#include "Application.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Emote.hpp"
#include "messages/Image.hpp"
#include "messages/ImageSet.hpp"
#include "singletons/Paths.hpp"
#include "singletons/Settings.hpp"
#include "singletons/WindowManager.hpp"
#include "util/PostToThread.hpp"

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QJsonObject>
#include <QPointer>
#include <QSaveFile>
#include <QSize>
#include <QStringList>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <tuple>
#include <utility>

namespace chatterino {
namespace {

using badgehq::Feed;

constexpr auto SUPPORT_URL = "https://www.badgehq.xyz/support";
constexpr auto VERSIONS_URL = "https://www.badgehq.xyz/api/v1/feeds-version";
constexpr qsizetype MAX_PAYLOAD_SIZE = 32 * 1024 * 1024;
constexpr int POLL_INTERVAL = 60 * 1000;
/// How often lists are reloaded when there's no version to go by
constexpr qint64 RELOAD_INTERVAL = 10 * 60 * 1000;
/// How long an own badge change is kept over the list
constexpr qint64 WORN_INTERVAL = 10 * 60 * 1000;
constexpr int BADGE_SIZE = 18;

struct FeedInfo {
    Feed feed;
    /// Key in feeds-version
    const char *key;
    const char *url;
};

constexpr std::array<FeedInfo, badgehq::FEED_COUNT> FEEDS{{
    {Feed::BadgeHQ, "badgehq", "https://www.badgehq.xyz/api/v1/badges"},
    {Feed::Homies, "homies",
     "https://www.badgehq.xyz/api/v1/source-badges/homies"},
    {Feed::HomiesSupport, "homiesSupport",
     "https://www.badgehq.xyz/api/v1/source-badges/homies-support"},
    {Feed::Moltorino, "moltorino",
     "https://www.badgehq.xyz/api/v1/source-badges/moltorino"},
    {Feed::ThirdParty, "third",
     "https://www.badgehq.xyz/api/v1/third-party-badges?v=2"},
}};

const FeedInfo &infoOf(Feed feed)
{
    return FEEDS[static_cast<size_t>(feed)];
}

/// The first line is the list's version, the rest is the list
QString cachePath(Feed feed)
{
    return getApp()->getPaths().cacheFilePath(
        QStringLiteral("badgehq-%1.json")
            .arg(QString::fromLatin1(infoOf(feed).key)));
}

void writeCache(const QString &path, const QString &version,
                const QByteArray &payload)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly))
    {
        auto header = version.toLatin1();
        header.append('\n');
        file.write(header);
        file.write(payload);
        file.commit();
    }
}

QStringList offSources()
{
    return getSettings()->badgehqOffSources.getValue().split(
        QLatin1Char(','), Qt::SkipEmptyParts);
}

QStringList chatOrder()
{
    return getSettings()->badgehqChatOrder.getValue().split(QLatin1Char(','),
                                                            Qt::SkipEmptyParts);
}

ImageSet makeImages(const badgehq::Badge &badge)
{
    const auto &[x1, x2, x3] = badge.images;
    if (badge.provider == u"badgehq")
    {
        // always 18, 36 and 72 pixels
        const QSize base(BADGE_SIZE, BADGE_SIZE);
        return ImageSet{
            Image::fromUrl(Url{x1}, 1.0, base),
            Image::fromUrl(Url{x2}, 0.5, base * 2),
            Image::fromUrl(Url{x3}, 0.25, base * 4),
        };
    }

    // other sources serve any size, sometimes the same one three times
    const auto scaled = [](const QString &url) {
        return Image::fromAutoscaledUrl(Url{url}, BADGE_SIZE);
    };
    return ImageSet{scaled(x1), scaled(x2), scaled(x3)};
}

}  // namespace

ImagePtr BadgeHQBadges::cardImage(const QString &url)
{
    // sharp up to a 200% usercard
    return Image::fromUrlWithMaxFrameDimension(Url{url}, 96);
}

BadgeHQBadges::BadgeHQBadges()
    : snapshot_(std::make_shared<const badgehq::Snapshot>())
{
}

void BadgeHQBadges::initialize()
{
    this->updateTimer_.setSingleShot(true);
    this->updateTimer_.setInterval(100);
    QObject::connect(&this->updateTimer_, &QTimer::timeout, this, [this] {
        this->badgesUpdated.invoke();
        if (auto *app = tryGetApp())
        {
            if (auto *windows = app->getWindows())
            {
                windows->forceLayoutChannelViews();
            }
        }
    });

    this->pollTimer_.setInterval(POLL_INTERVAL);
    QObject::connect(&this->pollTimer_, &QTimer::timeout, this, [this] {
        this->poll();
    });
    this->pollTimer_.start();

    this->updateSwitches();
    getSettings()->badgehqOffSources.connect(
        [this](const QString &) {
            this->updateSwitches();
            this->queueUpdate();
        },
        this->signalHolder_, false);
    getSettings()->badgehqStreamNookMember.connect(
        [this](bool) {
            this->updateSwitches();
            this->queueUpdate();
        },
        this->signalHolder_, false);

    getSettings()->badgehqChatOrder.connect(
        [this](const QString &) {
            auto snapshot = std::make_shared<const badgehq::Snapshot>(
                this->snapshot()->lists(), chatOrder());
            {
                std::unique_lock lock(this->mutex_);
                this->snapshot_ = std::move(snapshot);
            }
            this->queueUpdate();
        },
        this->signalHolder_, false);

    this->loadCached();
    QTimer::singleShot(1000, this, [this] {
        this->poll();
    });
}

std::vector<std::shared_ptr<const Emote>> BadgeHQBadges::getBadges(
    const UserId &userID) const
{
    const auto snapshot = this->snapshot();
    const auto &list = snapshot->lists()[static_cast<size_t>(Feed::BadgeHQ)];
    if (!list)
    {
        return {};
    }
    const auto found = list->ids.find(userID.string);
    if (found == list->ids.end())
    {
        return {};
    }

    std::vector<std::shared_ptr<const Emote>> result;
    for (const auto &badge : found->second)
    {
        if (result.size() == 4)
        {
            break;
        }
        result.push_back(this->emote(badge));
    }
    return result;
}

badgehq::SnapshotPtr BadgeHQBadges::snapshot() const
{
    std::shared_lock lock(this->mutex_);
    return this->snapshot_;
}

badgehq::Switches BadgeHQBadges::switches() const
{
    std::shared_lock lock(this->mutex_);
    return this->switches_;
}

std::shared_ptr<const Emote> BadgeHQBadges::emote(
    const badgehq::BadgePtr &badge) const
{
    QString homePage;
    if (badge->provider == u"badgehq")
    {
        homePage = QString::fromLatin1(SUPPORT_URL);
    }
    else
    {
        const auto sourceID = badge->provider == u"homies-sup"
                                  ? QStringLiteral("homies")
                                  : badge->provider;
        const auto snapshot = this->snapshot();
        const auto &sources = snapshot->sources();
        const auto source =
            std::ranges::find(sources, sourceID, &badgehq::Source::id);
        if (source != sources.end())
        {
            homePage = source->site;
        }
    }

    const auto key = QStringList{
        badge->provider,  badge->id,        badge->tooltip, badge->images[0],
        badge->images[1], badge->images[2], homePage,
    }.join(QLatin1Char('\n'));

    std::unique_lock lock(this->emotesMutex_);
    auto &emote = this->emotes_[key];
    if (!emote)
    {
        const auto &name = badge->id.isEmpty() ? badge->tooltip : badge->id;
        emote = std::make_shared<const Emote>(Emote{
            .name = EmoteName{badge->provider + QLatin1Char(':') + name},
            .images = makeImages(*badge),
            .tooltip = Tooltip{badge->tooltip.toHtmlEscaped()},
            .homePage = Url{homePage},
            .id = EmoteId{badge->id.isEmpty() ? badge->images[0] : badge->id},
        });
    }
    return emote;
}

std::shared_ptr<const Emote> BadgeHQBadges::ownBadge(const QString &id) const
{
    const auto snapshot = this->snapshot();
    const auto &list = snapshot->lists()[static_cast<size_t>(Feed::BadgeHQ)];
    const auto badge = list ? list->byID.value(id) : nullptr;
    return badge ? this->emote(badge) : nullptr;
}

void BadgeHQBadges::setWorn(const QString &userID, const QStringList &ids)
{
    auto &worn = this->worn_[userID];
    worn.ids = ids;
    worn.since.start();
    this->applyOwn();
}

void BadgeHQBadges::setOrder(const QString &userID, const QStringList &order,
                             const QStringList &hidden)
{
    auto &worn = this->worn_[userID];
    worn.look = {order, hidden};
    worn.since.start();
    this->applyOwn();
}

void BadgeHQBadges::applyOwn()
{
    const auto list =
        this->snapshot()->lists()[static_cast<size_t>(Feed::BadgeHQ)];
    if (list)
    {
        this->apply(Feed::BadgeHQ, this->state(Feed::BadgeHQ).version, list);
    }
}

bool BadgeHQBadges::isSourceOn(const QString &provider)
{
    return !offSources().contains(provider);
}

void BadgeHQBadges::setSourceOn(const QString &provider, bool on)
{
    setSourcesOn({provider}, on);
}

void BadgeHQBadges::setSourcesOn(const QStringList &providers, bool on)
{
    auto off = offSources();
    for (const auto &provider : providers)
    {
        off.removeAll(provider);
        if (!on)
        {
            off.append(provider);
        }
    }
    getSettings()->badgehqOffSources = off.join(QLatin1Char(','));
}

void BadgeHQBadges::loadCached()
{
    if (this->cacheLoaded_)
    {
        return;
    }
    this->cacheLoaded_ = true;

    for (const auto &info : FEEDS)
    {
        const auto feed = info.feed;
        std::ignore = QtConcurrent::run([self = QPointer<BadgeHQBadges>(this),
                                         feed, path = cachePath(feed)] {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly) ||
                file.size() > MAX_PAYLOAD_SIZE)
            {
                return;
            }
            const auto version =
                QString::fromLatin1(file.readLine(256).trimmed());
            auto list = badgehq::parseList(feed, file.readAll());
            if (!list)
            {
                return;
            }
            postToThread([self, feed, version, list = std::move(list)] {
                // the network can be faster
                if (self && !self->snapshot()->loaded(feed))
                {
                    self->apply(feed, version, list);
                }
            });
        });
    }
}

void BadgeHQBadges::poll()
{
    if (this->worn_.removeIf([](const auto &it) {
            return it.value().since.hasExpired(WORN_INTERVAL);
        }) > 0)
    {
        // go by the list again
        this->state(Feed::BadgeHQ).version.clear();
        this->state(Feed::BadgeHQ).lastLoad.invalidate();
    }

    const auto olderThan = [this](Feed feed, qint64 ms) {
        const auto &lastLoad = this->state(feed).lastLoad;
        return !lastLoad.isValid() || lastLoad.hasExpired(ms);
    };

    if (this->versionsInFlight_)
    {
        return;
    }
    this->versionsInFlight_ = true;
    NetworkRequest(VERSIONS_URL)
        .header("Accept", "application/json")
        .timeout(15000)
        .caller(this)
        .onSuccess([this](const NetworkResult &result) {
            const auto versions = result.parseJson();
            for (const auto &info : FEEDS)
            {
                // no version: the site can't load that list right now
                const auto version =
                    versions.value(QLatin1String(info.key)).toString();
                const bool stale =
                    version.isEmpty()
                        ? !this->snapshot()->loaded(info.feed)
                        : version != this->state(info.feed).version;
                if (stale)
                {
                    this->request(info.feed, version);
                }
            }
        })
        .onError([this, olderThan](const NetworkResult &result) {
            qCWarning(chatterinoApp) << "[BadgeHQ] Version check failed:"
                                     << result.formatError();
            for (const auto &info : FEEDS)
            {
                if (olderThan(info.feed, RELOAD_INTERVAL))
                {
                    this->request(info.feed, {});
                }
            }
        })
        .finally([this] {
            this->versionsInFlight_ = false;
        })
        .execute();
}

void BadgeHQBadges::request(Feed feed, const QString &version)
{
    if (this->state(feed).inFlight)
    {
        return;
    }
    this->state(feed).inFlight = true;

    NetworkRequest(infoOf(feed).url)
        .header("Accept", "application/json")
        .maximumResponseSize(MAX_PAYLOAD_SIZE)
        .timeout(60000)
        .caller(this)
        .onSuccess([this, feed, version](const NetworkResult &result) {
            // the lists are big, so they're parsed off the GUI thread
            std::ignore = QtConcurrent::run(
                [self = QPointer<BadgeHQBadges>(this), feed, version,
                 payload = result.getData(), path = cachePath(feed)] {
                    auto list = badgehq::parseList(feed, payload);
                    if (list)
                    {
                        writeCache(path, version, payload);
                    }
                    postToThread([self, feed, version, list = std::move(list)] {
                        if (!self)
                        {
                            return;
                        }
                        self->state(feed).inFlight = false;
                        if (!list)
                        {
                            qCWarning(chatterinoApp)
                                << "[BadgeHQ] Ignoring an invalid list:"
                                << infoOf(feed).key;
                            return;
                        }
                        self->state(feed).lastLoad.start();
                        self->apply(feed, version, list);
                    });
                });
        })
        .onError([this, feed](const NetworkResult &result) {
            this->state(feed).inFlight = false;
            qCWarning(chatterinoApp)
                << "[BadgeHQ] List request failed:" << infoOf(feed).key
                << result.formatError();
        })
        .execute();
}

void BadgeHQBadges::apply(Feed feed, const QString &version,
                          const badgehq::ListPtr &list)
{
    this->state(feed).version = version;

    auto lists = this->snapshot()->lists();
    auto &current = lists[static_cast<size_t>(feed)];
    current = list;
    if (feed == Feed::BadgeHQ)
    {
        for (auto it = this->worn_.cbegin(); it != this->worn_.cend(); ++it)
        {
            if (it->ids)
            {
                current = badgehq::withWorn(current, it.key(), *it->ids);
            }
            if (it->look)
            {
                current = badgehq::withOrder(current, it.key(), it->look->first,
                                             it->look->second);
            }
        }
    }
    auto snapshot = std::make_shared<const badgehq::Snapshot>(std::move(lists),
                                                              chatOrder());
    {
        std::unique_lock lock(this->mutex_);
        this->snapshot_ = std::move(snapshot);
    }
    if (feed == Feed::ThirdParty)
    {
        this->loadLogos();
    }
    this->queueUpdate();
}

QPixmap BadgeHQBadges::logo(const QString &source) const
{
    auto it = this->logos_.find(source);
    if (it == this->logos_.end())
    {
        it = this->logos_.insert(
            source,
            QPixmap(QStringLiteral(":/badgehq/sources/%1.png").arg(source)));
    }
    return *it;
}

void BadgeHQBadges::loadLogos()
{
    const auto snapshot = this->snapshot();
    for (const auto &source : snapshot->sources())
    {
        if (source.icon.isEmpty() || !this->logo(source.id).isNull() ||
            this->requestedLogos_.contains(source.id))
        {
            continue;
        }
        this->requestedLogos_.insert(source.id);
        NetworkRequest(source.icon)
            .timeout(15000)
            .caller(this)
            .onSuccess([this, id = source.id](const NetworkResult &result) {
                auto data = result.getData();
                QBuffer buffer(&data);
                QImageReader reader(&buffer);
                if (reader.supportsOption(QImageIOHandler::ScaledSize) &&
                    reader.size().isValid())
                {
                    // sharp when it's an SVG
                    reader.setScaledSize(
                        reader.size().scaled(96, 96, Qt::KeepAspectRatio));
                }
                const auto logo = QPixmap::fromImage(reader.read());
                if (!logo.isNull())
                {
                    this->logos_[id] = logo;
                    this->queueUpdate();
                }
            })
            .onError([this, id = source.id](const NetworkResult &) {
                // again with the next list
                this->requestedLogos_.remove(id);
            })
            .execute();
    }
}

void BadgeHQBadges::updateSwitches()
{
    const auto off = offSources();
    badgehq::Switches switches{
        .off = {off.begin(), off.end()},
        .streamNookMember = getSettings()->badgehqStreamNookMember.getValue(),
    };
    {
        std::unique_lock lock(this->mutex_);
        this->switches_ = std::move(switches);
    }

    // the app's own badge settings have no checkboxes, they follow these
    auto &s = *getSettings();
    const std::pair<const char *, BoolSetting &> natives[]{
        {"badgehq", s.showBadgesBadgeHQ},
        {"chatterino", s.showBadgesChatterino},
        {"ffz", s.showBadgesFfz},
        {"ffzap", s.showBadgesFfzAp},
        {"7tv", s.showBadgesSevenTV},
        {"bttv", s.showBadgesBttv},
        {"homies-sup", s.showBadgesHomiesSupporter},
        {"homies", s.showBadgesHomiesCustom},
        {"jilchat", s.showBadgesJilChat},
        {"bluzyrino", s.showBadgesBluzyrino},
        {"wydios", s.showBadgesWydios},
        {"moltorino", s.showBadgesMoltorino},
    };
    for (const auto &[provider, setting] : natives)
    {
        const bool on = !off.contains(QLatin1String(provider));
        if (setting.getValue() != on)
        {
            setting.setValue(on);
        }
    }
}

void BadgeHQBadges::queueUpdate()
{
    // lists tend to arrive together, one relayout is enough
    if (!this->updateTimer_.isActive())
    {
        this->updateTimer_.start();
    }
}

BadgeHQBadges::FeedState &BadgeHQBadges::state(Feed feed)
{
    return this->feeds_[static_cast<size_t>(feed)];
}

}  // namespace chatterino
