#pragma once

#include "widgets/settingspages/SettingsPage.hpp"

#include <QString>

namespace chatterino {

class GeneralPageView;

class BadgeHQPage : public SettingsPage
{
    Q_OBJECT

public:
    BadgeHQPage();

    bool filterElements(const QString &query) override;
    void showUsercards();

private:
    void initLayout(GeneralPageView &layout);

    GeneralPageView *view_{};
    QWidget *usercardsTitle_{};
};

}  // namespace chatterino
