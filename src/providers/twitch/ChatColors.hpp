#pragma once

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QString>

#include <functional>

namespace chatterino::chatcolors {

/// Looks up someone's chat colour. Everyone asked for at once goes in one
/// request. `done` runs on the GUI thread, unless the lookup failed.
void load(const QString &login, std::function<void()> done);

/// Invalid if it isn't loaded or they never picked one
QColor get(const QString &login);

/// Login to colour, leaving out people without one
QHash<QString, QColor> parse(const QByteArray &payload);

}  // namespace chatterino::chatcolors
