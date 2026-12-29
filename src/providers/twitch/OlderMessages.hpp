#pragma once

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace chatterino {

class TwitchChannel;
struct Message;
using MessagePtr = std::shared_ptr<const Message>;

namespace oldermessages {

/// The first day with saved chat
std::optional<QDate> parseFirstDay(const QByteArray &payload);

/// Where a request for the `days` before `cursor` starts. Nothing if all of it
/// was loaded.
std::optional<QDateTime> nextStart(const std::optional<QDate> &firstDay,
                                   const QDateTime &cursor, int days);

struct Page {
    /// Newest first, marked as history
    QStringList lines;
    /// Lines the service sent, with the ones that were left out
    qsizetype received = 0;
    /// Time of the oldest line
    QDateTime oldest;
};

/// Leaves out messages that are in `shown` or not older than `before`
Page parsePage(const QByteArray &payload, const QSet<QString> &shown,
               const QDateTime &before);

}  // namespace oldermessages

/// Loads chat from before the oldest message in a channel, from the public
/// logs on logs.zonian.dev
class OlderMessages
{
public:
    explicit OlderMessages(TwitchChannel &channel);

    /// Returns whether it started loading. `showEnd` adds a line at the top
    /// once there's nothing older.
    bool load(bool showEnd);

private:
    using Reply = std::function<void(OlderMessages &, const QByteArray &)>;

    void request(const QString &path, Reply onSuccess, Reply onMissing);
    void loadFirstDay();
    void loadPage();
    void finishLoading();
    void add(std::vector<MessagePtr> built);
    void addEnd();

    TwitchChannel &channel_;

    std::optional<QDate> firstDay_;
    bool firstDayLoaded_ = false;
    bool loading_ = false;
    bool exhausted_ = false;
    bool showEnd_ = false;
    bool endShown_ = false;
    QDateTime retryAt_;

    /// The oldest message when the last page was added. The place in the logs
    /// is only right while it still is.
    QString anchor_;
    QDateTime cursor_;
    /// How much a request asks for. Busy channels can't have much at once,
    /// quiet ones would need a lot of requests.
    int days_ = 7;

    /// What's collected for the next page, newest first
    QStringList lines_;
    QSet<QString> shown_;
    int requestsLeft_ = 0;
};

}  // namespace chatterino
