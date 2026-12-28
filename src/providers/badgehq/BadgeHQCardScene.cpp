#include "providers/badgehq/BadgeHQCardStyle.hpp"

#include <QFile>
#include <QHash>
#include <QPainterPath>
#include <QRadialGradient>
#include <QXmlStreamReader>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace chatterino::badgehq {
namespace {

// drawn to these shapes, height / width times 10
constexpr std::array ASPECTS{10, 12, 14, 16, 18, 20};

double number(QStringView text, double fallback)
{
    bool ok = false;
    const auto value = text.toDouble(&ok);
    return ok ? value : fallback;
}

/// The art only uses M, h, v and z
QPainterPath parsePath(QStringView text)
{
    QPainterPath path;
    qsizetype at = 0;
    const auto next = [&] {
        while (at < text.size() && (text[at] == u' ' || text[at] == u','))
        {
            at++;
        }
        const auto from = at;
        while (at < text.size() &&
               (text[at].isDigit() || text[at] == u'.' ||
                (text[at] == u'-' && at == from)))
        {
            at++;
        }
        return number(text.mid(from, at - from), 0);
    };

    while (at < text.size())
    {
        const auto command = text[at++].unicode();
        switch (command)
        {
            case u'M': {
                const auto x = next();
                path.moveTo(x, next());
                break;
            }
            case u'h':
                path.lineTo(path.currentPosition() + QPointF(next(), 0));
                break;
            case u'v':
                path.lineTo(path.currentPosition() + QPointF(0, next()));
                break;
            case u'z':
                path.closeSubpath();
                break;
            default:
                break;
        }
    }
    return path;
}

struct Animation {
    enum class Target : uint8_t { Fill, Opacity, Move };

    Target target{};
    std::vector<std::array<double, 3>> values;
    double secs = 1;
    double begin = 0;
    bool stepped = false;

    std::optional<std::array<double, 3>> at(double now) const
    {
        const auto time = now - this->begin;
        if (time < 0 || this->values.empty())
        {
            return std::nullopt;
        }
        const auto part = std::fmod(time, this->secs) / this->secs;
        const auto count = this->values.size();
        if (this->stepped || count == 1)
        {
            return this->values[std::min(
                static_cast<size_t>(part * static_cast<double>(count)),
                count - 1)];
        }
        const auto place = part * static_cast<double>(count - 1);
        const auto from = std::min(static_cast<size_t>(place), count - 2);
        const auto share = place - static_cast<double>(from);
        auto value = this->values[from];
        for (size_t i = 0; i < value.size(); i++)
        {
            value[i] += (this->values[from + 1][i] - value[i]) * share;
        }
        return value;
    }
};

std::optional<Animation> parseAnimation(const QXmlStreamAttributes &attributes)
{
    Animation animation;
    const auto name = attributes.value("attributeName");
    if (name == u"fill")
    {
        animation.target = Animation::Target::Fill;
    }
    else if (name == u"opacity")
    {
        animation.target = Animation::Target::Opacity;
    }
    else if (name == u"transform" && attributes.value("type") == u"translate")
    {
        animation.target = Animation::Target::Move;
    }
    else
    {
        return std::nullopt;
    }

    const auto seconds = [](QStringView text) {
        return number(text.endsWith(u's') ? text.chopped(1) : text, 0);
    };
    animation.secs = seconds(attributes.value("dur"));
    animation.begin = seconds(attributes.value("begin"));
    animation.stepped = attributes.value("calcMode") == u"discrete";
    if (animation.secs <= 0)
    {
        return std::nullopt;
    }

    for (const auto part : attributes.value("values").tokenize(u';'))
    {
        const auto text = part.trimmed();
        if (animation.target == Animation::Target::Fill)
        {
            const auto color = parseCssColor(text.toString());
            animation.values.push_back({
                static_cast<double>(color.red()),
                static_cast<double>(color.green()),
                static_cast<double>(color.blue()),
            });
            continue;
        }
        const auto space = text.indexOf(u' ');
        animation.values.push_back({
            number(space < 0 ? text : text.left(space), 0),
            space < 0 ? 0 : number(text.mid(space + 1).trimmed(), 0),
            0,
        });
    }
    return animation;
}

QPointF parseMove(QStringView text)
{
    const auto open = text.indexOf(u'(');
    const auto close = text.indexOf(u')');
    if (!text.startsWith(u"translate") || open < 0 || close < open)
    {
        return {};
    }
    const auto values = text.mid(open + 1, close - open - 1).toString();
    const auto parts = QString(values).replace(u',', u' ').split(
        u' ', Qt::SkipEmptyParts);
    return {parts.isEmpty() ? 0 : parts[0].toDouble(),
            parts.size() < 2 ? 0 : parts[1].toDouble()};
}

}  // namespace

struct CardScene::Node {
    std::vector<Node> children;
    std::vector<Animation> animations;
    QPainterPath path;
    std::optional<QBrush> fill;
    double fillOpacity = 1;
    double opacity = 1;
    QPointF move;
    std::optional<QRectF> clip;

    /// Anything animated in here
    bool moving = false;
    /// A run of still nodes, drawn once. Can reach outside the backdrop,
    /// some of them slide into it.
    QImage still;
    QPoint stillAt;

    void settle()
    {
        this->moving = !this->animations.empty();
        for (auto &child : this->children)
        {
            child.settle();
            this->moving = this->moving || child.moving;
        }
    }

    /// Only for still nodes
    QRectF bounds() const
    {
        auto rect = this->path.boundingRect();
        for (const auto &child : this->children)
        {
            rect = rect.united(child.bounds());
        }
        return rect.translated(this->move);
    }

    bool recolours() const
    {
        return std::ranges::any_of(this->animations, [](const auto &a) {
            return a.target == Animation::Target::Fill;
        });
    }

    /// Turns runs of still children into pictures
    void flatten(int zoom, const QBrush &inherited)
    {
        // children take the animated colour from here
        if (this->recolours())
        {
            return;
        }
        const auto brush = this->fill.value_or(inherited);
        // sprite strips can be long, but not endless
        constexpr int MOST = 8;
        const QRectF limit(-WIDTH * MOST, -HEIGHT * MOST,
                           WIDTH * MOST * 2, HEIGHT * MOST * 2);
        std::vector<Node> flat;
        for (size_t i = 0; i < this->children.size();)
        {
            if (this->children[i].moving)
            {
                this->children[i].flatten(zoom, brush);
                flat.push_back(std::move(this->children[i++]));
                continue;
            }
            const auto from = i;
            QRectF area;
            for (; i < this->children.size() && !this->children[i].moving; i++)
            {
                area = area.united(this->children[i].bounds());
            }
            area &= limit;
            if (area.isEmpty())
            {
                continue;
            }
            const auto box =
                QRectF(area.topLeft() * zoom, area.size() * zoom)
                    .toAlignedRect();
            Node run;
            run.stillAt = box.topLeft();
            run.still =
                QImage(box.size(), QImage::Format_ARGB32_Premultiplied);
            run.still.fill(Qt::transparent);
            QPainter painter(&run.still);
            painter.translate(-box.topLeft());
            painter.scale(zoom, zoom);
            for (auto j = from; j < i; j++)
            {
                this->children[j].draw(painter, 0, brush);
            }
            painter.end();
            flat.push_back(std::move(run));
        }
        this->children = std::move(flat);
    }

    void draw(QPainter &painter, double secs, const QBrush &inherited) const
    {
        if (!this->still.isNull())
        {
            const QPointF at{painter.transform().dx(),
                             painter.transform().dy()};
            painter.save();
            painter.resetTransform();
            painter.drawImage(QPoint(qRound(at.x()), qRound(at.y())) +
                                  this->stillAt,
                              this->still);
            painter.restore();
            return;
        }

        auto brush = this->fill.value_or(inherited);
        auto alpha = this->opacity;
        auto offset = this->move;
        for (const auto &animation : this->animations)
        {
            const auto value = animation.at(secs);
            if (!value)
            {
                continue;
            }
            switch (animation.target)
            {
                case Animation::Target::Fill:
                    brush = QColor(qRound((*value)[0]), qRound((*value)[1]),
                                   qRound((*value)[2]));
                    break;
                case Animation::Target::Opacity:
                    alpha = (*value)[0];
                    break;
                case Animation::Target::Move:
                    offset = {(*value)[0], (*value)[1]};
                    break;
            }
        }
        if (alpha <= 0)
        {
            return;
        }

        const bool changes =
            alpha < 1 || !offset.isNull() || this->clip.has_value();
        if (changes)
        {
            painter.save();
            painter.translate(offset);
            if (this->clip)
            {
                painter.setClipRect(*this->clip, Qt::IntersectClip);
            }
        }

        if (!this->path.isEmpty())
        {
            const auto before = painter.opacity();
            painter.setOpacity(before * alpha * this->fillOpacity);
            painter.fillPath(this->path, brush);
            painter.setOpacity(before);
        }
        else if (alpha < 1 && this->children.size() > 1)
        {
            // fades as one picture, not piece by piece
            const auto *device = painter.device();
            QImage layer(device->width(), device->height(),
                         QImage::Format_ARGB32_Premultiplied);
            layer.fill(Qt::transparent);
            {
                QPainter inner(&layer);
                inner.setTransform(painter.transform());
                for (const auto &child : this->children)
                {
                    child.draw(inner, secs, brush);
                }
            }
            painter.setOpacity(painter.opacity() * alpha);
            painter.resetTransform();
            painter.drawImage(0, 0, layer);
        }
        else
        {
            if (alpha < 1)
            {
                painter.setOpacity(painter.opacity() * alpha);
            }
            for (const auto &child : this->children)
            {
                child.draw(painter, secs, brush);
            }
        }

        if (changes)
        {
            painter.restore();
        }
    }
};

CardScene::CardScene() = default;
CardScene::~CardScene() = default;

std::unique_ptr<CardScene> CardScene::load(const QString &id, double aspect)
{
    if (!std::ranges::all_of(id, [](QChar c) {
            return c.isLower() || c.isDigit() || c == u'-';
        }))
    {
        return nullptr;
    }

    const auto open = [](const QString &name) {
        QFile file(QStringLiteral(":/badgehq/card/scenes/%1.svg").arg(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
    };
    bool washed = true;
    auto svg = open(id);
    if (svg.isEmpty())
    {
        const auto shape = *std::ranges::min_element(
            ASPECTS, {}, [&](int a) {
                return std::abs(a - (aspect * 10));
            });
        svg = open(QStringLiteral("%1_%2").arg(id).arg(shape));
        washed = false;
    }
    auto scene = parse(svg);
    if (scene)
    {
        scene->washed_ = washed;
    }
    return scene;
}

std::unique_ptr<CardScene> CardScene::parse(const QByteArray &svg)
{
    if (svg.isEmpty())
    {
        return nullptr;
    }

    QHash<QString, QBrush> gradients;
    QHash<QString, QRectF> clips;
    QString definition;
    QRadialGradient gradient;
    // whole pixels can be drawn at 1x, the rest needs more room
    bool fine = false;

    int height = HEIGHT;
    Node root;
    std::vector<Node> open;
    const auto parent = [&]() -> Node & {
        return open.empty() ? root : open.back();
    };
    const auto reference = [](QStringView value) {
        // url(#id)
        return value.mid(5, value.size() - 6).toString();
    };
    const auto whole = [](double value) {
        return value == std::floor(value);
    };

    QXmlStreamReader xml(svg);
    while (!xml.atEnd())
    {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::EndElement)
        {
            const auto name = xml.name();
            if (name == u"clipPath")
            {
                definition.clear();
            }
            else if (name == u"radialGradient")
            {
                gradients.insert(definition, QBrush(gradient));
                definition.clear();
            }
            else if (!open.empty() &&
                     (name == u"g" || name == u"path" || name == u"rect") &&
                     definition.isEmpty())
            {
                auto node = std::move(open.back());
                open.pop_back();
                parent().children.push_back(std::move(node));
            }
            continue;
        }
        if (token != QXmlStreamReader::StartElement)
        {
            continue;
        }

        const auto name = xml.name();
        const auto attributes = xml.attributes();
        const auto value = [&](const char *key, double fallback) {
            return number(attributes.value(QLatin1String(key)), fallback);
        };

        if (name == u"svg")
        {
            const auto box = attributes.value("viewBox").toString().split(u' ');
            if (box.size() == 4 && box[3].toInt() > 0)
            {
                height = box[3].toInt();
            }
        }
        else if (name == u"radialGradient")
        {
            definition = attributes.value("id").toString();
            gradient = QRadialGradient(value("cx", 0.5), value("cy", 0.5),
                                       value("r", 0.5));
            gradient.setCoordinateMode(QGradient::ObjectMode);
            fine = true;
        }
        else if (name == u"stop")
        {
            auto color =
                parseCssColor(attributes.value("stop-color").toString());
            color.setAlphaF(static_cast<float>(value("stop-opacity", 1)));
            gradient.setColorAt(std::clamp(value("offset", 0), 0.0, 1.0),
                                color);
        }
        else if (name == u"clipPath")
        {
            definition = attributes.value("id").toString();
        }
        else if (name == u"animate" || name == u"animateTransform")
        {
            if (auto animation = parseAnimation(attributes))
            {
                if (animation->target == Animation::Target::Move)
                {
                    fine = fine || std::ranges::any_of(
                                       animation->values, [&](const auto &v) {
                                           return !whole(v[0]) || !whole(v[1]);
                                       });
                }
                parent().animations.push_back(std::move(*animation));
            }
        }
        else if (name == u"g" || name == u"path" || name == u"rect")
        {
            if (!definition.isEmpty())
            {
                clips.insert(definition,
                             QRectF(value("x", 0), value("y", 0),
                                    value("width", 0), value("height", 0)));
                continue;
            }

            Node node;
            if (name == u"path")
            {
                node.path = parsePath(attributes.value("d"));
            }
            else if (name == u"rect")
            {
                node.path.addRect(value("x", 0), value("y", 0),
                                  value("width", 0), value("height", 0));
            }
            for (int i = 0; !fine && i < node.path.elementCount(); i++)
            {
                const auto point = node.path.elementAt(i);
                fine = !whole(point.x) || !whole(point.y);
            }

            const auto fill = attributes.value("fill");
            if (fill.startsWith(u"url("))
            {
                node.fill = gradients.value(reference(fill));
            }
            else if (!fill.isEmpty())
            {
                node.fill = parseCssColor(fill.toString());
            }
            node.fillOpacity = value("fill-opacity", 1);
            node.opacity = value("opacity", 1);
            node.move = parseMove(attributes.value("transform"));
            fine = fine || !whole(node.move.x()) || !whole(node.move.y());
            if (const auto clip = attributes.value("clip-path");
                !clip.isEmpty())
            {
                node.clip = clips.value(reference(clip));
            }
            open.push_back(std::move(node));
        }
    }
    if (xml.hasError() || root.children.empty())
    {
        return nullptr;
    }

    // private constructor
    std::unique_ptr<CardScene> scene(new CardScene);
    scene->zoom_ = fine ? 4 : 1;
    scene->height_ = height;
    root.settle();
    root.flatten(scene->zoom_, QBrush(Qt::black));
    scene->root_ = std::make_unique<Node>(std::move(root));
    return scene;
}

bool CardScene::moves() const
{
    return this->root_->moving;
}

bool CardScene::washed() const
{
    return this->washed_;
}

const QImage &CardScene::render(double secs)
{
    if (!this->image_.isNull() && !this->moves())
    {
        return this->image_;
    }
    if (this->image_.isNull())
    {
        this->image_ = QImage(WIDTH * this->zoom_, this->height_ * this->zoom_,
                              QImage::Format_ARGB32_Premultiplied);
    }
    this->image_.fill(Qt::black);
    QPainter painter(&this->image_);
    painter.scale(this->zoom_, this->zoom_);
    this->root_->draw(painter, secs, QBrush(Qt::black));
    return this->image_;
}

}  // namespace chatterino::badgehq
