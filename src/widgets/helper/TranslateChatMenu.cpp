#include "widgets/helper/TranslateChatMenu.hpp"

#include "providers/translation/Translator.hpp"
#include "singletons/Settings.hpp"

#include <QAction>
#include <QComboBox>
#include <QMenu>

#include <algorithm>

namespace chatterino {

namespace {

bool isCommon(const QString &code)
{
    return std::ranges::contains(commonTranslationLanguages(), code);
}

void fillMenu(QMenu *menu, const QString &channelName)
{
    menu->clear();
    auto *settings = getSettings();
    const bool on = settings->isAutoTranslateChannel(channelName);
    const auto current = settings->autoTranslateLanguage(channelName);

    auto *off = menu->addAction("Off", menu, [channelName] {
        getSettings()->disableAutoTranslateChannel(channelName);
    });
    off->setCheckable(true);
    off->setChecked(!on);
    menu->addSeparator();

    const auto add = [&](QMenu *parent, const QString &code,
                         const QString &name) {
        auto *action = parent->addAction(name, menu, [channelName, code] {
            getSettings()->enableAutoTranslateChannel(channelName, code);
        });
        action->setCheckable(true);
        action->setChecked(on && code == current);
    };
    for (const auto &code : commonTranslationLanguages())
    {
        add(menu, code, translationLanguageName(code));
    }
    menu->addSeparator();

    auto *more = menu->addMenu("More languages");
    auto *aToF = more->addMenu("A - F");
    auto *gToM = more->addMenu("G - M");
    auto *nToZ = more->addMenu("N - Z");
    for (const auto &language : supportedTranslationLanguages())
    {
        if (isCommon(language.code))
        {
            continue;
        }
        const auto first = language.name.front().toUpper();
        add(first <= u'F'   ? aToF
            : first <= u'M' ? gToM
                            : nToZ,
            language.code, language.name);
    }
}

}  // namespace

void addTranslateChatMenu(QMenu *menu, const QString &channelName)
{
    auto *languages = menu->addMenu("Translate this chat");
    fillMenu(languages, channelName);
    // the split menu stays around, so this can be out of date
    QObject::connect(menu, &QMenu::aboutToShow, languages,
                     [languages, channelName] {
                         fillMenu(languages, channelName);
                     });
}

void fillTranslationLanguages(QComboBox *box)
{
    for (const auto &code : commonTranslationLanguages())
    {
        box->addItem(translationLanguageName(code), code);
    }
    box->insertSeparator(box->count());
    for (const auto &language : supportedTranslationLanguages())
    {
        if (!isCommon(language.code))
        {
            box->addItem(language.name, language.code);
        }
    }
}

}  // namespace chatterino
