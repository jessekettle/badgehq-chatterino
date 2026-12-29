#include "providers/twitch/ChatColors.hpp"

#include "providers/IvrApi.hpp"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTimer>

#include <utility>
#include <vector>

namespace {

using Callbacks = std::vector<std::function<void()>>;

constexpr qsizetype MAX_PER_REQUEST = 50;

struct State {
    QHash<QString, QColor> colors;
    QHash<QString, Callbacks> waiting;
    QStringList queue;
};

State &state()
{
    static State state;
    return state;
}

void sendQueue()
{
    auto &queue = state().queue;
    while (!queue.isEmpty())
    {
        const auto logins = queue.mid(0, MAX_PER_REQUEST);
        queue.remove(0, logins.size());
        chatterino::getIvr()->getChatColors(
            logins,
            [logins](const QByteArray &payload) {
                const auto colors = chatterino::chatcolors::parse(payload);
                for (const auto &login : logins)
                {
                    state().colors.insert(login, colors.value(login));
                    for (const auto &done : state().waiting.take(login))
                    {
                        done();
                    }
                }
            },
            [logins] {
                // asked for again the next time a tab needs it
                for (const auto &login : logins)
                {
                    state().waiting.remove(login);
                }
            });
    }
}

}  // namespace

namespace chatterino::chatcolors {

void load(const QString &login, std::function<void()> done)
{
    if (login.isEmpty() || state().colors.contains(login))
    {
        return;
    }

    const bool asked = state().waiting.contains(login);
    state().waiting[login].push_back(std::move(done));
    if (asked)
    {
        return;
    }

    if (state().queue.isEmpty())
    {
        QTimer::singleShot(250, qApp, sendQueue);
    }
    state().queue.append(login);
}

QColor get(const QString &login)
{
    return state().colors.value(login);
}

QHash<QString, QColor> parse(const QByteArray &payload)
{
    QHash<QString, QColor> colors;
    for (const auto &value : QJsonDocument::fromJson(payload).array())
    {
        const auto user = value.toObject();
        const auto name = user["login"].toString();
        const QColor color(user["chatColor"].toString());
        if (!name.isEmpty() && color.isValid())
        {
            colors.insert(name, color);
        }
    }
    return colors;
}

}  // namespace chatterino::chatcolors
