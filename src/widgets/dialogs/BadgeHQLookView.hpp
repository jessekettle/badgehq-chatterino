#pragma once

#include "messages/Image.hpp"
#include "widgets/BaseWidget.hpp"

#include <QColor>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QPixmap>
#include <QRect>
#include <QTimer>
#include <QVariantAnimation>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace chatterino {

class Paint;
class TooltipWidget;
enum class BadgeSection : uint8_t;

/// A paint from someone's BadgeHQ profile, null if there's nothing to draw
std::shared_ptr<Paint> badgeHQPaint(const QJsonObject &json);

/// How someone looks in chat with their badges and painted name, their place
/// on the leaderboard, a button to their profile and one for each kind of
/// badge they have.
class BadgeHQLookView final : public BaseWidget
{
public:
    struct Badge {
        ImagePtr image;
        /// Drawn over the badge, null for none
        ImagePtr frame;
        QString title;
        QString source;
        QColor background;
        QRect rect;
    };

    explicit BadgeHQLookView(QWidget *parent);

    /// The badges next to someone's name, in their order. `all` is with the
    /// ones they turned off.
    static std::vector<Badge> wornBadges(const QJsonObject &profile,
                                         bool all = false);

    /// Shows a placeholder until the next setProfile
    void setLoading();
    /// `profile` is what BadgeHQ's /api/user/ returns
    void setProfile(const QJsonObject &profile);
    void setShowBadges(bool show);
    void setCounts(const std::array<qsizetype, 3> &counts);
    /// Which badges the card is showing
    void setOpenSection(std::optional<BadgeSection> section);
    /// Over someone's own card style
    void setStyled(bool styled);

    bool hasAnimatedImages() const;

    std::function<void()> onRankClicked;
    std::function<void(BadgeSection)> onSectionClicked;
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
    enum class Spot : uint8_t { None, Rank, Profile, Section };

    int px(double size) const;
    QFont font(double size, bool bold) const;
    void relayout();
    /// The second is which section
    std::pair<Spot, size_t> spotAt(const QPoint &pos) const;
    void hideTooltip();
    void paintPlaceholder(QPainter &painter);
    void paintLook(QPainter &painter);
    void paintButtons(QPainter &painter);
    QString rankText() const;

    bool loading_ = false;
    /// 0 is the placeholder, 1 the finished look
    qreal shown_ = 1;
    qreal heightFrom_ = 0;
    QVariantAnimation fade_;
    QTimer pulse_;
    QElapsedTimer clock_;

    std::vector<Badge> worn_;
    /// What's drawn, empty when they're turned off
    std::vector<Badge> badges_;
    bool showBadges_ = true;
    QString name_;
    QColor nameColor_;
    std::shared_ptr<Paint> paint_;
    QPixmap mark_;
    int rank_ = 0;
    std::array<qsizetype, 3> counts_{};
    std::optional<BadgeSection> open_;
    bool styled_ = false;

    QRect panel_;
    QRect nameRect_;
    QRect rankRect_;
    QRect profileRect_;
    std::array<QRect, 3> sectionRects_;

    Spot hovered_ = Spot::None;
    Spot pressed_ = Spot::None;
    size_t section_ = 0;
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
