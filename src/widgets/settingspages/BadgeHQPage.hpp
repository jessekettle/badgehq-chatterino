#pragma once

#include "widgets/settingspages/SettingsPage.hpp"

#include <QSet>
#include <QString>
#include <QStringList>

class QCheckBox;
class QVBoxLayout;

namespace chatterino {

class GeneralPageView;

class BadgeHQPage : public SettingsPage
{
    Q_OBJECT

public:
    BadgeHQPage();

    bool filterElements(const QString &query) override;

private:
    void initLayout(GeneralPageView &layout);
    /// A checkbox for every source on BadgeHQ's list
    void updateSources();
    void addSource(const QString &id, const QString &name);
    void addStreamNookMember();
    void updateAllSources();
    void setAllSources(bool on);

    GeneralPageView *view_{};
    QVBoxLayout *sources_{};
    QCheckBox *allSources_{};
    QSet<QString> added_;
    /// What the checkboxes were made from
    QStringList shown_;
};

}  // namespace chatterino
