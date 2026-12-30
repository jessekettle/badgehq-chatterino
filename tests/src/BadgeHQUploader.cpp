#include "common/Args.hpp"
#include "common/Modes.hpp"
#include "singletons/Settings.hpp"
#include "Test.hpp"
#include "util/ImageUploader.hpp"

#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace chatterino;
using namespace chatterino::imageuploader::detail;
using namespace Qt::StringLiterals;

namespace {

struct SavedSettings {
    explicit SavedSettings(const QByteArray &json = "{}")
        : settings(Modes{}, Args{}, write(json), {.isTest = true})
    {
    }

    QString write(const QByteArray &json)
    {
        QFile file(this->dir.filePath("settings.json"));
        if (file.open(QIODevice::WriteOnly))
        {
            file.write(json);
        }
        return this->dir.path();
    }

    QTemporaryDir dir;
    Settings settings;
};

}  // namespace

TEST(BadgeHQUploader, onByDefault)
{
    const SavedSettings saved;
    const auto &s = saved.settings;
    EXPECT_TRUE(s.imageUploaderEnabled.getValue());
    EXPECT_EQ(s.imageUploaderUrl.getValue(),
              u"https://www.badgehq.xyz/api/upload"_s);
    EXPECT_EQ(s.imageUploaderFormField.getValue(), u"file"_s);
    EXPECT_EQ(s.imageUploaderHeaders.getValue(), QString());
    EXPECT_EQ(s.imageUploaderLink.getValue(), u"{url}"_s);
    EXPECT_EQ(s.imageUploaderDeletionLink.getValue(), u"{deleteUrl}"_s);
    EXPECT_TRUE(uploadConfig(s).isBadgeHQ);
}

TEST(BadgeHQUploader, ownHostIsLeftAlone)
{
    // no link saved: that host answers with the plain link
    const SavedSettings saved(
        R"({"external":{"imageUploader":{"url":"https://host.example/up","formField":"attachment","headers":"Authorization: x"}}})");
    const auto &s = saved.settings;
    EXPECT_FALSE(s.imageUploaderEnabled.getValue());
    EXPECT_EQ(s.imageUploaderLink.getValue(), QString());
    EXPECT_EQ(s.imageUploaderDeletionLink.getValue(), QString());

    const auto config = uploadConfig(s);
    EXPECT_FALSE(config.isBadgeHQ);
    EXPECT_EQ(config.url, u"https://host.example/up"_s);
    EXPECT_EQ(config.formField, u"attachment"_s);
    EXPECT_EQ(config.headers, u"Authorization: x"_s);
    EXPECT_EQ(config.link, QString());
}

TEST(BadgeHQUploader, turnedOffStaysOff)
{
    const SavedSettings saved(
        R"({"external":{"imageUploader":{"enabled":false}}})");
    EXPECT_FALSE(saved.settings.imageUploaderEnabled.getValue());
}

TEST(BadgeHQUploader, clearedUrlSendsNoHeaders)
{
    const SavedSettings saved(
        R"({"external":{"imageUploader":{"url":"","link":"","headers":"Authorization: x"}}})");
    const auto config = uploadConfig(saved.settings);
    EXPECT_TRUE(config.isBadgeHQ);
    EXPECT_EQ(config.link, u"{url}"_s);
    EXPECT_EQ(config.headers, QString());
}

TEST(BadgeHQUploader, errors)
{
    const QJsonObject response{{"error", "That picture is over 20 MB."}};
    EXPECT_EQ(uploadErrorMessage("413", response, true),
              u"Your image wasn't uploaded: That picture is over 20 MB."_s);
    EXPECT_EQ(uploadErrorMessage("413", response, false),
              u"An error happened while uploading your image: 413 - error: "
              "That picture is over 20 MB."_s);
    EXPECT_EQ(uploadErrorMessage("502", {}, true),
              u"An error happened while uploading your image: 502"_s);
}
