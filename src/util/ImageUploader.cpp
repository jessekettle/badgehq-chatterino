// SPDX-FileCopyrightText: 2025 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "util/ImageUploader.hpp"

#include "singletons/Settings.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace chatterino::imageuploader::detail {

using namespace Qt::StringLiterals;

namespace {

QString parseUrl(const QString &url)
{
    if (url.isEmpty() || url.compare("{response}", Qt::CaseInsensitive) == 0)
    {
        return {};
    }

    static const QRegularExpression tokenRegex(
        R"(\{json:([^{}]*(?:\{[^{}]*\}[^{}]*)*)\}*)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression arrayRegex(R"(\[(\d+)\])");

    QString out;
    qsizetype last = 0;
    bool changed = false;

    auto it = tokenRegex.globalMatch(url);
    while (it.hasNext())
    {
        auto match = it.next();

        out += url.mid(last, match.capturedStart() - last);

        QString inner = match.captured(1).trimmed();

        qsizetype pipeIndex = inner.lastIndexOf('|');
        if (pipeIndex != -1)
        {
            inner = inner.mid(pipeIndex + 1).trimmed();
        }

        inner.replace(arrayRegex, R"(.\1)");

        out += '{' + inner + '}';
        last = match.capturedEnd();
        changed = true;
    }

    out += url.mid(last);
    return changed ? out : QString(url);
}

QStringList parseHeaders(const QJsonObject &headersObj)
{
    QStringList headerLines;
    for (auto it = headersObj.begin(); it != headersObj.end(); ++it)
    {
        if (it.value().isString())
        {
            headerLines.append(
                QString("%1: %2").arg(it.key(), it.value().toString()));
        }
    }
    return headerLines;
}

}

UploadConfig uploadConfig(const Settings &s)
{
    const QString badgehqUrl = u"https://www.badgehq.xyz/api/upload"_s;
    const auto url = s.imageUploaderUrl.getValue().trimmed();
    if (url.isEmpty() || url == badgehqUrl)
    {
        return {
            .url = badgehqUrl,
            .formField = u"file"_s,
            .headers = {},
            .link = u"{url}"_s,
            .deletionLink = u"{deleteUrl}"_s,
            .isBadgeHQ = true,
        };
    }

    return {
        .url = url,
        .formField = s.imageUploaderFormField.getValue(),
        .headers = s.imageUploaderHeaders.getValue(),
        .link = s.imageUploaderLink.getValue(),
        .deletionLink = s.imageUploaderDeletionLink.getValue(),
    };
}

QString uploadErrorMessage(const QString &status, const QJsonObject &response,
                           bool isBadgeHQ)
{
    auto error = response["error"].toString().trimmed();
    error.truncate(300);
    if (isBadgeHQ && !error.isEmpty())
    {
        return u"Your image wasn't uploaded: "_s + error;
    }

    auto message = u"An error happened while uploading your image: "_s + status;
    const auto code = response["code"];
    if (!code.isUndefined())
    {
        auto codeString = code.toVariant().toString();
        codeString.truncate(20);
        message += u" - code: "_s + codeString;
    }
    if (!error.isEmpty())
    {
        message += u" - error: "_s + error;
    }
    return message;
}

QJsonObject exportSettings(const Settings &s)
{
    QJsonObject settingsObj;
    settingsObj["Version"] = "1.0.0";
    settingsObj["Name"] = "Chatterino Image Uploader Settings";
    settingsObj["RequestMethod"] = "POST";
    settingsObj["RequestURL"] = s.imageUploaderUrl.getValue();
    settingsObj["Body"] = "MultipartFormData";
    settingsObj["FileFormName"] = s.imageUploaderFormField.getValue();
    settingsObj["URL"] = s.imageUploaderLink.getValue();
    settingsObj["DeletionURL"] = s.imageUploaderDeletionLink.getValue();

    QString headers = s.imageUploaderHeaders.getValue();
    if (!headers.isEmpty())
    {
        QJsonObject headersObj;
        QStringList headerLines = headers.split(';', Qt::SkipEmptyParts);
        for (const QString &line : headerLines)
        {
            QStringList parts = line.split(':', Qt::SkipEmptyParts);
            if (parts.size() >= 2)
            {
                QString key = parts[0].trimmed();
                QString value = parts.mid(1).join(':').trimmed();
                headersObj[key] = value;
            }
        }
        if (!headersObj.isEmpty())
        {
            settingsObj["Headers"] = headersObj;
        }
    }

    return settingsObj;
}

bool importSettings(const QJsonObject &settingsObj, Settings &s)
{
    if (!settingsObj.contains("RequestURL") ||
        !settingsObj["RequestURL"].isString() ||
        !settingsObj.contains("FileFormName") ||
        !settingsObj["FileFormName"].isString() ||
        !settingsObj.contains("URL") || !settingsObj["URL"].isString())
    {
        return false;
    }

    s.imageUploaderUrl = settingsObj["RequestURL"].toString();
    s.imageUploaderFormField = settingsObj["FileFormName"].toString();
    s.imageUploaderLink = parseUrl(settingsObj["URL"].toString());

    s.imageUploaderDeletionLink =
        settingsObj["DeletionURL"].isString()
            ? parseUrl(settingsObj["DeletionURL"].toString())
            : QString{};

    QStringList headers;
    if (settingsObj.contains("Headers") && settingsObj["Headers"].isObject())
    {
        headers = parseHeaders(settingsObj["Headers"].toObject());
    }

    s.imageUploaderHeaders = headers.join(';');

    s.imageUploaderEnabled = true;

    return true;
}

ExpectedStr<QJsonObject> validateImportJson(const QString &clipboardText)
{
    if (clipboardText.isEmpty())
    {
        return makeUnexpected("Clipboard must not be empty");
    }

    QJsonParseError parseError;
    QJsonDocument doc =
        QJsonDocument::fromJson(clipboardText.toUtf8(), &parseError);

    if (parseError.error != QJsonParseError::NoError)
    {
        return makeUnexpected("Clipboard did not contain valid JSON");
    }

    if (!doc.isObject())
    {
        return makeUnexpected("JSON must be an object");
    }

    auto settingsObj = doc.object();

    if (!settingsObj.contains("Version"))
    {
        return makeUnexpected("JSON must contain the 'Version' key");
    }

    if (!settingsObj.contains("RequestURL"))
    {
        return makeUnexpected("JSON must contain the 'RequestURL' key");
    }

    return settingsObj;
}

}
