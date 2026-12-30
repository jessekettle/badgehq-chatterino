#include "providers/badgehq/BadgeHQData.hpp"

#include "Test.hpp"

#include <QByteArray>
#include <QStringList>

#include <array>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

using namespace chatterino::badgehq;

namespace {

const QByteArray OWN_LIST = R"json({
    "badges": [
        {"id": "developer", "tooltip": "BadgeHQ Developer", "images": {
            "1x": "https://old.example/badges/v1/developer-1x.webp?v=5",
            "2x": "https://old.example/badges/v1/developer-2x.webp?v=5",
            "3x": "https://old.example/badges/v1/developer-3x.webp?v=5"}},
        {"id": "founder", "tooltip": "BadgeHQ Founder", "images": {
            "1x": "https://www.badgehq.xyz/badges/v1/founder-1x.png"}}
    ],
    "users": {
        "1": {"badges": ["developer", "founder"]},
        "2": {"badges": ["founder", "missing"]}
    },
    "orders": {"2": ["badgehq", "nope", "twitch", "badgehq", "ffz"]},
    "hidden": {
        "3": ["homies"],
        "4": ["homies-custom"],
        "5": ["homies-sup", "bttv"]
    }
})json";

const QByteArray THIRD_LIST = R"json({
    "sources": [
        {"id": "wydios", "name": "Wydios", "site": "https://wydios.de/",
         "order": 3, "enabled": true},
        {"id": "ffz", "name": "FrankerFaceZ", "site": "javascript:alert(1)",
         "order": 0, "enabled": true},
        {"id": "chatty", "name": "Chatty", "order": 1, "enabled": true},
        {"id": "limerino", "name": "Limerino", "order": 2, "enabled": false},
        {"id": "bttv", "name": "BetterTTV", "order": 4},
        {"id": "homies", "name": "Chatterino Homies", "order": 5},
        {"id": "moltorino", "name": "Moltorino", "order": 6},
        {"id": "streamnook", "name": "StreamNook", "order": 7}
    ],
    "badges": [
        {"s": "ffz", "t": "FFZ Supporter", "i1": "https://a.example/1",
         "i2": "https://a.example/2", "i3": "https://a.example/4",
         "c": "#755000", "users": ["1", "2"]},
        {"s": "ffz", "t": "FFZ Supporter", "i1": "https://a.example/copy",
         "users": ["1"]},
        {"s": "wydios", "t": "Owner", "i1": "https://b.example/18.gif",
         "users": ["1", 2], "frames": {"2": "https://b.example/frame.webp",
                                       "1": "javascript:alert(1)"}},
        {"s": "limerino", "t": "Off", "i1": "https://c.example/1",
         "users": ["1"]},
        {"s": "unknown", "t": "Unknown", "i1": "https://c.example/1",
         "users": ["1"]},
        {"s": "streamnook", "t": "StreamNook Member",
         "i1": "https://d.example/streamnook-logo.png", "users": ["1"]},
        {"s": "chatty", "t": "Chatty Dev", "i1": "https://e.example/1",
         "users": [], "logins": ["SomeOne"]}
    ]
})json";

const QByteArray HOMIES_LIST = R"json({"badges": [
    {"userId": "3", "username": "x", "tooltip": "Custom",
     "image1": "https://h.example/18.webp"},
    {"userId": "4", "username": "y", "tooltip": "Custom",
     "image1": "https://h.example/18.webp"},
    {"userId": "5", "username": "z", "tooltip": "Custom",
     "image1": "https://h.example/18.webp"}
]})json";

const QByteArray SUPPORT_LIST = R"json({"badges": [
    {"tooltip": "Homies Supporter", "image1": "https://h.example/s.png",
     "users": ["3", "4", "5"]}
]})json";

Snapshot makeSnapshot(const std::vector<std::pair<Feed, QByteArray>> &feeds)
{
    std::array<ListPtr, FEED_COUNT> lists;
    for (const auto &[feed, payload] : feeds)
    {
        auto list = parseList(feed, payload);
        EXPECT_NE(list, nullptr);
        lists[static_cast<size_t>(feed)] = list;
    }
    return Snapshot(std::move(lists));
}

QStringList providers(const std::vector<BadgePtr> &badges)
{
    QStringList result;
    for (const auto &badge : badges)
    {
        result.append(badge->provider);
    }
    return result;
}

}  // namespace

TEST(BadgeHQData, cleanOrder)
{
    const QStringList defaults{"a", "b", "c", "d"};

    EXPECT_EQ(cleanOrder({}, defaults), defaults);
    EXPECT_EQ(cleanOrder({"d", "c", "b", "a"}, defaults),
              QStringList({"d", "c", "b", "a"}));
    // missing ones go after the one they follow by default
    EXPECT_EQ(cleanOrder({"d", "b", "a"}, defaults),
              QStringList({"d", "b", "c", "a"}));
    // the first one has nothing to follow
    EXPECT_EQ(cleanOrder({"c", "b"}, defaults),
              QStringList({"a", "c", "d", "b"}));
    // unknown and repeated ones are dropped
    EXPECT_EQ(cleanOrder({"d", "x", "d", "a", "b", "c"}, defaults),
              QStringList({"d", "a", "b", "c"}));
}

TEST(BadgeHQData, withNewSources)
{
    const auto source = [](const char *id, int order) {
        return Source{.id = id, .name = id, .site = {}, .order = order};
    };

    EXPECT_EQ(withNewSources({"twitch", "ffz", "bttv", "7tv", "badgehq"},
                             {source("new2", 2), source("ffz", 0),
                              source("new1", 1), source("bttv", 3)}),
              QStringList({"twitch", "ffz", "new1", "new2", "bttv", "7tv",
                           "badgehq"}));
    // nothing in front of it: before 7TV
    EXPECT_EQ(withNewSources({"twitch", "ffz", "7tv", "badgehq"},
                             {source("new", 0)}),
              QStringList({"twitch", "ffz", "new", "7tv", "badgehq"}));
}

TEST(BadgeHQData, chosenTwitchBadge)
{
    using Sets = std::vector<QString>;

    EXPECT_EQ(chosenTwitchBadge(Sets{}), std::nullopt);
    EXPECT_EQ(chosenTwitchBadge(Sets{"broadcaster", "subscriber"}),
              std::nullopt);
    EXPECT_EQ(chosenTwitchBadge(Sets{"moderator", "subscriber", "premium"}),
              std::optional<size_t>(2));
    // only the last global badge was chosen
    EXPECT_EQ(chosenTwitchBadge(Sets{"some-event", "glhf-pledge", "bits"}),
              std::optional<size_t>(1));
    EXPECT_EQ(chosenTwitchBadge(Sets{"pinata-2026", ""}), std::nullopt);
}

TEST(BadgeHQData, isHidden)
{
    EXPECT_TRUE(isHidden({"ffz"}, u"ffz"));
    EXPECT_FALSE(isHidden({"ffz"}, u"ffzap"));

    EXPECT_TRUE(isHidden({"homies"}, u"homies"));
    EXPECT_TRUE(isHidden({"homies"}, u"homies-sup"));
    EXPECT_TRUE(isHidden({"homies-custom"}, u"homies"));
    EXPECT_FALSE(isHidden({"homies-custom"}, u"homies-sup"));
    EXPECT_FALSE(isHidden({"homies-sup"}, u"homies"));
    EXPECT_TRUE(isHidden({"homies-sup"}, u"homies-sup"));
}

TEST(BadgeHQData, invalidLists)
{
    const QByteArray error = R"json({"error": "unavailable"})json";
    const QByteArray noUsers = R"json({"badges": []})json";

    EXPECT_EQ(parseList(Feed::BadgeHQ, ""), nullptr);
    EXPECT_EQ(parseList(Feed::BadgeHQ, "[]"), nullptr);
    EXPECT_EQ(parseList(Feed::BadgeHQ, error), nullptr);
    EXPECT_EQ(parseList(Feed::BadgeHQ, noUsers), nullptr);
    EXPECT_EQ(parseList(Feed::Moltorino, noUsers), nullptr);
    EXPECT_NE(parseList(Feed::Homies, noUsers), nullptr);
}

TEST(BadgeHQData, ownBadges)
{
    const auto snapshot = makeSnapshot({{Feed::BadgeHQ, OWN_LIST}});

    const auto badges = snapshot.badges("1", "", {});
    ASSERT_EQ(badges.size(), 2U);
    EXPECT_EQ(badges[0]->id, "developer");
    EXPECT_EQ(badges[0]->images[1],
              "https://www.badgehq.xyz/badges/v1/developer-2x.webp?v=5");
    // missing sizes use the one before
    EXPECT_EQ(badges[1]->id, "founder");
    EXPECT_EQ(badges[1]->images[2],
              "https://www.badgehq.xyz/badges/v1/founder-1x.png");

    EXPECT_EQ(snapshot.badges("2", "", {}).size(), 1U);
    EXPECT_TRUE(snapshot.badges("99", "", {}).empty());
    EXPECT_TRUE(snapshot.badges("", "", {}).empty());
}

TEST(BadgeHQData, accountBadges)
{
    EXPECT_FALSE(parseOwnBadges("[]"));
    EXPECT_FALSE(parseOwnBadges(R"json({"error": "invalid_id"})json"));

    const auto own = parseOwnBadges(R"json({
        "id": "1",
        "badge": {"selected": "supporter", "owned": [
            {"id": "supporter", "title": "Supporter",
             "image": "https://www.badgehq.xyz/badges/supporter.png"},
            {"id": "founder", "title": "Founder"},
            {"id": "partner", "title": "Partner"}]},
        "staff": {"selected": null, "owned": [
            {"id": "developer", "title": "Developer"}]},
        "animated": {"supporter": true, "founder": false}
    })json");
    ASSERT_TRUE(own);
    EXPECT_EQ(own->badges.size(), 3);
    EXPECT_EQ(own->badge, "supporter");
    EXPECT_EQ(own->staff, "");
    ASSERT_NE(own->find("developer"), nullptr);
    EXPECT_EQ(own->find("developer")->title, "Developer");
    EXPECT_EQ(own->find("nope"), nullptr);

    EXPECT_EQ(wornBadges(*own, "supporter", ""),
              QStringList{"supporter_animated"});
    EXPECT_EQ(wornBadges(*own, "supporter", "developer"),
              (QStringList{"developer", "supporter"}));
    EXPECT_EQ(wornBadges(*own, "founder", ""), QStringList{"founder"});
    EXPECT_EQ(wornBadges(*own, "partner", "developer"),
              QStringList{"partner"});
    EXPECT_EQ(wornBadges(*own, "", ""), QStringList{});

    // someone without a staff badge
    const auto plain = parseOwnBadges(
        R"json({"badge": {"selected": null, "owned": []}, "staff": null})json");
    ASSERT_TRUE(plain);
    EXPECT_TRUE(plain->staffBadges.empty());
    EXPECT_FALSE(nextChange(*plain, "", ""));
}

TEST(BadgeHQData, badgeChanges)
{
    OwnBadges own;
    own.badge = "partner";

    EXPECT_FALSE(nextChange(own, "partner", ""));
    EXPECT_FALSE(nextChange(own, "partner", "developer"));

    // leaving Partner comes before the staff badge
    EXPECT_EQ(nextChange(own, "founder", "developer"),
              (QJsonObject{{"badge", "founder"}}));
    own.badge = "founder";
    EXPECT_EQ(nextChange(own, "founder", "developer"),
              (QJsonObject{{"staff", "developer"}}));
    own.staff = "developer";
    EXPECT_FALSE(nextChange(own, "founder", "developer"));
    EXPECT_EQ(nextChange(own, "", "developer"),
              (QJsonObject{{"badge", QJsonValue::Null}}));
    EXPECT_EQ(nextChange(own, "founder", ""),
              (QJsonObject{{"staff", QJsonValue::Null}}));
}

TEST(BadgeHQData, wornChange)
{
    const auto list = parseList(Feed::BadgeHQ, OWN_LIST);
    ASSERT_NE(list, nullptr);

    const auto changed = withWorn(list, "1", {"founder", "missing"});
    ASSERT_EQ(changed->ids.at("1").size(), 1);
    EXPECT_EQ(changed->ids.at("1")[0]->id, "founder");
    EXPECT_EQ(changed->ids.at("2").size(), 1);
    EXPECT_FALSE(withWorn(list, "1", {})->ids.contains("1"));
    // the list itself stays as it was
    EXPECT_EQ(list->ids.at("1").size(), 2);
}

TEST(BadgeHQData, ownOrder)
{
    const auto own = parseOwnBadges(
        R"json({"badge": {"selected": null, "owned": []}, "order": ["7tv", "ffz"],
                "hidden": ["bttv"]})json");
    ASSERT_TRUE(own);
    EXPECT_EQ(own->order, (QStringList{"7tv", "ffz"}));
    EXPECT_EQ(own->hidden, QStringList{"bttv"});

    const auto list = parseList(Feed::BadgeHQ, OWN_LIST);
    ASSERT_TRUE(list);
    const auto changed = withOrder(list, "77", own->order, own->hidden);
    EXPECT_EQ(changed->orders.value("77"), own->order);
    EXPECT_EQ(changed->hidden.value("77"), own->hidden);
    EXPECT_FALSE(list->orders.contains("77"));
    const auto normal = withOrder(changed, "77", {}, {});
    EXPECT_FALSE(normal->orders.contains("77"));
    EXPECT_FALSE(normal->hidden.contains("77"));
}

TEST(BadgeHQData, hiddenOnesKeepTheirPlace)
{
    const QStringList order{"twitch", "ffz", "bttv", "chatterino", "homies",
                            "7tv"};
    EXPECT_EQ(putBack(order, {"7tv", "twitch", "bttv", "chatterino"}),
              (QStringList{"7tv", "ffz", "twitch", "bttv", "homies",
                           "chatterino"}));
    EXPECT_EQ(putBack(order, {}), order);
    EXPECT_EQ(putBack(order, order), order);
}

TEST(BadgeHQData, thirdPartyBadges)
{
    const auto snapshot = makeSnapshot({
        {Feed::BadgeHQ, OWN_LIST},
        {Feed::ThirdParty, THIRD_LIST},
    });

    // the second FFZ badge has the same name, Limerino is off on the site
    const auto badges = snapshot.badges("1", "", {});
    EXPECT_EQ(providers(badges),
              QStringList({"ffz", "wydios", "streamnook", "badgehq",
                           "badgehq"}));
    EXPECT_EQ(badges[0]->color, "#755000");

    // a frame is only on the person wearing it
    EXPECT_EQ(badges[1]->frame, "");
    const auto framed = snapshot.badges("2", "", {});
    const auto wydios = std::ranges::find(framed, "wydios",
                                          [](const auto &badge) {
                                              return badge->provider;
                                          });
    ASSERT_NE(wydios, framed.end());
    EXPECT_EQ((*wydios)->frame, "https://b.example/frame.webp");
    EXPECT_EQ((*wydios)->images, badges[1]->images);

    // by login
    EXPECT_EQ(providers(snapshot.badges("50", "SOMEONE", {})),
              QStringList({"chatty"}));

    // only web links are kept
    ASSERT_EQ(snapshot.sources().size(), 8U);
    EXPECT_EQ(snapshot.sources()[0].id, "ffz");
    EXPECT_EQ(snapshot.sources()[0].site, "");
    EXPECT_EQ(snapshot.sources()[3].site, "https://wydios.de/");
}

TEST(BadgeHQData, sourceTakenOff)
{
    // off in the admin page, or gone from the site
    for (const QByteArray sources :
         {R"([{"id": "homies", "name": "Homies", "enabled": false},
              {"id": "ffz", "name": "FFZ"}])",
          R"([{"id": "ffz", "name": "FFZ"}])"})
    {
        const Snapshot snapshot({
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            parseList(Feed::ThirdParty,
                      R"({"badges": [], "sources": )" + sources + "}"),
        });
        EXPECT_FALSE(snapshot.allowed(u"homies", "1", {}));
        EXPECT_FALSE(snapshot.allowed(u"homies-sup", "1", {}));
        EXPECT_FALSE(snapshot.needsNative("homies", "1", {}, {}));
        for (const auto *id : {u"ffz", u"twitch", u"7tv", u"badgehq"})
        {
            EXPECT_TRUE(snapshot.allowed(id, "1", {}));
        }
    }

    // nothing is known about the sources yet
    EXPECT_TRUE(Snapshot().allowed(u"homies", "1", {}));
    EXPECT_TRUE(Snapshot().defaultOrder().contains("homies"));
}

TEST(BadgeHQData, ownSavedOrder)
{
    const auto snapshot = makeSnapshot({
        {Feed::BadgeHQ, OWN_LIST},
        {Feed::ThirdParty, THIRD_LIST},
    });

    // 2 has BadgeHQ first, everyone else the default order
    EXPECT_EQ(providers(snapshot.badges("2", "", {})),
              QStringList({"badgehq", "ffz", "wydios"}));
    EXPECT_LT(snapshot.position("badgehq", "2"),
              snapshot.position("twitch", "2"));
    EXPECT_LT(snapshot.position("twitch", "2"), snapshot.position("ffz", "2"));

    EXPECT_LT(snapshot.position("twitch", "1"), snapshot.position("ffz", "1"));
    EXPECT_LT(snapshot.position("7tv", "1"), snapshot.position("badgehq", "1"));
    EXPECT_GT(snapshot.position("nope", "1"),
              snapshot.position("badgehq", "1"));
}

TEST(BadgeHQData, chatOrder)
{
    const Snapshot snapshot(
        {parseList(Feed::BadgeHQ, OWN_LIST), nullptr, nullptr, nullptr,
         parseList(Feed::ThirdParty, THIRD_LIST)},
        {"7tv", "badgehq", "twitch"});

    EXPECT_LT(snapshot.position("7tv", "1"), snapshot.position("badgehq", "1"));
    EXPECT_LT(snapshot.position("badgehq", "1"),
              snapshot.position("twitch", "1"));
    // the normal order is still known
    EXPECT_EQ(snapshot.defaultOrder().first(), "twitch");
    // 2 has an own order, that one wins
    EXPECT_EQ(providers(snapshot.badges("2", "", {})),
              QStringList({"badgehq", "ffz", "wydios"}));
    EXPECT_LT(snapshot.position("twitch", "2"), snapshot.position("7tv", "2"));
}

TEST(BadgeHQData, lockedBadges)
{
    List list;
    list.catalog = {
        {.id = "partner"},      {.id = "mega_supporter"},
        {.id = "supporter"},    {.id = "supporter_animated"},
        {.id = "flag_uk"},      {.id = "gem_holographic"},
        {.id = "gem_ruby"},     {.id = "marathon_2026"},
        {.id = "miami_sunset"}, {.id = "xmas_tree"},
    };
    const auto ids = [&](const OwnBadges &own, const QSet<QString> &sales) {
        QStringList out;
        for (const auto &locked : lockedBadges(list, own, sales))
        {
            out.append(locked.badge.id);
        }
        return out;
    };

    EXPECT_EQ(ids({}, {}),
              QStringList({"supporter", "mega_supporter", "gem_ruby",
                           "gem_holographic", "flag_uk"}));
    OwnBadges own;
    own.badges = {{.id = "supporter"}, {.id = "flag_uk"}};
    EXPECT_EQ(ids(own, {"miami"}),
              QStringList({"mega_supporter", "miami_sunset", "gem_ruby",
                           "gem_holographic"}));
}

TEST(BadgeHQData, availableFromSite)
{
    const auto list = parseList(Feed::BadgeHQ, R"json({
        "badges": [
            {"id": "gem_ruby", "tooltip": "BadgeHQ Ruby Supporter",
             "images": {"1x": "https://www.badgehq.xyz/badges/v1/a.png"}},
            {"id": "ny_comet", "tooltip": "BadgeHQ Comet",
             "images": {"1x": "https://www.badgehq.xyz/badges/v1/b.png"}},
            {"id": "miami_sunset", "tooltip": "BadgeHQ Miami Sunset",
             "images": {"1x": "https://www.badgehq.xyz/badges/v1/c.png"}}
        ],
        "available": [
            {"section": "New Year", "badges": ["ny_comet", "not_listed"]},
            {"section": "Gemstone badges", "badges": ["gem_ruby"]}
        ],
        "users": {}
    })json");
    ASSERT_NE(list, nullptr);

    // the sales don't matter, the site already said
    const auto locked = lockedBadges(*list, {}, {"miami"});
    ASSERT_EQ(locked.size(), 2U);
    EXPECT_EQ(locked[0].badge.id, "ny_comet");
    EXPECT_EQ(locked[0].badge.title, "Comet");
    EXPECT_EQ(locked[0].section, "New Year");
    EXPECT_EQ(locked[1].badge.id, "gem_ruby");

    OwnBadges own;
    own.badges = {{.id = "ny_comet"}};
    EXPECT_EQ(lockedBadges(*list, own, {}).size(), 1U);
}

TEST(BadgeHQData, switches)
{
    const auto snapshot = makeSnapshot({
        {Feed::BadgeHQ, OWN_LIST},
        {Feed::ThirdParty, THIRD_LIST},
    });

    EXPECT_EQ(providers(snapshot.badges("1", "", {.off = {"ffz", "badgehq"}})),
              QStringList({"wydios", "streamnook"}));
    EXPECT_EQ(
        providers(snapshot.badges("1", "", {.streamNookMember = false})),
        QStringList({"ffz", "wydios", "badgehq", "badgehq"}));
}

TEST(BadgeHQData, hiddenHomies)
{
    const auto snapshot = makeSnapshot({
        {Feed::BadgeHQ, OWN_LIST},
        {Feed::Homies, HOMIES_LIST},
        {Feed::HomiesSupport, SUPPORT_LIST},
    });

    EXPECT_TRUE(snapshot.badges("3", "", {}).empty());
    EXPECT_EQ(providers(snapshot.badges("4", "", {})),
              QStringList({"homies-sup"}));
    EXPECT_EQ(providers(snapshot.badges("5", "", {})), QStringList({"homies"}));
}

TEST(BadgeHQData, moltorinoChoice)
{
    const QByteArray list = R"json({
        "badges": [
            {"id": "low", "tooltip": "Low", "priority": 30,
             "images": {"1x": "https://m.example/low"}},
            {"id": "high", "tooltip": "High", "priority": 10,
             "images": {"1x": "https://m.example/high"}},
            {"id": "none", "tooltip": "None",
             "images": {"1x": "https://m.example/none"}}
        ],
        "users": {
            "1": {"badges": ["none", "low", "high"]},
            "2": {"badges": ["low", "high"], "activeBadge": "low"},
            "3": {"badges": ["low"], "activeBadge": "gone"},
            "4": {"badges": ["low", "high"], "hidden": ["7", "m"]},
            "5": {"badges": ["high"], "hidden": ["7"]},
            "6": {"badges": []}
        }
    })json";
    const auto snapshot = makeSnapshot({{Feed::Moltorino, list}});

    const auto worn = [&](const QString &userID) -> QString {
        const auto badges = snapshot.badges(userID, "", {});
        EXPECT_LE(badges.size(), 1U);
        return badges.empty() ? QString{} : badges[0]->tooltip;
    };
    EXPECT_EQ(worn("1"), "High");
    EXPECT_EQ(worn("2"), "Low");
    EXPECT_EQ(worn("3"), "Low");
    EXPECT_EQ(worn("4"), "");
    EXPECT_EQ(worn("5"), "High");
    EXPECT_EQ(worn("6"), "");
}

TEST(BadgeHQData, nativeFallback)
{
    // nothing loaded: everything comes from the app's own providers
    const Snapshot empty;
    EXPECT_TRUE(empty.needsNative("ffz", "1", {}, {}));
    EXPECT_TRUE(empty.needsNative("homies", "1", {}, {}));
    EXPECT_FALSE(empty.needsNative("ffz", "1", {}, {.off = {"ffz"}}));

    // each list only replaces its own sources
    const auto snapshot = makeSnapshot({
        {Feed::BadgeHQ, OWN_LIST},
        {Feed::ThirdParty, THIRD_LIST},
    });
    EXPECT_FALSE(snapshot.needsNative("ffz", "1", {}, {}));
    EXPECT_FALSE(snapshot.needsNative("wydios", "1", {}, {}));
    EXPECT_TRUE(snapshot.needsNative("moltorino", "1", {}, {}));
    EXPECT_TRUE(snapshot.needsNative("homies", "1", {}, {}));

    // hidden ones don't come back through the fallback
    EXPECT_FALSE(snapshot.needsNative("homies", "3", {}, {}));
    EXPECT_FALSE(snapshot.needsNative("homies-sup", "3", {}, {}));

    // BTTV stays native unless BadgeHQ has one or it's hidden
    const std::vector<BadgePtr> bttv{
        std::make_shared<const Badge>(Badge{.provider = "bttv"}),
    };
    EXPECT_TRUE(snapshot.needsNative("bttv", "1", {}, {}));
    EXPECT_FALSE(snapshot.needsNative("bttv", "1", bttv, {}));
    EXPECT_FALSE(snapshot.needsNative("bttv", "5", {}, {}));
    EXPECT_FALSE(snapshot.needsNative("bttv", "1", {}, {.off = {"bttv"}}));
}
