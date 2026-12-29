#include "providers/twitch/ChatColors.hpp"

#include <gtest/gtest.h>

using namespace chatterino;

TEST(ChatColors, parse)
{
    const auto colors = chatcolors::parse(R"([
        {"id": "1", "login": "a", "chatColor": "#FF7F50"},
        {"id": "2", "login": "b", "chatColor": null},
        {"id": "3", "login": "c", "chatColor": ""}
    ])");
    EXPECT_EQ(colors.size(), 1);
    EXPECT_EQ(colors.value("a"), QColor(255, 127, 80));
    EXPECT_TRUE(chatcolors::parse("nope").isEmpty());
}
