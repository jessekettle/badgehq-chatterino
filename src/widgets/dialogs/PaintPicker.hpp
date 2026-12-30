#pragma once

#include "widgets/BasePopup.hpp"

#include <pajlada/signals/signalholder.hpp>
#include <QString>

#include <functional>

class QListWidget;

namespace chatterino {

/// Every 7TV paint in a list, with a search box
class PaintPicker final : public BasePopup
{
public:
    PaintPicker(QString selected, std::function<void(const QString &)> picked,
                QWidget *parent);

private:
    void load();
    void fill();
    void filter(const QString &text);
    void accept();

    QString selected_;
    std::function<void(const QString &)> picked_;
    QListWidget *list_{};
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
