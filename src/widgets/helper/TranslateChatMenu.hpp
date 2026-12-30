#pragma once

#include <QString>

class QComboBox;
class QMenu;

namespace chatterino {

/// Adds "Translate this chat" with a language to pick, or off
void addTranslateChatMenu(QMenu *menu, const QString &channelName);

/// Fills the box with every language, the common ones first
void fillTranslationLanguages(QComboBox *box);

}  // namespace chatterino
