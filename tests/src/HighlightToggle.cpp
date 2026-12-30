#include "controllers/highlights/HighlightBadge.hpp"
#include "controllers/highlights/HighlightModel.hpp"
#include "controllers/highlights/HighlightPhrase.hpp"
#include "common/Args.hpp"
#include "common/Modes.hpp"
#include "providers/twitch/TwitchBadge.hpp"
#include "singletons/Settings.hpp"
#include "Test.hpp"

#include <QTemporaryDir>
#include <rapidjson/document.h>

using namespace chatterino;

namespace {

HighlightPhrase makePhrase()
{
    return {"badge", true,        true,        true,
            false,   false,       "file:///ping.wav",
            QColor(1, 2, 3), QColor(4, 5, 6)};
}

template <typename T>
T saveAndLoad(const T &value)
{
    rapidjson::Document doc;
    const auto saved =
        pajlada::Serialize<T>::get(value, doc.GetAllocator());
    bool error = false;
    return pajlada::Deserialize<T>::get(saved, &error);
}

}  // namespace

TEST(HighlightToggle, offPhraseNeverMatches)
{
    auto phrase = makePhrase();
    EXPECT_TRUE(phrase.isMatch("a badge"));
    phrase.setEnabled(false);
    EXPECT_FALSE(phrase.isMatch("a badge"));
    EXPECT_FALSE(saveAndLoad(phrase).isEnabled());
    phrase.setEnabled(true);
    EXPECT_TRUE(saveAndLoad(phrase).isMatch("a badge"));
}

TEST(HighlightToggle, offBadgeNeverMatches)
{
    HighlightBadge badge("vip", "VIP", false, false, false, "",
                         QColor(1, 2, 3));
    const TwitchBadge vip("vip", "1");
    EXPECT_TRUE(badge.isMatch(vip));
    badge.setEnabled(false);
    EXPECT_FALSE(badge.isMatch(vip));
    EXPECT_FALSE(saveAndLoad(badge).isEnabled());
}

TEST(HighlightToggle, savedBeforeStaysOn)
{
    rapidjson::Document doc;
    doc.Parse(R"({"pattern":"badge"})");
    EXPECT_TRUE(
        pajlada::Deserialize<HighlightPhrase>::get(doc, nullptr).isEnabled());
}

TEST(HighlightToggle, duplicateHasItsOwnColors)
{
    auto phrase = makePhrase();
    phrase.setEnabled(false);
    const auto copy = phrase.duplicate();
    EXPECT_EQ(copy.getPattern(), "badge");
    EXPECT_EQ(copy.getSoundUrl(), phrase.getSoundUrl());
    EXPECT_FALSE(copy.isEnabled());

    *phrase.getColor() = QColor(9, 9, 9);
    *phrase.getMatchColor() = QColor(9, 9, 9);
    EXPECT_EQ(*copy.getColor(), QColor(1, 2, 3));
    EXPECT_EQ(*copy.getMatchColor(), QColor(4, 5, 6));
}

TEST(HighlightUserList, findsNamesInAnyList)
{
    const QStringList names{"nightbot", "Iolspers", "8buh"};
    EXPECT_EQ(
        HighlightPhrase::parseUsers(
            R"(!({"nightbot", "Iolspers", "8buh", "NightBot"} contains author.name))"),
        names);
    EXPECT_EQ(HighlightPhrase::parseUsers("@nightbot, Iolspers\n\n 8buh ;"),
              names);
    EXPECT_TRUE(HighlightPhrase::parseUsers(" \n ").isEmpty());
}

TEST(HighlightUserList, matchesWholeNames)
{
    HighlightPhrase list("Bots", false, false, false, false, false, "",
                         QColor(1, 2, 3));
    list.setUsers({"nightbot", "Iolspers"});
    for (const auto &phrase : {list, saveAndLoad(list), list.duplicate()})
    {
        EXPECT_TRUE(phrase.isMatch("NightBot"));
        EXPECT_TRUE(phrase.isMatch("iolspers"));
        EXPECT_FALSE(phrase.isMatch("nightbot2"));
        EXPECT_FALSE(phrase.isMatch("bots"));
    }
    list.setEnabled(false);
    EXPECT_FALSE(list.isMatch("nightbot"));
}

TEST(HighlightToggle, cancelPutsTheListBack)
{
    QTemporaryDir dir;
    Settings settings(Modes{}, Args{}, dir.path(), {.isTest = true});
    auto &items = settings.highlightedMessages;
    items.append(makePhrase());
    items.delayedItemsChanged.invoke();
    settings.saveSnapshot();

    auto changed = makePhrase();
    changed.setEnabled(false);
    items.removeAt(0);
    items.append(changed);
    items.append(changed);
    items.delayedItemsChanged.invoke();
    settings.restoreSnapshot();

    ASSERT_EQ(items.raw().size(), 1);
    EXPECT_TRUE(items.raw()[0].isEnabled());
}
