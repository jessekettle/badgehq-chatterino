#pragma once

#include "widgets/settingspages/SettingsPage.hpp"

#include <QSet>
#include <QString>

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
    /// Adds a checkbox for every source that doesn't have one yet
    void addSources();
    void addSource(const QString &id, const QString &name);
    void addStreamNookMember();
    void updateAllSources();
    void setAllSources(bool on);

    GeneralPageView *view_{};
    QVBoxLayout *sources_{};
    QCheckBox *allSources_{};
    QSet<QString> added_;
    bool hasStreamNookMember_ = false;
};

}  // namespace chatterino
