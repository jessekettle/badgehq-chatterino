// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

// Ported from JilChat Chatterino

#include "widgets/helper/Transitions.hpp"

#include "singletons/Settings.hpp"

#include <pajlada/signals/signalholder.hpp>
#include <QApplication>
#include <QBackingStore>
#include <QElapsedTimer>
#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPointer>
#include <QRegion>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#ifdef Q_OS_WIN
#    include <QOperatingSystemVersion>
#endif

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace chatterino::transitions {

namespace {

constexpr int PAGE_MS = 230;
constexpr int CHANGE_MS = 170;
constexpr int WINDOW_IN_MS = 220;
constexpr int WINDOW_OUT_MS = 150;
constexpr int TAB_IN_MS = 200;

const auto PAGE_OVERLAY = QStringLiteral("PageTransition");
const auto CHANGE_OVERLAY = QStringLiteral("ChangeFade");
const auto WINDOW_FADE = QStringLiteral("WindowFade");

int runningPageTransitions = 0;

/// One frame per refresh of the screen the widget is on
int frameMs(const QWidget *widget)
{
    const auto *screen = widget != nullptr ? widget->screen() : nullptr;
    if (screen == nullptr)
    {
        screen = QGuiApplication::primaryScreen();
    }
    double hz = 60;
    if (screen != nullptr)
    {
        hz = std::clamp(screen->refreshRate(), 30.0, 240.0);
    }
    return std::max(4, int(1000.0 / hz));
}

QPixmap emptyPicture(QSize size, double dpr)
{
    QPixmap picture((QSizeF(size) * dpr).toSize());
    picture.setDevicePixelRatio(dpr);
    picture.fill(Qt::transparent);
    return picture;
}

/// Everything drawn behind a widget: its parents, without their children
QPixmap drawBehind(QWidget *widget)
{
    auto picture = emptyPicture(widget->size(), widget->devicePixelRatioF());

    std::vector<QWidget *> parents;
    for (auto *it = widget; !it->isWindow() && it->parentWidget() != nullptr;)
    {
        it = it->parentWidget();
        parents.push_back(it);
    }
    for (auto it = parents.rbegin(); it != parents.rend(); ++it)
    {
        auto *parent = *it;
        const QRect area(widget->mapTo(parent, QPoint(0, 0)), widget->size());
        parent->render(&picture, QPoint(), QRegion(area),
                       parent->isWindow()
                           ? QWidget::RenderFlags(QWidget::DrawWindowBackground)
                           : QWidget::RenderFlags());
    }
    return picture;
}

/// Draws the widget again on top of `behind`. Unlike grab(), see-through parts
/// keep what's behind them.
QPixmap drawOnto(QPixmap behind, QWidget *widget)
{
    QWidget::RenderFlags flags = QWidget::DrawChildren;
    flags.setFlag(QWidget::DrawWindowBackground, widget->isWindow());
    widget->render(&behind, QPoint(), QRegion(widget->rect()), flags);
    return behind;
}

/// What the widget looks like on screen right now. The window keeps the picture
/// it last showed, so copying it is much cheaper than drawing it all again.
QPixmap pictureOnScreen(QWidget *widget)
{
#ifndef Q_OS_MACOS
    auto *window = widget->window();
    auto *store = window->backingStore();
    // Without a size there's no image yet, and asking for it would crash
    if (store != nullptr && !store->size().isEmpty() && widget->isVisible())
    {
        if (const auto *image = dynamic_cast<QImage *>(store->paintDevice()))
        {
            const double dpr = image->devicePixelRatio();
            const QRectF area(widget->mapTo(window, QPoint(0, 0)),
                              widget->size());
            const QRect pixels(
                QPoint(int(std::lround(area.x() * dpr)),
                       int(std::lround(area.y() * dpr))),
                QSize(int(std::lround(area.width() * dpr)),
                      int(std::lround(area.height() * dpr))));
            if (!pixels.isEmpty() && image->rect().contains(pixels))
            {
                auto picture = QPixmap::fromImage(image->copy(pixels));
                picture.setDevicePixelRatio(dpr);
                return picture;
            }
        }
    }
#endif
    return drawOnto(drawBehind(widget), widget);
}

/// Rounds to a whole screen pixel, so pictures are copied straight across
/// instead of being resampled
QPointF onPixel(QPointF point, double dpr)
{
    return {std::round(point.x() * dpr) / dpr,
            std::round(point.y() * dpr) / dpr};
}

double easeOut(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return 1.0 - std::pow(1.0 - t, 4.0);
}

double easeInOut(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/// Whether an overlay with this name lies on top of the widget
bool coveredBy(const QWidget *widget, const QString &overlayName)
{
    const auto center = widget->rect().center();
    for (const auto *it = widget; !it->isWindow();)
    {
        it = it->parentWidget();
        if (it == nullptr)
        {
            break;
        }
        const auto point = widget->mapTo(it, center);
        for (const auto *overlay : it->findChildren<QWidget *>(
                 overlayName, Qt::FindDirectChildrenOnly))
        {
            if (!overlay->isHidden() && overlay->geometry().contains(point))
            {
                return true;
            }
        }
    }
    return false;
}

/// Runs a function every frame for a set time. Timed by the clock, so a slow
/// frame shortens the next step instead of making the animation run long.
class Animator : public QObject
{
public:
    Animator(QObject *owner, const QWidget *widget, int duration,
             std::function<void(double)> step, std::function<void()> done)
        : QObject(owner)
        , duration_(duration)
        , step_(std::move(step))
        , done_(std::move(done))
    {
        this->timer_.setTimerType(Qt::PreciseTimer);
        this->timer_.setInterval(frameMs(widget));
        QObject::connect(&this->timer_, &QTimer::timeout, this, [this] {
            const double t = double(this->clock_.elapsed()) / this->duration_;
            if (t >= 1.0)
            {
                this->finish();
                return;
            }
            this->step_(t);
        });
        this->clock_.start();
        this->timer_.start();
    }

    /// Jumps to the end
    void finish()
    {
        if (this->finished_)
        {
            return;
        }
        this->finished_ = true;
        this->timer_.stop();
        this->step_(1.0);
        this->done_();
        this->deleteLater();
    }

    bool isFinished() const
    {
        return this->finished_;
    }

private:
    int duration_;
    std::function<void(double)> step_;
    std::function<void()> done_;
    QTimer timer_;
    QElapsedTimer clock_;
    bool finished_ = false;
};

// The overlays need Q_OBJECT: without it style sheets take them for a plain
// QWidget and paint the parent's background colour into them.

/// A picture of a widget's old look that fades away over the new one.
class ChangeFade : public QWidget
{
    Q_OBJECT

public:
    ChangeFade(QWidget *host, QPixmap picture)
        : QWidget(host)
        , picture_(std::move(picture))
    {
        this->setObjectName(CHANGE_OVERLAY);
        this->setAttribute(Qt::WA_TransparentForMouseEvents);
        this->setFocusPolicy(Qt::NoFocus);
        this->setGeometry(host->rect());
        this->show();
        this->raise();

        // Starts after the change, which may add widgets above this one
        QTimer::singleShot(0, this, [this] {
            this->raise();
            new Animator(
                this, this, CHANGE_MS,
                [this](double t) {
                    this->opacity_ = 1.0 - easeInOut(t);
                    this->update();
                },
                [this] {
                    this->hide();
                    this->deleteLater();
                });
        });
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setOpacity(this->opacity_);
        painter.drawPixmap(QPoint(0, 0), this->picture_);
    }

private:
    QPixmap picture_;
    double opacity_ = 1.0;
};

/// Covers the pages while they glide across. Only pictures get redrawn, and the
/// real pages underneath are left alone until it's over.
class PageTransition : public QWidget
{
    Q_OBJECT

public:
    PageTransition(QWidget *host, QPixmap oldPicture, QWidget *newPage,
                   const QRect &area, PageDirection direction, bool vertical)
        : QWidget(host)
        , oldPicture_(std::move(oldPicture))
        , newPage_(newPage)
    {
        this->setObjectName(PAGE_OVERLAY);
        this->setAttribute(Qt::WA_TransparentForMouseEvents);
        this->setAttribute(Qt::WA_OpaquePaintEvent);
        this->setFocusPolicy(Qt::NoFocus);
        this->setGeometry(area);

        const int sign = direction == PageDirection::Forward ? 1 : -1;
        const auto distance = vertical ? std::min(area.height() / 10, 60)
                                       : std::min(area.width() / 8, 96);
        this->travel_ = vertical ? QPointF(0, sign * distance)
                                 : QPointF(sign * distance, 0);
        this->show();
        this->raise();

        newPage->installEventFilter(this);

        // The switch finishes first, so the new page is laid out when pictured
        QTimer::singleShot(0, this, [this] {
            this->begin();
        });
    }

    ~PageTransition() override
    {
        this->stopCounting();
    }

    void finish()
    {
        this->finished_ = true;
        this->stopCounting();
        this->hide();
        this->deleteLater();
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);

        // Replaces the last frame, also where the window is see-through
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        if (!this->started_)
        {
            painter.drawPixmap(QPoint(0, 0), this->oldPicture_);
            return;
        }
        painter.drawPixmap(QPoint(0, 0), this->behind_);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

        const double moved = easeOut(this->progress_);
        const double blend = easeInOut(this->progress_ * 1.15);
        const double dpr = this->devicePixelRatioF();
        painter.setOpacity(blend);
        painter.drawPixmap(onPixel(this->travel_ * (1.0 - moved), dpr),
                           this->newPicture_);
        painter.setOpacity(1.0 - blend);
        painter.drawPixmap(onPixel(this->travel_ * -moved, dpr),
                           this->oldPicture_);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == this->newPage_.data() && this->started_ && !this->finished_)
        {
            switch (event->type())
            {
                // Laying out the tabs raises the page again
                case QEvent::ZOrderChange:
                    this->raise();
                    break;

                // The pictures don't match the page any more
                case QEvent::Resize:
                case QEvent::Move:
                case QEvent::Hide:
                    this->finish();
                    break;

                default:
                    break;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void begin()
    {
        if (this->finished_)
        {
            return;
        }

        // Layouts of a page that was just shown are still waiting their turn
        QPointer<PageTransition> self(this);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        if (!self)
        {
            return;
        }

        if (this->newPage_ == nullptr || !this->newPage_->isVisible() ||
            this->newPage_->size().isEmpty())
        {
            this->finish();
            return;
        }

        this->setGeometry(this->newPage_->geometry());
        this->behind_ = drawBehind(this->newPage_);
        this->newPicture_ = drawOnto(this->behind_, this->newPage_);

        // Anything the switch added above this goes back underneath
        this->raise();
        this->started_ = true;
        ++runningPageTransitions;
        new Animator(
            this, this, PAGE_MS,
            [this](double t) {
                this->progress_ = t;
                this->update();
            },
            [this] {
                this->finish();
            });
    }

    void stopCounting()
    {
        if (this->started_ && !this->uncounted_)
        {
            this->uncounted_ = true;
            --runningPageTransitions;
        }
    }

    QPixmap oldPicture_;
    QPixmap newPicture_;
    QPixmap behind_;
    QPointer<QWidget> newPage_;
    QPointF travel_;
    double progress_ = 0;
    bool started_ = false;
    bool finished_ = false;
    bool uncounted_ = false;
};

/// A window's last look, left on screen for a moment after it has closed.
class ClosingPicture : public QWidget
{
    Q_OBJECT

public:
    ClosingPicture(QPixmap picture, const QRect &area, int cornerRadius)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                               Qt::Tool | Qt::WindowTransparentForInput |
                               Qt::WindowDoesNotAcceptFocus |
                               Qt::NoDropShadowWindowHint)
        , picture_(std::move(picture))
        , cornerRadius_(cornerRadius)
    {
        this->setAttribute(Qt::WA_TranslucentBackground);
        this->setAttribute(Qt::WA_ShowWithoutActivating);
        this->setAttribute(Qt::WA_QuitOnClose, false);
        this->setGeometry(area);
        this->show();

        const auto start = this->pos();
        new Animator(
            this, this, WINDOW_OUT_MS,
            [this, start](double t) {
                this->setWindowOpacity(1.0 - easeInOut(t));
                this->move(start +
                           QPoint(0, int(std::lround(easeInOut(t) * 8))));
            },
            [this] {
                this->hide();
                this->deleteLater();
            });
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        if (this->cornerRadius_ > 0)
        {
            QPainterPath path;
            path.addRoundedRect(QRectF(this->rect()), this->cornerRadius_,
                                this->cornerRadius_);
            painter.setClipPath(path);
        }
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawPixmap(this->rect(), this->picture_);
    }

private:
    QPixmap picture_;
    int cornerRadius_;
};

/// Windows 11 rounds the corners of windows that have a frame
int windowCornerRadius(const QWidget *window)
{
#ifdef Q_OS_WIN
    if (QOperatingSystemVersion::current().microVersion() >= 22000 &&
        !window->windowFlags().testFlag(Qt::FramelessWindowHint) &&
        !window->isMaximized() && !window->isFullScreen())
    {
        return 8;
    }
#else
    (void)window;
#endif
    return 0;
}

void applyEffects(bool enabled)
{
    // The fades come first: turning one on also turns on its plain version
    static const std::vector<std::pair<Qt::UIEffect, bool>> systemEffects = [] {
        std::vector<std::pair<Qt::UIEffect, bool>> effects;
        for (const auto effect :
             {Qt::UI_General, Qt::UI_FadeMenu, Qt::UI_AnimateMenu,
              Qt::UI_AnimateCombo, Qt::UI_FadeTooltip, Qt::UI_AnimateTooltip})
        {
            effects.emplace_back(effect, QApplication::isEffectEnabled(effect));
        }
        return effects;
    }();

    for (const auto &[effect, systemValue] : systemEffects)
    {
        QApplication::setEffectEnabled(effect, enabled || systemValue);
    }
}

bool skipsWindowAnimation(const QWidget *window)
{
    // See-through windows (the overlay) manage their own layering
    return window == nullptr || !window->isWindow() ||
           window->isMinimized() ||
           window->testAttribute(Qt::WA_TranslucentBackground) ||
           !smoothAnimationsEnabled();
}

Animator *runningWindowFade(const QWidget *window)
{
    for (auto *child : window->findChildren<QObject *>(
             WINDOW_FADE, Qt::FindDirectChildrenOnly))
    {
        auto *animator = static_cast<Animator *>(child);
        if (!animator->isFinished())
        {
            return animator;
        }
    }
    return nullptr;
}

}  // namespace

bool smoothAnimationsEnabled()
{
    return getSettings()->smoothAnimations;
}

bool pageTransitionRunning(const QWidget *widget)
{
    return runningPageTransitions > 0 && coveredBy(widget, PAGE_OVERLAY);
}

void slidePages(QWidget *oldPage, QWidget *newPage, PageDirection direction,
                bool vertical)
{
    if (oldPage == nullptr || newPage == nullptr || oldPage == newPage ||
        !oldPage->isVisible() || oldPage->size().isEmpty() ||
        oldPage->parentWidget() == nullptr ||
        oldPage->window()->isMinimized() || !smoothAnimationsEnabled())
    {
        return;
    }
    auto *host = oldPage->parentWidget();

    // Switching again mid-way carries on from what's on screen right now
    QPixmap picture;
    for (auto *running : host->findChildren<PageTransition *>(
             PAGE_OVERLAY, Qt::FindDirectChildrenOnly))
    {
        if (!running->isHidden())
        {
            picture = pictureOnScreen(running);
            running->finish();
        }
    }
    if (picture.isNull())
    {
        picture = pictureOnScreen(oldPage);
    }

    new PageTransition(host, std::move(picture), newPage, oldPage->geometry(),
                       direction, vertical);
}

void fadeChange(QWidget *widget)
{
    if (widget == nullptr || !widget->isVisible() ||
        widget->size().isEmpty() || widget->window()->isMinimized() ||
        !smoothAnimationsEnabled())
    {
        return;
    }

    // Already part of a bigger animation, and the picture on screen would be
    // that one instead of this widget
    if (coveredBy(widget, PAGE_OVERLAY) || coveredBy(widget, CHANGE_OVERLAY))
    {
        return;
    }

    auto picture = pictureOnScreen(widget);

    for (auto *running : widget->findChildren<ChangeFade *>(
             CHANGE_OVERLAY, Qt::FindDirectChildrenOnly))
    {
        running->hide();
        running->deleteLater();
    }
    new ChangeFade(widget, std::move(picture));
}

void fadeInWidget(QWidget *widget)
{
    if (widget == nullptr || !widget->isVisible() || !smoothAnimationsEnabled())
    {
        return;
    }

    auto *effect = new QGraphicsOpacityEffect(widget);
    effect->setOpacity(0.0);
    widget->setGraphicsEffect(effect);
    new Animator(
        effect, widget, TAB_IN_MS,
        [effect](double t) {
            effect->setOpacity(easeInOut(t));
        },
        [widget, effect] {
            // Later, since removing the effect deletes this animator too
            QTimer::singleShot(0, widget, [widget, effect = QPointer(effect)] {
                if (effect && widget->graphicsEffect() == effect.data())
                {
                    widget->setGraphicsEffect(nullptr);
                }
            });
        });
}

void fadeInWindow(QWidget *window, int riseBy)
{
    if (skipsWindowAnimation(window))
    {
        return;
    }
    if (window->isMaximized() || window->isFullScreen())
    {
        riseBy = 0;
    }

    // Shown again before the last fade was over
    if (auto *running = runningWindowFade(window))
    {
        running->finish();
    }

    window->setWindowOpacity(0.0);

    // Waits for the first paint: a window that's slow to open would otherwise
    // use up its fade before anything can be seen.
    QTimer::singleShot(20, window, [window, riseBy] {
        if (runningWindowFade(window) != nullptr)
        {
            return;
        }

        // Moves by the difference, so it can't undo a move made meanwhile
        auto offset = std::make_shared<int>(0);
        auto rise = std::make_shared<int>(riseBy);
        const auto apply = [window, offset](int next) {
            if (next != *offset)
            {
                window->move(window->pos() + QPoint(0, next - *offset));
                *offset = next;
            }
        };
        apply(riseBy);

        auto *animator = new Animator(
            window, window, WINDOW_IN_MS,
            [window, rise, apply](double t) {
                // Don't pull the window away from someone dragging it
                if (QGuiApplication::mouseButtons() != Qt::NoButton)
                {
                    *rise = 0;
                }
                window->setWindowOpacity(easeInOut(t * 1.4));
                apply(int(std::lround((1.0 - easeOut(t)) * *rise)));
            },
            [window, apply] {
                apply(0);
                window->setWindowOpacity(1.0);
            });
        animator->setObjectName(WINDOW_FADE);
    });
}

void fadeOutWindow(QWidget *window)
{
    if (QCoreApplication::closingDown() || skipsWindowAnimation(window) ||
        !window->isVisible() || window->size().isEmpty() ||
        // The picture is always on top, so it would jump in front of whatever
        // is covering the window
        !window->isActiveWindow() ||
        // Wayland doesn't let apps place their windows: the picture would
        // show up somewhere else instead of where the window was
        QGuiApplication::platformName().startsWith(u"wayland"))
    {
        return;
    }
    new ClosingPicture(pictureOnScreen(window), window->geometry(),
                       windowCornerRadius(window));
}

void initializeAnimationEffects()
{
    // Lives as long as the app does
    static auto *connections = new pajlada::Signals::SignalHolder();
    getSettings()->smoothAnimations.connect(
        [](const bool &enabled, auto) {
            applyEffects(enabled);
        },
        *connections);
}

}  // namespace chatterino::transitions

#include "Transitions.moc"
