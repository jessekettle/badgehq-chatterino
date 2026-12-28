#pragma once

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include <memory>
#include <optional>

/// How someone's BadgeHQ card looks, drawn the way badgehq.xyz and the
/// extension draw it. The art comes from tools/badgehq-card-art.mjs.
namespace chatterino::badgehq {

struct CardStyle {
    QColor c1;
    QColor c2;
    bool coloursOn = true;
    QString pattern;
    QColor patternColor;
    int patternStrength = 2;
    QString particles;
    QString border;
    QString glint;
    QString glintStyle;
    QString scene;
    /// 40 to 100
    double brightness = 100;
    /// In px, 0 to 12
    double blur = 0;
    /// In px, negative when they haven't picked one
    double radius = -1;

    bool operator==(const CardStyle &) const = default;
};

/// `theme` is a profile's profileTheme. nullopt when there's nothing to draw.
std::optional<CardStyle> parseCardStyle(const QJsonObject &theme);

/// "#rgb", "#rrggbb", "#rrggbbaa", "rgb()", "rgba()" and "transparent"
QColor parseCssColor(const QString &text);

/// Start and end of linear-gradient(`angle`deg) over `rect`
QLineF cssGradientLine(const QRectF &rect, double angle);

class CardScene;

class CardPainter
{
public:
    explicit CardPainter(CardStyle style);
    ~CardPainter();

    const CardStyle &style() const;

    /// Whether anything behind the content moves
    bool moves() const;
    bool borderMoves() const;
    bool hasBorder() const;

    /// Border width at 1x, with room for the neon glow
    int margin() const;

    /// Everything behind the content. `secs` is time since the card opened.
    QImage background(QSize size, qreal scale, double secs,
                      const QColor &base);

    /// The ring around `card`
    void paintBorder(QPainter &painter, const QRectF &card, qreal radius,
                     qreal scale, double secs) const;

private:
    void paintColours(QPainter &painter, const QRectF &rect) const;
    void paintPattern(QPainter &painter, const QRectF &rect, qreal scale);
    void paintParticles(QPainter &painter, const QRectF &rect, qreal scale,
                        double secs) const;
    void paintGlint(QPainter &painter, const QRectF &rect, qreal scale,
                    double secs);

    CardStyle style_;
    std::unique_ptr<CardScene> scene_;
    QImage patternTile_;
    qreal patternScale_ = 0;
    QImage glintLayer_;
};

/// One backdrop: 72x101 pixel art, some of it moving
class CardScene
{
public:
    /// Returns null if there's no such backdrop
    static std::unique_ptr<CardScene> load(const QString &id, double aspect);
    static std::unique_ptr<CardScene> parse(const QByteArray &svg);
    ~CardScene();

    static constexpr int WIDTH = 72;
    static constexpr int HEIGHT = 101;

    bool moves() const;
    /// Drawn darker behind a card
    bool washed() const;

    /// Some whole multiple of 72x101
    const QImage &render(double secs);

private:
    struct Node;

    CardScene();

    std::unique_ptr<Node> root_;
    QImage image_;
    int zoom_ = 1;
    /// the art comes in a few shapes
    int height_ = HEIGHT;
    bool washed_ = true;
};

}  // namespace chatterino::badgehq
