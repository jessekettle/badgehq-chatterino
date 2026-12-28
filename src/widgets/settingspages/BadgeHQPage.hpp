#pragma once

#include "widgets/settingspages/SettingsPage.hpp"

#include <QSet>
#include <QString>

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

    GeneralPageView *view_{};
    QVBoxLayout *sources_{};
    QSet<QString> added_;
};

}  // namespace chatterino
