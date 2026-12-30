// SPDX-FileCopyrightText: 2025 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "util/Expected.hpp"

#include <QString>

class QJsonObject;

namespace chatterino {

class Settings;

namespace imageuploader::detail {

struct UploadConfig {
    QString url;
    QString formField;
    QString headers;
    QString link;
    QString deletionLink;
    bool isBadgeHQ = false;
};

/// The settings to upload with. BadgeHQ's own uploader is used when there is no
/// URL, and always gets its own fields and no headers.
UploadConfig uploadConfig(const Settings &s);

/// The line shown in chat when an upload fails.
QString uploadErrorMessage(const QString &status, const QJsonObject &response,
                           bool isBadgeHQ);

QJsonObject exportSettings(const Settings &s);

bool importSettings(const QJsonObject &settingsObj, Settings &s);

ExpectedStr<QJsonObject> validateImportJson(const QString &clipboardText);

}

}
