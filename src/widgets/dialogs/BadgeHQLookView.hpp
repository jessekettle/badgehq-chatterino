#pragma once

#include "messages/Image.hpp"
#include "widgets/BaseWidget.hpp"

#include <QColor>
#include <QJsonObject>
#include <QPixmap>
#include <QRect>

#include <functional>
#include <memory>
#include <vector>

namespace chatterino {

class Paint;
class TooltipWidget;

/// How someone looks in chat with their badges and painted name, their place
/// on the leaderboard and a button to their profile. Same as the top of the
/// extension's user cards.
class BadgeHQLookView final : public BaseWidget
{
public:
    explicit BadgeHQLookView(QWidget *parent);

    /// `profile` is what BadgeHQ's /api/user/ returns
    void setProfile(const QJsonObject &profile);
    /// Over someone's own card style
    void setStyled(bool styled);

    bool hasAnimatedImages() const;

    std::function<void()> onRankClicked;
    std::function<void()> onCountClicked;
    std::function<void()> onProfileClicked;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void scaleChangedEvent(float scale) override;

private:
    struct Badge {
        ImagePtr image;
        QString title;
        QString source;
        QColor background;
        QRect rect;
    };

    enum class Spot : uint8_t { None, Rank, Count, Profile };

    int px(double size) const;
    QFont font(double size, bool bold) const;
    void relayout();
    Spot spotAt(const QPoint &pos) const;
    void hideTooltip();

    std::vector<Badge> badges_;
    QString name_;
    QColor nameColor_;
    std::shared_ptr<Paint> paint_;
    QPixmap mark_;
    int rank_ = 0;
    qsizetype count_ = 0;
    bool styled_ = false;

    QRect panel_;
    QRect nameRect_;
    QRect rankRect_;
    QRect countRect_;
    QRect profileRect_;

    Spot hovered_ = Spot::None;
    Spot pressed_ = Spot::None;
    const Badge *hoveredBadge_ = nullptr;
    TooltipWidget *tooltip_ = nullptr;
};

/// Drawn over a card's content: the ring round it, with the corners cut off
class CardEdge final : public QWidget
{
public:
    explicit CardEdge(QWidget *parent);

    std::function<void(QPainter &)> draw;

protected:
    void paintEvent(QPaintEvent *event) override;
};

}  // namespace chatterino
