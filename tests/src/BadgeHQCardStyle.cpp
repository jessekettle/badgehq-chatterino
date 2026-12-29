#include "providers/badgehq/BadgeHQCardStyle.hpp"

#include "Test.hpp"

#include <QDir>
#include <QPainter>

using namespace chatterino::badgehq;
using namespace Qt::StringLiterals;

TEST(BadgeHQCardStyle, cssColors)
{
    EXPECT_EQ(parseCssColor("#42ADFF80"), QColor(0x42, 0xad, 0xff, 0x80));
    EXPECT_EQ(parseCssColor("#a970ff"), QColor(0xa9, 0x70, 0xff));
    EXPECT_EQ(parseCssColor("rgb(1, 2, 3)"), QColor(1, 2, 3));
    EXPECT_EQ(parseCssColor("rgba(255,255,255,.5)").alpha(), 128);
    EXPECT_EQ(parseCssColor("transparent").alpha(), 0);
    EXPECT_FALSE(parseCssColor("rgb(").isValid());
    EXPECT_FALSE(parseCssColor("").isValid());
}

TEST(BadgeHQCardStyle, parsesProfileTheme)
{
    EXPECT_FALSE(parseCardStyle({}));

    const auto style = parseCardStyle({
        {"c1", "#8f54c6"},
        {"c2", "nope"},
        {"pattern", "not-a-pattern"},
        {"border", "miami"},
        {"scene", "none"},
        {"bgBright", 10},
        {"boxRadius", 18},
    });
    ASSERT_TRUE(style);
    EXPECT_EQ(style->c1, QColor(0x8f, 0x54, 0xc6));
    EXPECT_EQ(style->c2, QColor(0x4f, 0xa8, 0xff));
    EXPECT_TRUE(style->pattern.isEmpty());
    EXPECT_EQ(style->border, u"miami"_s);
    EXPECT_TRUE(style->scene.isEmpty());
    EXPECT_EQ(style->brightness, 40);
    EXPECT_EQ(style->radius, 18);
}

TEST(BadgeHQCardStyle, sceneAnimations)
{
    auto scene = CardScene::parse(
        R"(<svg viewBox="0 0 72 101"><rect x="0" y="0" width="72" height="101" fill="#000000"/>)"
        R"(<g><animate attributeName="fill" values="#000000;#ff0000;#000000" dur="2s" begin="0s" calcMode="linear"/><path d="M0 0h10v10h-10z"/></g>)"
        R"(<g><animate attributeName="opacity" values="0;1" dur="2s" calcMode="discrete"/><rect x="20" y="0" width="5" height="5" fill="#00ff00"/></g>)"
        R"(<g><animateTransform attributeName="transform" type="translate" values="0 0;10 0" dur="2s" calcMode="discrete"/><rect x="40" y="0" width="5" height="5" fill="#0000ff"/></g></svg>)");
    ASSERT_TRUE(scene);
    EXPECT_TRUE(scene->moves());

    auto image = scene->render(0.5);
    EXPECT_EQ(image.size(), QSize(72, 101));
    EXPECT_NEAR(image.pixelColor(5, 5).red(), 128, 1);
    EXPECT_EQ(image.pixelColor(22, 2), QColor(Qt::black));
    EXPECT_EQ(image.pixelColor(42, 2), QColor(Qt::blue));

    image = scene->render(1);
    EXPECT_EQ(image.pixelColor(5, 5).red(), 255);
    EXPECT_EQ(image.pixelColor(22, 2), QColor(Qt::green));
    EXPECT_EQ(image.pixelColor(42, 2), QColor(Qt::black));
    EXPECT_EQ(image.pixelColor(52, 2), QColor(Qt::blue));
}

TEST(BadgeHQCardStyle, sceneKeepsItsOwnHeight)
{
    for (const int height : {72, 101, 144})
    {
        auto scene = CardScene::parse(
            QString(R"(<svg viewBox="0 0 72 %1"><rect x="0" y="0" width="72" height="%1" fill="#ff0000"/></svg>)")
                .arg(height)
                .toUtf8());
        ASSERT_TRUE(scene);
        const auto &image = scene->render(0);
        EXPECT_EQ(image.size(), QSize(72, height));
        EXPECT_EQ(image.pixelColor(36, height - 1), QColor(Qt::red));
    }
}

TEST(BadgeHQCardStyle, sceneSlidesInFromOutside)
{
    auto scene = CardScene::parse(
        R"x(<svg viewBox="0 0 72 101"><defs><clipPath id="c"><rect x="0" y="0" width="72" height="50"/></clipPath></defs>)x"
        R"x(<g clip-path="url(#c)"><g><animateTransform attributeName="transform" type="translate" values="0 0;0 60" dur="2s" calcMode="discrete"/>)x"
        R"x(<rect x="10" y="-60" width="5" height="5" fill="#ff0000"/><rect x="30" y="-5" width="5" height="5" fill="#ff0000"/></g></g></svg>)x");
    ASSERT_TRUE(scene);
    const auto &image = scene->render(1);
    EXPECT_EQ(image.pixelColor(12, 2), QColor(Qt::red));
    // outside the clip
    EXPECT_EQ(image.pixelColor(32, 57), QColor(Qt::black));
}

TEST(BadgeHQCardStyle, everyBackdropLoads)
{
    const auto files = QDir(":/badgehq/card/scenes").entryList();
    if (files.isEmpty())
    {
        GTEST_SKIP() << "built without the backdrops";
    }
    ASSERT_GT(files.size(), 40);
    for (const auto &file : files)
    {
        const auto id = file.chopped(4).section(u'_', 0, 0);
        const auto scene = CardScene::load(id, 1.3);
        ASSERT_TRUE(scene) << file.toStdString();
        const auto &image = scene->render(3);
        // nothing left unpainted
        EXPECT_NE(image.pixelColor(image.width() / 2, image.height() - 1).rgb(),
                  0U)
            << file.toStdString();
    }
    EXPECT_FALSE(CardScene::load("not-a-backdrop", 1.3));
    EXPECT_FALSE(CardScene::load("../card", 1.3));
}
