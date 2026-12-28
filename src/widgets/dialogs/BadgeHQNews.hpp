#pragma once

class QWidget;

namespace chatterino {

/// What changed in this app, newest first
void showBadgeHQNews(QWidget *parent);

/// Opens it once after an update, unless that's turned off
void showBadgeHQNewsIfUpdated(QWidget *parent);

}  // namespace chatterino
