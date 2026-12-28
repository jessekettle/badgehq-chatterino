#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QJsonObject>
#include <QScrollArea>

namespace chatterino {

class UserPaintsList;

/// Every 7TV and JilTV paint someone has on their BadgeHQ profile
class UserPaintsView final : public QScrollArea
{
public:
    explicit UserPaintsView(QWidget *parent = nullptr);

    void setProfile(const QJsonObject &profile);
    void setLoading(bool loading);
    void refreshStyle(float scale);
    /// Lets the card behind this show through.
    void setSeeThrough(bool seeThrough);

protected:
    void showEvent(QShowEvent *event) override;

private:
    /// Only once someone looks, there can be hundreds
    void build();

    QJsonObject profile_;
    bool built_ = true;
    bool seeThrough_ = false;
    float scale_ = 1;
    UserPaintsList *list_{};
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
