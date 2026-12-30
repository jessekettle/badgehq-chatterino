#pragma once

#include "widgets/settingspages/SettingsPage.hpp"

#include <QString>
#include <QStringList>

class QListWidget;
class QPushButton;

namespace chatterino {

class GeneralPageView;

/// Which badges show in chat and in which order
class BadgeProvidersPage : public SettingsPage
{
    Q_OBJECT

public:
    BadgeProvidersPage();

    bool filterElements(const QString &query) override;

private:
    void initLayout(GeneralPageView &layout);
    void updateList();
    void saveOrder();
    void setAll(bool on);

    GeneralPageView *view_{};
    QListWidget *list_{};
    QPushButton *reset_{};
    /// What the rows were made from
    QStringList shown_;
};

}  // namespace chatterino
