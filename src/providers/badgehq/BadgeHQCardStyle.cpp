#include "providers/badgehq/BadgeHQCardStyle.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <QStringList>
#include <QSvgRenderer>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace chatterino::badgehq {

using namespace Qt::StringLiterals;

namespace {

// same spread as the site, so particles never clump
constexpr std::array<double, 15> SPOTS{6,  18, 31, 44, 57, 70, 83, 94,
                                       12, 38, 64, 88, 25, 50, 76};
constexpr double BORDER_WIDTH = 4;
constexpr double NEON_WIDTH = 3;
constexpr double NEON_GLOW = 14;
// particles are drawn bigger than their numbers
constexpr double PARTICLE_ZOOM = 1.5;

const QJsonObject &art()
{
    static const auto object = [] {
        QFile file(u":/badgehq/card/card.json"_s);
        return file.open(QIODevice::ReadOnly)
                   ? QJsonDocument::fromJson(file.readAll()).object()
                   : QJsonObject{};
    }();
    return object;
}

double luminance(double r, double g, double b)
{
    const auto part = [](double v) {
        const auto s = v / 255;
        return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return (0.2126 * part(r)) + (0.7152 * part(g)) + (0.0722 * part(b));
}

/// Dark enough for white text, same hue
QColor deep(const QColor &color)
{
    double r = color.red();
    double g = color.green();
    double b = color.blue();
    for (int i = 0; i < 14 && luminance(r, g, b) > 0.16; i++)
    {
        r *= 0.86;
        g *= 0.86;
        b *= 0.86;
    }
    return {qRound(r), qRound(g), qRound(b)};
}

QColor bright(const QColor &color)
{
    double r = color.red();
    double g = color.green();
    double b = color.blue();
    for (int i = 0; i < 12 && luminance(r, g, b) < 0.3; i++)
    {
        r += (255 - r) * 0.25;
        g += (255 - g) * 0.25;
        b += (255 - b) * 0.25;
    }
    return {qRound(r), qRound(g), qRound(b)};
}

/// css cubic-bezier(x1, 0, x2, y2) at x
double bezier(double x1, double y1, double x2, double y2, double x)
{
    const auto at = [](double a, double b, double t) {
        return (3 * a * t * (1 - t) * (1 - t)) + (3 * b * t * t * (1 - t)) +
               (t * t * t);
    };
    double low = 0;
    double high = 1;
    for (int i = 0; i < 24; i++)
    {
        const auto t = (low + high) / 2;
        (at(x1, x2, t) < x ? low : high) = t;
    }
    return at(y1, y2, (low + high) / 2);
}

enum class Ease : uint8_t { Linear, In, Out, InOut };

/// An ease that moves in whole steps
double eased(Ease ease, int steps, double x)
{
    const auto at = std::floor(std::clamp(x, 0.0, 1.0) * steps) / steps;
    switch (ease)
    {
        case Ease::In:
            return bezier(0.42, 0, 1, 1, at);
        case Ease::Out:
            return bezier(0, 0, 0.58, 1, at);
        case Ease::InOut:
            return bezier(0.42, 0, 0.58, 1, at);
        case Ease::Linear:
            break;
    }
    return at;
}

double mix(double from, double to, double share)
{
    return from + ((to - from) * share);
}

/// How far into its loop something is, nullopt before it starts
std::optional<double> progress(double secs, double delay, double length)
{
    if (secs < delay)
    {
        return std::nullopt;
    }
    return std::fmod(secs - delay, length) / length;
}

QImage pixels(const QStringList &rows)
{
    QImage image(static_cast<int>(rows.first().size()),
                 static_cast<int>(rows.size()),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    for (int y = 0; y < image.height(); y++)
    {
        for (int x = 0; x < image.width(); x++)
        {
            if (rows[y][x] == u'#')
            {
                image.setPixelColor(x, y, Qt::white);
            }
        }
    }
    return image;
}

const QImage &snowflake()
{
    static const auto image =
        pixels({u"...#..."_s, u".#.#.#."_s, u"..###.."_s, u"#######"_s,
                u"..###.."_s, u".#.#.#."_s, u"...#..."_s});
    return image;
}

const QImage &sparkle()
{
    static const auto image =
        pixels({u"...#..."_s, u"...#..."_s, u"..###.."_s, u"#######"_s,
                u"..###.."_s, u"...#..."_s, u"...#..."_s});
    return image;
}

QPainterPath heart()
{
    QPainterPath path;
    path.moveTo(4.5, 8.5);
    path.cubicTo(4.5, 8.5, 0, 5.6, 0, 2.6);
    path.cubicTo(0, 0.4, 3.2, -0.7, 4.5, 1.6);
    path.cubicTo(5.8, -0.7, 9, 0.4, 9, 2.6);
    path.cubicTo(9, 5.6, 4.5, 8.5, 4.5, 8.5);
    path.closeSubpath();
    return path;
}

QPainterPath star()
{
    QPainterPath path;
    path.addPolygon(QPolygonF({{0.5, 0},
                               {0.62, 0.38},
                               {1, 0.5},
                               {0.62, 0.62},
                               {0.5, 1},
                               {0.38, 0.62},
                               {0, 0.5},
                               {0.38, 0.38}}));
    path.closeSubpath();
    return path;
}

void boxBlur(QImage &image, int radius)
{
    if (radius < 1)
    {
        return;
    }
    const auto pass = [radius](QRgb *first, int count, qsizetype stride) {
        thread_local std::vector<QRgb> line;
        line.resize(static_cast<size_t>(count));
        for (int i = 0; i < count; i++)
        {
            line[static_cast<size_t>(i)] = first[i * stride];
        }
        const auto at = [&](int i) {
            return line[static_cast<size_t>(std::clamp(i, 0, count - 1))];
        };
        const auto size = (2 * radius) + 1;
        int r = 0;
        int g = 0;
        int b = 0;
        for (int i = -radius; i <= radius; i++)
        {
            r += qRed(at(i));
            g += qGreen(at(i));
            b += qBlue(at(i));
        }
        for (int i = 0; i < count; i++)
        {
            first[i * stride] = qRgb(r / size, g / size, b / size);
            const auto in = at(i + radius + 1);
            const auto out = at(i - radius);
            r += qRed(in) - qRed(out);
            g += qGreen(in) - qGreen(out);
            b += qBlue(in) - qBlue(out);
        }
    };
    auto *bits = reinterpret_cast<QRgb *>(image.bits());
    const auto stride = image.bytesPerLine() / 4;
    // three box blurs look like a gaussian one
    for (int i = 0; i < 3; i++)
    {
        for (int y = 0; y < image.height(); y++)
        {
            pass(bits + (y * stride), image.width(), 1);
        }
        for (int x = 0; x < image.width(); x++)
        {
            pass(bits + x, image.height(), stride);
        }
    }
}

QPainterPath roundedRing(const QRectF &outer, double radius, double width)
{
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    path.addRoundedRect(outer, radius, radius);
    const auto inner = outer.adjusted(width, width, -width, -width);
    const auto rounding = std::max(0.0, radius - width);
    path.addRoundedRect(inner, rounding, rounding);
    return path;
}

/// repeating-linear-gradient(`angle`deg), `period` px long
QLinearGradient repeating(double angle, double period, double shift,
                          const QGradientStops &stops)
{
    const auto radians = angle * std::numbers::pi / 180;
    const QPointF along(std::sin(radians), -std::cos(radians));
    QLinearGradient gradient(QPointF(shift, 0),
                             QPointF(shift, 0) + (along * period));
    gradient.setSpread(QGradient::RepeatSpread);
    gradient.setStops(stops);
    return gradient;
}

/// `color` with no alpha. Fading to plain transparent would go through black.
QColor clear(QColor color)
{
    color.setAlpha(0);
    return color;
}

}  // namespace

QColor parseCssColor(const QString &text)
{
    const auto value = text.trimmed();
    if (value.startsWith(u'#'))
    {
        // the alpha is last in css, first in Qt
        if (value.size() == 9)
        {
            QColor color(value.first(7));
            color.setAlpha(value.sliced(7).toInt(nullptr, 16));
            return color;
        }
        return {value};
    }
    if (value.startsWith(u"rgb"_s))
    {
        const auto open = value.indexOf(u'(');
        const auto close = value.indexOf(u')');
        const auto parts = value.mid(open + 1, close - open - 1).split(u',');
        if (open < 0 || parts.size() < 3)
        {
            return {};
        }
        QColor color(std::clamp(qRound(parts[0].toDouble()), 0, 255),
                     std::clamp(qRound(parts[1].toDouble()), 0, 255),
                     std::clamp(qRound(parts[2].toDouble()), 0, 255));
        if (parts.size() > 3)
        {
            color.setAlphaF(
                std::clamp(parts[3].trimmed().toFloat(), 0.F, 1.F));
        }
        return color;
    }
    return value == u"transparent"_s ? QColor(255, 255, 255, 0) : QColor{};
}

QLineF cssGradientLine(const QRectF &rect, double angle)
{
    const auto radians = angle * std::numbers::pi / 180;
    const QPointF along(std::sin(radians), -std::cos(radians));
    const auto half = (std::abs(rect.width() * along.x()) +
                       std::abs(rect.height() * along.y())) /
                      2;
    return {rect.center() - (along * half), rect.center() + (along * half)};
}

std::optional<CardStyle> parseCardStyle(const QJsonObject &theme)
{
    if (theme.isEmpty())
    {
        return std::nullopt;
    }

    const auto color = [&](const char *key, const char *fallback) {
        const auto parsed =
            parseCssColor(theme[QLatin1String(key)].toString());
        return parsed.isValid() ? parsed : QColor(QLatin1String(fallback));
    };
    const auto choice = [&](const char *key) {
        const auto id = theme[QLatin1String(key)].toString();
        return id == u"none"_s ? QString{} : id;
    };

    CardStyle style;
    style.c1 = color("c1", "#a970ff");
    style.c2 = color("c2", "#4fa8ff");
    style.coloursOn = theme["coloursOn"_L1].toBool(true);
    style.pattern = choice("pattern");
    if (!art()["patterns"_L1].toObject().contains(style.pattern))
    {
        style.pattern.clear();
    }
    style.patternColor = color("patternColor", "#ffffff");
    style.patternStrength =
        std::clamp(theme["patternStrength"_L1].toInt(2), 1, 3);
    style.particles = choice("particles");
    style.border = choice("border");
    if (style.border != u"neon"_s &&
        !art()["borders"_L1].toObject().contains(style.border))
    {
        style.border.clear();
    }
    style.glint = choice("glint");
    style.glintStyle = theme["glintStyle"_L1].toString(u"enchanted"_s);
    style.scene = choice("scene");
    style.brightness =
        std::clamp(theme["bgBright"_L1].toDouble(100), 40.0, 100.0);
    style.blur = std::clamp(theme["bgBlur"_L1].toDouble(0), 0.0, 12.0);
    if (const auto radius = theme["boxRadius"_L1]; radius.isDouble())
    {
        style.radius = std::clamp(radius.toDouble(), 0.0, 32.0);
    }
    return style;
}

CardPainter::CardPainter(CardStyle style)
    : style_(std::move(style))
{
}

CardPainter::~CardPainter() = default;

const CardStyle &CardPainter::style() const
{
    return this->style_;
}

bool CardPainter::moves() const
{
    return !this->style_.particles.isEmpty() || !this->style_.glint.isEmpty() ||
           (this->scene_ && this->scene_->moves());
}

bool CardPainter::borderMoves() const
{
    return this->hasBorder();
}

bool CardPainter::hasBorder() const
{
    return !this->style_.border.isEmpty();
}

int CardPainter::margin() const
{
    if (!this->hasBorder())
    {
        return 0;
    }
    return static_cast<int>(
        this->style_.border == u"neon"_s ? NEON_WIDTH + NEON_GLOW
                                         : BORDER_WIDTH);
}

QImage CardPainter::background(QSize size, qreal scale, double secs,
                               const QColor &base)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(base);
    QPainter painter(&image);
    const QRectF rect(QPointF{}, QSizeF(size));
    const auto brightness = this->style_.brightness / 100;

    if (!this->style_.scene.isEmpty() && !this->scene_ && !size.isEmpty())
    {
        this->scene_ = CardScene::load(
            this->style_.scene,
            static_cast<double>(size.height()) / size.width());
        if (!this->scene_)
        {
            // newer than this build
            this->style_.scene.clear();
        }
    }

    if (this->scene_)
    {
        // cover, three quarters down
        const auto &picture = this->scene_->render(secs);
        const auto zoom = std::max(rect.width() / picture.width(),
                                   rect.height() / picture.height());
        const QSizeF drawn = QSizeF(picture.size()) * zoom;
        const QRectF target(
            QPointF((rect.width() - drawn.width()) / 2,
                    (rect.height() - drawn.height()) * 0.75),
            drawn);
        const auto blur = this->style_.blur * scale;
        if (blur > 0)
        {
            QImage half(size / 2, QImage::Format_ARGB32_Premultiplied);
            {
                QPainter inner(&half);
                inner.scale(0.5, 0.5);
                inner.drawImage(target, picture);
            }
            // box radius whose three passes match the css one, at half size
            boxBlur(half, std::max(1, qRound((blur / 2) * 0.94)));
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(rect, half);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        }
        else
        {
            painter.drawImage(target, picture);
        }
        if (this->scene_->washed())
        {
            painter.fillRect(rect, QColor(9, 8, 13, 184));
        }
    }
    else
    {
        this->paintColours(painter, rect);
    }
    if (brightness < 1 && (this->scene_ || this->style_.coloursOn))
    {
        painter.fillRect(rect, QColor(0, 0, 0, qRound(255 * (1 - brightness))));
    }

    if (!this->style_.pattern.isEmpty())
    {
        this->paintPattern(painter, rect, scale);
    }
    if (!this->style_.particles.isEmpty())
    {
        this->paintParticles(painter, rect, scale, secs);
    }
    if (!this->style_.glint.isEmpty())
    {
        this->paintGlint(painter, rect, scale, secs);
    }

    // keeps the text readable
    painter.fillRect(rect, QColor(10, 9, 14, 107));
    return image;
}

void CardPainter::paintColours(QPainter &painter, const QRectF &rect) const
{
    if (!this->style_.coloursOn)
    {
        painter.fillRect(rect, QColor(244, 242, 255, 10));
        return;
    }
    // bigger than the card on the site too
    const QRectF whole(rect.topLeft(), rect.size() * 2.2);
    const auto line = cssGradientLine(whole, 125);
    auto a = deep(this->style_.c1);
    auto b = deep(this->style_.c2);
    a.setAlphaF(0.96F);
    b.setAlphaF(0.96F);
    QLinearGradient gradient(line.p1(), line.p2());
    gradient.setStops({{0, a}, {0.5, b}, {1, a}});
    painter.fillRect(rect, gradient);
}

void CardPainter::paintPattern(QPainter &painter, const QRectF &rect,
                               qreal scale)
{
    if (this->patternTile_.isNull() || this->patternScale_ != scale)
    {
        const auto tile =
            art()["patterns"_L1][this->style_.pattern].toObject();
        const auto size = tile["size"_L1].toInt();
        auto svg = tile["svg"_L1].toString();
        svg.replace(u"#ffffff"_s, this->style_.patternColor.name());
        const auto side = std::max(1, qRound(size * scale));
        this->patternTile_ =
            QImage(side, side, QImage::Format_ARGB32_Premultiplied);
        this->patternTile_.fill(Qt::transparent);
        this->patternScale_ = scale;

        QSvgRenderer renderer(
            u"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %1 %1\">%2</svg>"_s
                .arg(size)
                .arg(svg)
                .toUtf8());
        QPainter inner(&this->patternTile_);
        inner.setRenderHint(QPainter::Antialiasing);
        renderer.render(&inner);
    }
    painter.save();
    painter.setOpacity(
        art()["strength"_L1][this->style_.patternStrength].toDouble(0.2));
    painter.fillRect(rect, QBrush(this->patternTile_));
    painter.restore();
}

void CardPainter::paintParticles(QPainter &painter, const QRectF &rect,
                                 qreal scale, double secs) const
{
    const auto &kind = this->style_.particles;
    const auto unit = scale * PARTICLE_ZOOM;
    painter.save();
    painter.setClipRect(rect);
    painter.setRenderHint(QPainter::Antialiasing);

    // drawn around the middle of a `size` px box whose corner is at x, y
    const auto place = [&](double x, double y, double size, double grow,
                           double turn) {
        painter.save();
        painter.translate(x, y);
        painter.scale(unit, unit);
        painter.translate(size / 2, size / 2);
        painter.rotate(turn);
        painter.scale(grow, grow);
        painter.translate(-size / 2, -size / 2);
    };
    // up and away, from below the bottom edge
    struct Rise {
        double size;
        double below;
        double secs;
        Ease ease;
        int fade;
        int all;
    };
    const auto rise = [&](const Rise &r, double at, double x, auto &&draw) {
        const auto fade = static_cast<double>(r.fade) / r.all;
        const auto opacity =
            at < fade
                ? mix(0, 0.85, eased(r.ease, r.fade, at / fade))
                : mix(0.85, 0,
                      eased(r.ease, r.all - r.fade, (at - fade) / (1 - fade)));
        const auto way = eased(r.ease, r.fade, at);
        painter.setOpacity(opacity);
        place(x - (10 * way * unit),
              rect.height() + ((r.below - r.size - (120 * way)) * unit),
              r.size, mix(0.8, 1.1, way), 0);
        draw();
        painter.restore();
    };

    for (size_t i = 0; i < 12; i++)
    {
        const auto x = SPOTS[i % SPOTS.size()] / 100 * rect.width();
        const auto delay =
            std::fmod(static_cast<double>(i) * 25 / 30, 6);
        if (kind == u"sparkles"_s)
        {
            const auto at = progress(secs, delay, 3.2);
            if (!at)
            {
                continue;
            }
            const auto way =
                *at < 0.5 ? eased(Ease::InOut, 48, *at * 2)
                          : 1 - eased(Ease::InOut, 48, (*at - 0.5) * 2);
            const auto top =
                std::floor((SPOTS[(i * 7) % SPOTS.size()] * 0.8) + 6) / 100;
            painter.setOpacity(0.95 * way);
            place(x, top * rect.height(), 7, mix(0.4, 1, way), 45 * way);
            painter.scale(7, 7);
            painter.fillPath(star(), Qt::white);
            painter.restore();
        }
        else if (kind == u"snow"_s)
        {
            const auto at = progress(secs, delay, 9);
            if (!at)
            {
                continue;
            }
            const auto way = eased(Ease::Linear, 27, *at);
            painter.setOpacity(
                *at < 0.1
                    ? mix(0, 0.9, eased(Ease::Linear, 27, *at / 0.1))
                    : mix(0.9, 0,
                          eased(Ease::Linear, 243, (*at - 0.1) / 0.9)));
            place(x + (14 * way * unit), ((140 * way) - 8) * unit, 7, 1, 0);
            painter.drawImage(QRectF(0, 0, 7, 7), snowflake());
            painter.restore();
        }
        else if (kind == u"hearts"_s)
        {
            if (const auto at = progress(secs, delay, 6))
            {
                rise({9, 10, 6, Ease::In, 27, 180}, *at, x, [&] {
                    painter.fillPath(heart(), QColor(0xff, 0x7e, 0xb6));
                });
            }
        }
        else if (kind == u"embers"_s)
        {
            if (const auto at = progress(secs, delay, 4.2))
            {
                rise({3, 6, 4.2, Ease::Out, 19, 126}, *at, x, [&] {
                    QRadialGradient glow(1.5, 1.5, 6);
                    glow.setColorAt(0, QColor(0xff, 0x7a, 0x18, 200));
                    glow.setColorAt(1, QColor(0xff, 0x7a, 0x18, 0));
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(glow);
                    painter.drawEllipse(QPointF(1.5, 1.5), 6, 6);
                    painter.setBrush(QColor(0xff, 0xb3, 0x47));
                    painter.drawEllipse(QRectF(0, 0, 3, 3));
                });
            }
        }
        else if (kind == u"bubbles"_s)
        {
            if (const auto at = progress(secs, delay, 6.5))
            {
                rise({9, 12, 6.5, Ease::InOut, 29, 195}, *at, x, [&] {
                    painter.setBrush(Qt::NoBrush);
                    painter.setPen(QPen(QColor(255, 255, 255, 179), 1.2));
                    painter.drawEllipse(QRectF(0.6, 0.6, 7.8, 7.8));
                });
            }
        }
    }
    painter.restore();
}

void CardPainter::paintGlint(QPainter &painter, const QRectF &rect,
                             qreal scale, double secs)
{
    auto a = bright(this->style_.c1);
    auto b = bright(this->style_.c2);
    if (const auto pair =
            art()["glints"_L1][this->style_.glint].toArray();
        pair.size() == 2)
    {
        a = parseCssColor(pair[0].toString());
        b = parseCssColor(pair[1].toString());
    }
    const auto &kind = this->style_.glintStyle;
    const auto tint = [&](const QRectF &area) {
        const auto line = cssGradientLine(area, 115);
        QLinearGradient gradient(line.p1(), line.p2());
        gradient.setStops({{0, a}, {1, b}});
        return gradient;
    };

    if (kind == u"sparkles"_s)
    {
        painter.save();
        for (size_t i = 0; i < 14; i++)
        {
            const auto at =
                progress(secs, std::fmod(static_cast<double>(i) * 22 / 30, 3),
                         i % 3 == 0 ? 4.2 : 3);
            // one size per step: from, scale, opacity
            constexpr std::array<std::array<double, 3>, 6> STEPS{{
                {0.06, 1.0 / 3, 0.8},
                {0.12, 2.0 / 3, 1},
                {0.18, 1, 1},
                {0.24, 2.0 / 3, 1},
                {0.30, 1.0 / 3, 0.8},
                {0.36, 0, 0},
            }};
            auto step = STEPS.end();
            for (auto s = STEPS.begin(); at && s != STEPS.end(); s++)
            {
                step = *at >= (*s)[0] ? s : step;
            }
            if (step == STEPS.end() || (*step)[2] == 0)
            {
                continue;
            }
            const QPointF middle(
                (SPOTS[(i * 5) % SPOTS.size()] / 100 * rect.width()) +
                    (0.5 * scale),
                (std::floor((SPOTS[((i * 7) + 3) % SPOTS.size()] * 0.9) + 4) /
                 100 * rect.height()) +
                    (0.5 * scale));
            const auto side = 21 * scale * (*step)[1];
            auto image = sparkle();
            {
                QPainter inner(&image);
                inner.setCompositionMode(QPainter::CompositionMode_SourceIn);
                inner.fillRect(image.rect(), tint(image.rect()));
            }
            painter.setOpacity((*step)[2]);
            painter.drawImage(QRectF(middle - QPointF(side / 2, side / 2),
                                     QSizeF(side, side)),
                              image);
        }
        painter.restore();
        return;
    }

    // soft, so half the size is plenty. the pixels need sharp edges
    const auto shrink = kind == u"pixels"_s ? 1.0 : 0.5;
    const auto size = (rect.size() * shrink).toSize().expandedTo({1, 1});
    if (this->glintLayer_.size() != size)
    {
        this->glintLayer_ = QImage(size, QImage::Format_ARGB32_Premultiplied);
    }
    this->glintLayer_.fill(Qt::transparent);
    {
        QPainter layer(&this->glintLayer_);
        layer.scale(shrink, shrink);

        const auto loop = [&](double length) {
            return std::floor(std::fmod(secs, length) * 30) / (length * 30);
        };
        const auto stripes = [&](double angle, double period, double length,
                                 double opacity, const QGradientStops &stops) {
            const auto shift =
                period / std::sin(angle * std::numbers::pi / 180);
            layer.setOpacity(opacity);
            layer.fillRect(rect, repeating(angle, period * scale,
                                           shift * loop(length) * scale,
                                           stops));
        };

        if (kind == u"cross"_s)
        {
            const auto line = [](const QColor &c) {
                return QGradientStops{{0, clear(c)},         {12 / 28.0, clear(c)},
                                      {13 / 28.0, c},        {14.5 / 28, c},
                                      {15.5 / 28, clear(c)}, {1, clear(c)}};
            };
            stripes(45, 28, 6, 0.35, line(a));
            stripes(135, 28, 6, 0.35, line(b));
        }
        else if (kind == u"streaks"_s)
        {
            stripes(115, 220, 6, 0.45,
                    {{0, clear(a)},
                     {60 / 220.0, a},
                     {119.9 / 220, clear(a)},
                     {120 / 220.0, clear(b)},
                     {150 / 220.0, b},
                     {200 / 220.0, clear(b)},
                     {1, clear(b)}});
        }
        else if (kind == u"sweep"_s)
        {
            const auto at = std::fmod(secs, 4) / 4;
            const auto way =
                at < 0.55 ? eased(Ease::InOut, 132, at / 0.55) : 1;
            const auto width = rect.width() * 3;
            const QRectF wide(
                -rect.width() + (width * mix(-0.4, 0.4, way)), 0, width,
                rect.height());
            const auto line = cssGradientLine(wide, 115);
            QLinearGradient gradient(line.p1(), line.p2());
            gradient.setStops({{0, clear(a)},
                               {0.4, clear(a)},
                               {0.46, a},
                               {0.5, b},
                               {0.54, a},
                               {0.6, clear(a)},
                               {1, clear(a)}});
            layer.setOpacity(0.75);
            layer.fillRect(rect, gradient);
        }
        else if (kind == u"pixels"_s)
        {
            static const QImage near(u":/badgehq/card/rain-a.png"_s);
            static const QImage far(u":/badgehq/card/rain-b.png"_s);
            const auto fall = [&](const QImage &tile, double length,
                                  double opacity) {
                QBrush brush(tile);
                const auto cell = 5 * scale;
                const auto down =
                    std::floor(std::fmod(secs, length) / length * 48) * cell;
                brush.setTransform(
                    QTransform::fromTranslate(0, down).scale(cell, cell));
                layer.setOpacity(opacity);
                layer.fillRect(rect, brush);
            };
            fall(near, 4.8, 0.9);
            fall(far, 8.4, 0.45);
        }
        else
        {
            static const QImage front(u":/badgehq/card/waves-a.png"_s);
            static const QImage back(u":/badgehq/card/waves-b.png"_s);
            layer.setRenderHint(QPainter::SmoothPixmapTransform);
            // each is turn, sway at every quarter of the loop
            using Path = std::array<std::array<double, 2>, 5>;
            const auto drift = [&](const QImage &tile, const Path &path,
                                   double way, double length, int steps,
                                   double opacity) {
                const auto at = std::fmod(secs, length) / length * 4;
                const auto leg = std::min(static_cast<size_t>(at), size_t{3});
                const auto share = eased(Ease::InOut, steps,
                                         at - static_cast<double>(leg));
                const auto &from = path[leg];
                const auto &to = path[leg + 1];
                const auto along =
                    (static_cast<double>(leg) + share) * 65 * way;
                // the layer is 70% bigger on every side, turned round its middle
                const auto middle = rect.center();
                layer.save();
                layer.translate(middle);
                layer.rotate(mix(from[0], to[0], share));
                layer.translate(along * scale,
                                mix(from[1], to[1], share) * scale);
                layer.translate(-rect.width() * 1.2, -rect.height() * 1.2);
                layer.scale(scale, scale);
                layer.setOpacity(opacity);
                layer.fillRect(QRectF(QPointF{},
                                      rect.size() * 2.4 / scale),
                               QBrush(tile));
                layer.restore();
            };
            drift(front,
                  {{{-32, 0}, {-24, 18}, {-34, 0}, {-40, -18}, {-32, 0}}}, 1,
                  10, 75, 0.9);
            drift(back, {{{24, 0}, {31, -20}, {20, 0}, {16, 20}, {24, 0}}},
                  -1, 14, 105, 0.7);
        }

        // the textures are white
        if (kind != u"cross"_s && kind != u"streaks"_s && kind != u"sweep"_s)
        {
            layer.setOpacity(1);
            layer.setCompositionMode(QPainter::CompositionMode_SourceIn);
            layer.fillRect(rect, tint(rect));
        }
    }

    painter.save();
    painter.setCompositionMode(QPainter::CompositionMode_Screen);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, shrink < 1);
    painter.drawImage(rect, this->glintLayer_);
    painter.restore();
}

void CardPainter::paintBorder(QPainter &painter, const QRectF &card,
                              qreal radius, qreal scale, double secs) const
{
    if (!this->hasBorder())
    {
        return;
    }
    const auto c1 = bright(this->style_.c1);
    const auto c2 = bright(this->style_.c2);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);

    if (this->style_.border == u"neon"_s)
    {
        const auto at = std::fmod(secs, 2.6) / 2.6;
        const auto way = at < 0.5 ? eased(Ease::InOut, 39, at * 2)
                                  : 1 - eased(Ease::InOut, 39, (at - 0.5) * 2);
        painter.setOpacity(painter.opacity() * mix(0.75, 1, way));
        const auto width = NEON_WIDTH * scale;
        const auto outer = card.adjusted(-width, -width, width, width);
        // the glow a blurred shadow gives, a pixel at a time
        const auto glow = [&](const QRectF &edge, double rounding,
                              double blur, double way) {
            const auto count = qCeil(blur * scale);
            for (int i = 0; i < count; i++)
            {
                auto shade = c1;
                shade.setAlphaF(static_cast<float>(
                    0.5 * std::erfc((i + 0.5) /
                                    (blur * scale / 2 * std::numbers::sqrt2))));
                const auto out = way > 0 ? i + 1 : -i;
                painter.fillPath(
                    roundedRing(edge.adjusted(-out, -out, out, out),
                                std::max(0.0, rounding + out), 1),
                    shade);
            }
        };
        glow(outer, radius + width, NEON_GLOW, 1);
        glow(card, radius, 10, -1);
        painter.fillPath(roundedRing(outer, radius + width, width), c1);
        painter.restore();
        return;
    }

    const auto fx = art()["borders"_L1][this->style_.border].toObject();
    const auto tile = fx["tile"_L1].toDouble() * scale;
    const auto length = fx["secs"_L1].toDouble();
    if (tile <= 0 || length <= 0)
    {
        painter.restore();
        return;
    }
    const auto colours = fx["colours"_L1].toArray();
    const auto at = fx["at"_L1].toArray();
    const auto count = static_cast<double>(colours.size());
    const auto colour = [&](qsizetype i) {
        const auto name = colours[i].toString();
        return name == u"C1"_s ? c1 : name == u"C2"_s ? c2 : parseCssColor(name);
    };
    QGradientStops stops;
    for (qsizetype i = 0; i < colours.size(); i++)
    {
        const auto place = static_cast<double>(i);
        if (fx["stripes"_L1].toBool())
        {
            // hard edges
            stops.append({(place / count) + (i == 0 ? 0 : 0.0001), colour(i)});
            stops.append({(place + 1) / count, colour(i)});
        }
        else
        {
            stops.append({at.isEmpty() ? place / (count - 1)
                                       : at[i].toDouble(),
                          colour(i)});
        }
    }

    const auto width = BORDER_WIDTH * scale;
    const auto outer = card.adjusted(-width, -width, width, width);
    const auto shift = std::floor(std::fmod(secs, length) * 30) /
                       (length * 30) * tile;
    // the colour at x, y is the one at (x - y) / tile
    const auto start = outer.topLeft() + QPointF(shift, 0);
    QLinearGradient gradient(start, start + QPointF(tile / 2, -tile / 2));
    gradient.setSpread(QGradient::RepeatSpread);
    gradient.setStops(stops);
    painter.fillPath(roundedRing(outer, radius + width, width), gradient);
    painter.restore();
}

}  // namespace chatterino::badgehq
