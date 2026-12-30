// SPDX-FileCopyrightText: 2019 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#ifdef USEWINSDK

#    include <QString>
#    include <Windows.h>

#    include <optional>

class QSettings;

namespace chatterino {

enum class AssociationQueryType { Protocol, FileExtension };

std::optional<UINT> getWindowDpi(HWND hwnd);
void flushClipboard();

bool isRegisteredForStartup();
void setRegisteredForStartup(bool isRegistered);
void repairStartupRegistration();

/// Whether another copy of this same exe has a window open
bool hasOtherOpenWindows();
/// If an update is going in right now, has it open the app once it's done
bool openAfterRunningUpdate();

namespace detail {
QString windowsStartupCommand(const QString &exePath);
void repairStartupRegistration(QSettings &settings, const QString &exePath);
}

QString getAssociatedExecutable(AssociationQueryType queryType, LPCWSTR query);

}

#endif
