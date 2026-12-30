#include "providers/translation/TranslationRequest.hpp"
#include "Test.hpp"

using namespace chatterino;
using namespace chatterino::translation::detail;

TEST(TranslationBatch, Google)
{
    const auto request =
        makeBatchRequest(TranslationProvider::GoogleBuiltIn,
                         {"hola & adiós", "<3 a+b=c"}, "en");
    EXPECT_EQ(request.body,
              "q=hola%20%26%20adi%C3%B3s&q=%3C3%20a%2Bb%3Dc");
    EXPECT_TRUE(request.url.query().contains("tl=en"));

    const auto results = parseBatchResponse(
        TranslationProvider::GoogleBuiltIn,
        R"([["hello & goodbye","es"],["","en"],["你好","zh-CN"]])", 3);
    ASSERT_EQ(results.size(), 3);
    EXPECT_EQ(results[0]->translatedText, "hello & goodbye");
    EXPECT_EQ(results[0]->detectedLanguage, "es");
    EXPECT_FALSE(results[1].has_value());
    EXPECT_EQ(results[2]->detectedLanguage, "zh-cn");
}

TEST(TranslationBatch, Microsoft)
{
    const auto request = makeBatchRequest(TranslationProvider::MicrosoftFree,
                                          {"a < b", "c"}, "de");
    EXPECT_EQ(request.body, R"(["a &lt; b","c"])");

    const auto results = parseBatchResponse(
        TranslationProvider::MicrosoftFree,
        R"([{"detectedLanguage":{"language":"en"},"translations":[{"text":"a &lt; b"}]}])",
        1);
    ASSERT_EQ(results.size(), 1);
    EXPECT_EQ(results[0]->translatedText, "a < b");
    EXPECT_EQ(results[0]->detectedLanguage, "en");
}

TEST(TranslationBatch, WrongCount)
{
    // a mixed up order would put a translation on someone else's message
    const QByteArray one = R"([["hello","es"]])";
    EXPECT_TRUE(
        parseBatchResponse(TranslationProvider::GoogleBuiltIn, one, 2).empty());
    EXPECT_TRUE(
        parseBatchResponse(TranslationProvider::GoogleBuiltIn, "nope", 1)
            .empty());
}
