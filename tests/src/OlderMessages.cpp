#include "providers/twitch/OlderMessages.hpp"

#include "messages/LimitedQueue.hpp"
#include "Test.hpp"

#include <QTimeZone>

using namespace chatterino;
using namespace chatterino::oldermessages;

namespace {

QDateTime at(QDate day)
{
    return {day, QTime(0, 0), QTimeZone::utc()};
}

}  // namespace

TEST(OlderMessages, findsTheFirstDay)
{
    EXPECT_EQ(
        parseFirstDay(
            R"({"availableLogs":[{"year":"2026","month":"12","day":"28"},{"year":"2026","month":"1","day":"9"},{"year":"x"}]})"),
        QDate(2026, 1, 9));
    EXPECT_EQ(parseFirstDay("nope"), std::nullopt);
}

TEST(OlderMessages, goesBackToTheFirstDay)
{
    const QDate first(2025, 6, 1);
    EXPECT_EQ(nextStart(first, at({2026, 12, 29}), 7), at({2026, 12, 22}));
    EXPECT_EQ(nextStart(first, at({2025, 12, 29}), 365), at(first));
    EXPECT_EQ(nextStart(first, at(first), 7), std::nullopt);
    EXPECT_EQ(nextStart({}, at(first), 7), std::nullopt);
}

TEST(OlderMessages, leavesOutWhatIsShown)
{
    const auto page = parsePage(
        "@tmi-sent-ts=5000;id=a :a!a@a PRIVMSG #c :new\r\n"
        "@tmi-sent-ts=5000;room-id=1 :tmi.twitch.tv CLEARCHAT #c :b\r\n"
        "@tmi-sent-ts=4000;reply-parent-msg-id=a;id=b :b!b@b PRIVMSG #c :id=a\r\n"
        "@tmi-sent-ts=3000;room-id=1 :tmi.twitch.tv CLEARCHAT #c :b\r\n",
        {"a"}, QDateTime::fromMSecsSinceEpoch(5000, QTimeZone::utc()));
    EXPECT_EQ(page.received, 4);
    ASSERT_EQ(page.lines.size(), 2);
    EXPECT_TRUE(page.lines[0].startsWith("@historical=1;tmi-sent-ts=4000;"));
    EXPECT_EQ(page.oldest.toMSecsSinceEpoch(), 3000);
}

TEST(OlderMessages, queueLimitChangesKeepTheNewest)
{
    LimitedQueue<int> queue(3);
    for (int i = 1; i <= 4; i++)
    {
        queue.pushBack(i);
    }
    EXPECT_TRUE(queue.setLimit(5).empty());
    EXPECT_EQ(queue.pushFront({0, 1}).size(), 2);
    EXPECT_EQ(queue.getSnapshot(), (std::vector<int>{0, 1, 2, 3, 4}));
    EXPECT_EQ(queue.setLimit(3), (std::vector<int>{0, 1}));
    EXPECT_EQ(queue.getSnapshot(), (std::vector<int>{2, 3, 4}));

    queue.releaseStorage();
    queue.setLimit(4);
    for (int i = 1; i <= 5; i++)
    {
        queue.pushBack(i);
    }
    EXPECT_EQ(queue.getSnapshot(), (std::vector<int>{2, 3, 4, 5}));
}
