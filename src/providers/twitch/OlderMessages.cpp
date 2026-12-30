#include "providers/twitch/OlderMessages.hpp"

#include "Application.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Message.hpp"
#include "messages/MessageBuilder.hpp"
#include "providers/recentmessages/Impl.hpp"
#include "providers/twitch/TwitchChannel.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QTimeZone>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {

const auto &LOG = chatterinoRecentMessages;

constexpr auto ORIGIN = "https://logs.zonian.dev";
constexpr qsizetype PAGE_SIZE = 200;
constexpr int REQUESTS_PER_LOAD = 5;
constexpr int RETRY_SECONDS = 3;
constexpr int MAX_DAYS = 365;

QString tagValue(QStringView line, QStringView name)
{
    if (!line.startsWith(u'@'))
    {
        return {};
    }
    const auto tags = line.sliced(1, std::max<qsizetype>(line.indexOf(u' '), 1) - 1);
    for (const auto tag : tags.tokenize(u';'))
    {
        if (tag.size() > name.size() && tag.startsWith(name) &&
            tag[name.size()] == u'=')
        {
            return tag.sliced(name.size() + 1).toString();
        }
    }
    return {};
}

QDate dayOf(const chatterino::MessagePtr &message)
{
    if (message->flags.has(chatterino::MessageFlag::System) ||
        !message->serverReceivedTime.isValid())
    {
        return {};
    }
    return message->serverReceivedTime.toLocalTime().date();
}

QString dayText(QDate day)
{
    return QLocale().toString(day, QLocale::LongFormat);
}

/// ISODate can end in +00:00, which the service doesn't take
QString timeText(const QDateTime &time)
{
    return time.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
}

chatterino::MessagePtr daySeparator(QDate day)
{
    return chatterino::makeSystemMessage(dayText(day), QTime(0, 0));
}

}  // namespace

namespace chatterino {

namespace oldermessages {

std::optional<QDate> parseFirstDay(const QByteArray &payload)
{
    std::optional<QDate> first;
    const auto logs = QJsonDocument::fromJson(payload)
                          .object()
                          .value(QStringLiteral("availableLogs"))
                          .toArray();
    for (const auto &value : logs)
    {
        const auto log = value.toObject();
        const auto part = [&](const QString &name) {
            return log.value(name).toVariant().toInt();
        };
        const QDate day(part(QStringLiteral("year")),
                        part(QStringLiteral("month")),
                        part(QStringLiteral("day")));
        if (day.isValid() && (!first || day < *first))
        {
            first = day;
        }
    }
    return first;
}

std::optional<QDateTime> nextStart(const std::optional<QDate> &firstDay,
                                   const QDateTime &cursor, int days)
{
    if (!firstDay)
    {
        return std::nullopt;
    }
    const QDateTime first(*firstDay, QTime(0, 0), QTimeZone::utc());
    if (cursor <= first)
    {
        return std::nullopt;
    }
    return std::max(first, cursor.addDays(-days));
}

Page parsePage(const QByteArray &payload, const QSet<QString> &shown,
               const QDateTime &before)
{
    Page page;
    const auto text = QString::fromUtf8(payload);
    for (auto line : QStringView(text).tokenize(u'\n', Qt::SkipEmptyParts))
    {
        if (line.endsWith(u'\r'))
        {
            line.chop(1);
        }
        if (!line.startsWith(u'@'))
        {
            continue;
        }
        page.received++;

        bool ok = false;
        const auto sent = tagValue(line, u"tmi-sent-ts").toLongLong(&ok);
        if (ok)
        {
            const auto time =
                QDateTime::fromMSecsSinceEpoch(sent, QTimeZone::utc());
            if (!page.oldest.isValid() || time < page.oldest)
            {
                page.oldest = time;
            }
        }
        const auto id = tagValue(line, u"id");
        // timeouts have no ID
        const bool known =
            id.isEmpty() ? ok && sent >= before.toMSecsSinceEpoch()
                         : shown.contains(id);
        if (!known)
        {
            page.lines.append(QStringLiteral("@historical=1;") +
                              line.sliced(1));
        }
    }
    return page;
}

}  // namespace oldermessages

OlderMessages::OlderMessages(TwitchChannel &channel)
    : channel_(channel)
{
}

bool OlderMessages::load(bool showEnd)
{
    if (this->loading_ || this->channel_.roomId().isEmpty() ||
        this->channel_.isLoadingRecentMessages() ||
        (this->retryAt_.isValid() &&
         QDateTime::currentDateTimeUtc() < this->retryAt_))
    {
        return false;
    }

    MessagePtr oldest;
    this->shown_.clear();
    for (const auto &message : this->channel_.getMessageSnapshot())
    {
        if (message->id.isEmpty() || !dayOf(message).isValid())
        {
            continue;
        }
        if (!oldest)
        {
            oldest = message;
        }
        this->shown_.insert(message->id);
    }

    const auto anchor = oldest ? oldest->id : QString();
    if (!this->cursor_.isValid() || anchor != this->anchor_)
    {
        this->anchor_ = anchor;
        this->cursor_ = oldest ? oldest->serverReceivedTime.toUTC()
                               : QDateTime::currentDateTimeUtc();
        this->exhausted_ = false;
        this->endShown_ = false;
    }

    this->showEnd_ = showEnd;
    if (this->exhausted_)
    {
        this->addEnd();
        return false;
    }

    this->loading_ = true;
    this->lines_.clear();
    this->requestsLeft_ = REQUESTS_PER_LOAD;
    if (this->firstDayLoaded_)
    {
        this->loadPage();
    }
    else
    {
        this->loadFirstDay();
    }
    return true;
}

void OlderMessages::request(const QString &path, Reply onSuccess,
                            Reply onMissing)
{
    auto weak = this->channel_.weakFromThis();
    NetworkRequest(QUrl(ORIGIN + path))
        .timeout(20000)
        .maximumResponseSize(8 * 1024 * 1024)
        .onSuccess([this, weak, onSuccess](const NetworkResult &result) {
            if (const auto channel = weak.lock(); channel && !isAppAboutToQuit())
            {
                onSuccess(*this, result.getData());
            }
        })
        .onError([this, weak, onMissing](const NetworkResult &result) {
            const auto channel = weak.lock();
            if (!channel || isAppAboutToQuit())
            {
                return;
            }
            // 403 is for channels that asked not to be saved
            if (result.status() == 404 || result.status() == 403)
            {
                onMissing(*this, {});
                return;
            }
            if (result.status() == 400 && this->days_ > 1 &&
                this->firstDayLoaded_)
            {
                // too much at once
                this->days_ = 1;
                this->loadPage();
                return;
            }
            qCWarning(LOG) << "Failed to load older messages for"
                           << channel->getName() << result.formatError();
            this->retryAt_ =
                QDateTime::currentDateTimeUtc().addSecs(RETRY_SECONDS);
            this->finishLoading();
        })
        .execute();
}

void OlderMessages::loadFirstDay()
{
    const auto name =
        QString::fromUtf8(QUrl::toPercentEncoding(this->channel_.getName()));
    this->request(
        QStringLiteral("/list?channel=") + name,
        [](OlderMessages &self, const QByteArray &data) {
            self.firstDay_ = oldermessages::parseFirstDay(data);
            self.firstDayLoaded_ = true;
            self.loadPage();
        },
        [](OlderMessages &self, const QByteArray &) {
            self.exhausted_ = true;
            self.finishLoading();
        });
}

void OlderMessages::loadPage()
{
    const auto start =
        oldermessages::nextStart(this->firstDay_, this->cursor_, this->days_);
    if (!start)
    {
        this->exhausted_ = true;
        this->finishLoading();
        return;
    }
    if (this->requestsLeft_-- <= 0)
    {
        this->finishLoading();
        return;
    }

    const auto from = *start;
    const auto to = this->cursor_;
    const auto wanted = PAGE_SIZE - this->lines_.size();

    this->request(
        QStringLiteral(
            "/channel/%1?raw=1&reverse=1&limit=%2&from=%3&to=%4")
            .arg(QString::fromUtf8(
                     QUrl::toPercentEncoding(this->channel_.getName())),
                 QString::number(wanted), timeText(from),
                 timeText(to)),
        [wanted, from, to](OlderMessages &self, const QByteArray &data) {
            const auto page = oldermessages::parsePage(data, self.shown_, to);
            self.lines_.append(page.lines);
            if (page.received < wanted || !page.oldest.isValid() ||
                page.oldest >= to)
            {
                self.cursor_ = from;
                self.days_ = std::min(self.days_ * 7, MAX_DAYS);
            }
            else
            {
                self.cursor_ = page.oldest;
            }

            if (self.lines_.size() < PAGE_SIZE / 2)
            {
                self.loadPage();
                return;
            }
            self.finishLoading();
        },
        [from](OlderMessages &self, const QByteArray &) {
            self.cursor_ = from;
            self.loadPage();
        });
}

void OlderMessages::finishLoading()
{
    if (this->lines_.isEmpty())
    {
        this->loading_ = false;
        if (this->exhausted_)
        {
            this->addEnd();
        }
        return;
    }

    QJsonArray lines;
    for (auto it = this->lines_.crbegin(); it != this->lines_.crend(); ++it)
    {
        lines.append(*it);
    }
    this->lines_.clear();

    // the channel is still there if this gets called
    recentmessages::detail::buildRecentMessagesBatched(
        std::move(lines), this->channel_.weakFromThis(),
        [this](std::vector<MessagePtr> built) {
            this->add(std::move(built));
            this->loading_ = false;
            if (this->exhausted_)
            {
                this->addEnd();
            }
        });
}

void OlderMessages::add(std::vector<MessagePtr> built)
{
    std::vector<MessagePtr> messages;
    messages.reserve(built.size() + 4);
    QDate previous;
    for (auto &message : built)
    {
        const auto day = dayOf(message);
        if (day.isValid())
        {
            if (previous.isValid() && day != previous)
            {
                messages.push_back(daySeparator(day));
            }
            previous = day;
        }
        messages.push_back(std::move(message));
    }

    const auto shown = this->channel_.getMessageSnapshot();
    const auto firstShown = std::ranges::find_if(shown, [](const auto &it) {
        return dayOf(it).isValid();
    });
    if (firstShown != shown.end() && previous.isValid())
    {
        const auto day = dayOf(*firstShown);
        const bool separated =
            std::any_of(shown.begin(), firstShown, [&](const auto &it) {
                return it->messageText == dayText(day);
            });
        if (day != previous && !separated)
        {
            messages.push_back(daySeparator(day));
        }
    }

    for (const auto &message : messages)
    {
        if (!message->id.isEmpty() && dayOf(message).isValid())
        {
            this->anchor_ = message->id;
            break;
        }
    }
    this->channel_.addHistoryAtStart(messages);
    Channel::addToMentions(messages);
}

void OlderMessages::addEnd()
{
    if (!this->showEnd_ || this->endShown_)
    {
        return;
    }
    this->endShown_ = true;
    this->channel_.addHistoryAtStart({makeSystemMessage(
        !this->firstDay_
            ? QStringLiteral("No older chat is saved for this channel.")
            : QStringLiteral("This is the oldest saved chat."),
        QTime(0, 0))});
}

}  // namespace chatterino
