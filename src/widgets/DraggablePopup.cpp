// SPDX-FileCopyrightText: 2022 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/DraggablePopup.hpp"

#include "buttons/SvgButton.hpp"
#include "singletons/Settings.hpp"
#include "widgets/helper/InvisibleSizeGrip.hpp"
#include "widgets/Label.hpp"
#include "widgets/MarkdownLabel.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QScreen>
#include <QShowEvent>
#include <QWindow>

#include <algorithm>
#include <chrono>

#ifdef USEWINSDK
#    include <Windows.h>
// after Windows.h
#    include <windowsx.h>
#endif

namespace chatterino {

namespace {

/// Windows asks which edge is under the mouse, elsewhere there are grips on top
#ifdef USEWINSDK
constexpr bool USE_EDGE_GRIPS = false;
#else
constexpr bool USE_EDGE_GRIPS = true;
#endif

bool isInteractiveDragTarget(QWidget *widget, const QWidget *popup)
{
    for (auto *current = widget; current != nullptr && current != popup;
         current = current->parentWidget())
    {
        const bool tooltipLabel =
            dynamic_cast<const Label *>(current) != nullptr &&
            dynamic_cast<const MarkdownLabel *>(current) == nullptr;
        if (current->focusPolicy() != Qt::NoFocus ||
            (current->hasMouseTracking() && !tooltipLabel))
        {
            return true;
        }
    }
    return false;
}

constexpr FlagsEnum<BaseWindow::Flags> POPUP_FLAGS{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    BaseWindow::Dialog,
#endif
    BaseWindow::EnableCustomFrame,
};
constexpr FlagsEnum<BaseWindow::Flags> POPUP_FLAGS_CLOSE_AUTOMATICALLY{
#ifdef Q_OS_MACOS
    BaseWindow::Dialog,
#endif
    BaseWindow::EnableCustomFrame,
    BaseWindow::Frameless,
    BaseWindow::FramelessDraggable,
};

}

DraggablePopup::DraggablePopup(bool closeAutomatically, QWidget *parent)
    : BaseWindow(
          (closeAutomatically ? POPUP_FLAGS_CLOSE_AUTOMATICALLY : POPUP_FLAGS) |
              BaseWindow::DisableLayoutSave |
              BaseWindow::ClearBuffersOnDpiChange |
              BaseWindow::CloseOnMinimize | BaseWindow::DisableMaximize,
          parent)
    , lifetimeHack_(std::make_shared<bool>(false))
    , saveSizeTimer_(this)
    , closeAutomatically_(closeAutomatically)
    , dragTimer_(this)

{
    this->saveSizeTimer_.setSingleShot(true);
    this->saveSizeTimer_.setInterval(500);
    this->saveSizeTimer_.callOnTimeout(this, &DraggablePopup::savePopupSize);
    if (closeAutomatically)
    {
        this->windowDeactivateAction = WindowDeactivateAction::Delete;
    }
    else
    {
        this->setAttribute(Qt::WA_DeleteOnClose);
    }

    this->dragTimer_.callOnTimeout(
        [this, hack = std::weak_ptr<bool>(this->lifetimeHack_)] {
            if (!hack.lock())
            {

                return;
            }

            if (!this->isMoving_)
            {
                return;
            }

            this->move(this->requestedDragPos_);
        });
}

void DraggablePopup::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::MouseButton::LeftButton)
    {
        return;
    }

    auto *target = QApplication::widgetAt(event->globalPosition().toPoint());
    if (target != nullptr && this->isAncestorOf(target) &&
        isInteractiveDragTarget(target, this))
    {
        event->accept();
        return;
    }

    if (!this->windowHandle() || !this->windowHandle()->startSystemMove())
    {
        this->dragTimer_.start(std::chrono::milliseconds(17));
        this->startPosDrag_ = event->pos();
        this->movingRelativePos = event->position();
    }
}

DraggablePopup::~DraggablePopup()
{
    this->savePopupSize();
}

void DraggablePopup::enableResize(QSizeSetting &setting, QSize defaultSize,
                                  bool rememberSize, ResizeMode resizeMode)
{
    this->sizeSetting_ = &setting;
    this->defaultSize_ = defaultSize;
    this->rememberSize_ = rememberSize;
    this->resizeMode_ = resizeMode;
    if (rememberSize)
    {
        this->customSize_ = setting.getValue();
    }
    this->sizeGrip_ = new InvisibleSizeGrip(this);
    this->sizeGrip_->setObjectName("PopupSizeGrip");
    this->sizeGrip_->installEventFilter(this);
    // other popups have a frame that does this
    if (USE_EDGE_GRIPS && this->closeAutomatically_)
    {
        this->addEdgeGrips();
    }
    if (resizeMode == ResizeMode::Setting)
    {
        getSettings()->allowPopupResize.connect(
            [this](bool enabled) {
                this->customSize_ = enabled && this->rememberSize_
                                        ? this->sizeSetting_->getValue()
                                        : QSize{};
                if (this->suggestedSize_.isValid())
                {
                    this->reapplyPopupSize();
                }
                this->positionSizeGrip();
            },
            this->resizeConnections_, false);
    }

    if (defaultSize.isValid() || this->hasCustomSize())
    {
        this->applyPopupSize(defaultSize * this->scale());
    }
}

bool DraggablePopup::resizeEnabled() const
{
    return this->resizeMode_ == ResizeMode::Always ||
           getSettings()->allowPopupResize;
}

bool DraggablePopup::resizesFromEdges() const
{
    return !USE_EDGE_GRIPS && this->sizeSetting_ != nullptr &&
           this->resizeEnabled() &&
           !this->isMaximized() && !this->isFullScreen();
}

bool DraggablePopup::nativeEvent(const QByteArray &eventType, void *message,
                                 qintptr *result)
{
#ifdef USEWINSDK
    // windows with a frame are resized by Windows
    if (this->closeAutomatically_)
    {
        auto *msg = static_cast<MSG *>(message);
        const QPoint at(GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam));
        switch (msg->message)
        {
            case WM_NCLBUTTONDOWN: {
                Qt::Edges edges;
                const auto hit = msg->wParam;
                edges.setFlag(Qt::LeftEdge, hit == HTLEFT || hit == HTTOPLEFT ||
                                                hit == HTBOTTOMLEFT);
                edges.setFlag(Qt::RightEdge, hit == HTRIGHT ||
                                                 hit == HTTOPRIGHT ||
                                                 hit == HTBOTTOMRIGHT);
                edges.setFlag(Qt::TopEdge, hit == HTTOP || hit == HTTOPLEFT ||
                                               hit == HTTOPRIGHT);
                edges.setFlag(Qt::BottomEdge, hit == HTBOTTOM ||
                                                  hit == HTBOTTOMLEFT ||
                                                  hit == HTBOTTOMRIGHT);
                if (!edges || !this->resizesFromEdges())
                {
                    break;
                }
                this->dragEdges_ = edges;
                this->dragStartGeometry_ = this->geometry();
                this->dragStartPos_ = at;
                this->resizing_ = true;
                SetCapture(msg->hwnd);
                *result = 0;
                return true;
            }
            case WM_MOUSEMOVE: {
                if (!this->dragEdges_)
                {
                    break;
                }
                if ((msg->wParam & MK_LBUTTON) == 0)
                {
                    this->stopEdgeDrag();
                    break;
                }
                POINT p{at.x(), at.y()};
                ClientToScreen(msg->hwnd, &p);
                this->dragEdge((QPoint(p.x, p.y) - this->dragStartPos_) /
                               this->devicePixelRatio());
                *result = 0;
                return true;
            }
            case WM_LBUTTONUP: {
                if (!this->dragEdges_)
                {
                    break;
                }
                this->stopEdgeDrag();
                *result = 0;
                return true;
            }
            case WM_CAPTURECHANGED: {
                this->stopEdgeDrag();
                break;
            }
            default:
                break;
        }
    }
#endif
    return BaseWindow::nativeEvent(eventType, message, result);
}

void DraggablePopup::addEdgeGrips()
{
    // corners last so they're above the edges, the bottom right one is the
    // size grip
    for (const Qt::Edges edges :
         {Qt::Edges(Qt::LeftEdge), Qt::Edges(Qt::RightEdge),
          Qt::Edges(Qt::TopEdge), Qt::Edges(Qt::BottomEdge),
          Qt::LeftEdge | Qt::TopEdge, Qt::RightEdge | Qt::TopEdge,
          Qt::LeftEdge | Qt::BottomEdge})
    {
        auto *grip = new QWidget(this);
        grip->setObjectName("PopupEdgeGrip");
        const bool leftRight = edges.testAnyFlags(Qt::LeftEdge | Qt::RightEdge);
        const bool topBottom = edges.testAnyFlags(Qt::TopEdge | Qt::BottomEdge);
        if (leftRight && topBottom)
        {
            grip->setCursor(edges == (Qt::LeftEdge | Qt::TopEdge)
                                ? Qt::SizeFDiagCursor
                                : Qt::SizeBDiagCursor);
        }
        else
        {
            grip->setCursor(leftRight ? Qt::SizeHorCursor : Qt::SizeVerCursor);
        }
        grip->installEventFilter(this);
        this->edgeGrips_.push_back({.widget = grip, .edges = edges});
    }
}

bool DraggablePopup::edgeGripEvent(QWidget *grip, QEvent *event)
{
    const auto found =
        std::ranges::find(this->edgeGrips_, grip, &EdgeGrip::widget);
    if (found == this->edgeGrips_.end())
    {
        return false;
    }
    switch (event->type())
    {
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseButtonPress: {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                this->dragEdges_ = found->edges;
                this->dragStartGeometry_ = this->geometry();
                this->dragStartPos_ = mouse->globalPosition().toPoint();
                this->resizing_ = true;
            }
            return true;
        }
        case QEvent::MouseMove: {
            if (this->dragEdges_)
            {
                const auto *mouse = static_cast<QMouseEvent *>(event);
                this->dragEdge(mouse->globalPosition().toPoint() -
                               this->dragStartPos_);
            }
            return true;
        }
        case QEvent::MouseButtonRelease: {
            if (static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
            {
                this->stopEdgeDrag();
            }
            return true;
        }
        default:
            return false;
    }
}

void DraggablePopup::dragEdge(QPoint moved)
{
    // the other side stays where it is
    auto rect = this->dragStartGeometry_;
    const auto width = [this](int wanted) {
        return std::clamp(wanted, this->minimumWidth(), this->maximumWidth());
    };
    const auto height = [this](int wanted) {
        return std::clamp(wanted, this->minimumHeight(),
                          this->maximumHeight());
    };
    if (this->dragEdges_.testFlag(Qt::LeftEdge))
    {
        rect.setLeft(rect.right() + 1 - width(rect.width() - moved.x()));
    }
    else if (this->dragEdges_.testFlag(Qt::RightEdge))
    {
        rect.setWidth(width(rect.width() + moved.x()));
    }
    if (this->dragEdges_.testFlag(Qt::TopEdge))
    {
        rect.setTop(rect.bottom() + 1 - height(rect.height() - moved.y()));
    }
    else if (this->dragEdges_.testFlag(Qt::BottomEdge))
    {
        rect.setHeight(height(rect.height() + moved.y()));
    }
    this->setGeometry(rect);
}

void DraggablePopup::stopEdgeDrag()
{
    if (!this->dragEdges_)
    {
        return;
    }
    this->dragEdges_ = {};
    this->resizing_ = false;
#ifdef USEWINSDK
    ReleaseCapture();
#endif
    this->savePopupSize();
}

bool DraggablePopup::hasCustomSize() const
{
    return this->resizeEnabled() && this->customSize_.width() > 0 &&
           this->customSize_.height() > 0;
}

QSize DraggablePopup::preferredSize(QSize fallback) const
{
    if (!this->hasCustomSize())
    {
        return fallback;
    }

    return this->customSize_.boundedTo(QSize(10000, 10000)) * this->scale();
}

void DraggablePopup::applyPopupSize(QSize suggestedSize, QSize minimumSize)
{
    this->suggestedSize_ = suggestedSize / this->scale();
    this->minimumSize_ =
        minimumSize.isValid() ? minimumSize / this->scale() : QSize{};
    this->resizePopup(suggestedSize, minimumSize);
}

void DraggablePopup::reapplyPopupSize()
{
    const auto suggested = this->suggestedSize_.isValid()
                               ? this->suggestedSize_ * this->scale()
                               : this->size();
    const auto minimum = this->minimumSize_.isValid()
                             ? this->minimumSize_ * this->scale()
                             : QSize{};
    this->resizePopup(suggested, minimum);
}

void DraggablePopup::resizePopup(QSize suggestedSize, QSize minimumSize)
{
    if (this->isMaximized() || this->isFullScreen() || this->isMinimized())
    {
        return;
    }
    const QScopedValueRollback guard(this->applyingSize_, true);
    auto minimum = this->defaultSize_.isValid()
                       ? this->defaultSize_ * this->scale()
                       : suggestedSize;
    if (minimumSize.isValid())
    {
        minimum = minimumSize;
    }
    auto wanted = this->preferredSize(suggestedSize).expandedTo(minimum);
    if (auto *screen = this->screen())
    {
        const auto frame = (this->frameGeometry().size() - this->size())
                               .expandedTo(QSize(0, 0));
        const int margin = 8;
        const auto available = (screen->availableGeometry().size() - frame -
                                QSize(margin, margin) * 2)
                                   .expandedTo(QSize(1, 1));
        minimum = minimum.boundedTo(available);
        wanted = wanted.boundedTo(available);
    }
    if (this->resizeEnabled())
    {
        this->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        this->setMinimumSize(minimum.expandedTo(QSize(1, 1)));
        this->resize(wanted.expandedTo(QSize(1, 1)));
    }
    else
    {
        this->setFixedSize(wanted.expandedTo(QSize(1, 1)));
    }
}

void DraggablePopup::positionSizeGrip()
{
    const int side = std::max(5, qRound(6 * this->scale()));
    const int corner = std::max(12, qRound(14 * this->scale()));
    for (const auto &[grip, edges] : this->edgeGrips_)
    {
        const bool left = edges.testFlag(Qt::LeftEdge);
        const bool right = edges.testFlag(Qt::RightEdge);
        const bool top = edges.testFlag(Qt::TopEdge);
        const bool bottom = edges.testFlag(Qt::BottomEdge);
        const bool isCorner = (left || right) && (top || bottom);
        QSize size(corner, corner);
        if (!isCorner)
        {
            size = left || right ? QSize(side, this->height())
                                 : QSize(this->width(), side);
        }
        grip->setGeometry(right ? this->width() - size.width() : 0,
                          bottom ? this->height() - size.height() : 0,
                          size.width(), size.height());
        grip->raise();
        grip->setVisible(this->resizeEnabled() && !this->isMaximized() &&
                         !this->isFullScreen());
    }
    if (this->sizeGrip_)
    {
        const int edge = std::max(12, qRound(16 * this->scale()));
        this->sizeGrip_->setGeometry(this->width() - edge,
                                     this->height() - edge, edge, edge);
        this->sizeGrip_->raise();
        this->sizeGrip_->setVisible(this->resizeEnabled() &&
                                    !this->isMaximized() &&
                                    !this->isFullScreen());
    }
}

void DraggablePopup::resizeEvent(QResizeEvent *event)
{
    BaseWindow::resizeEvent(event);
    this->positionSizeGrip();
    if (this->sizeSetting_ && this->resizeEnabled() && this->isVisible() &&
        !this->applyingSize_ && !this->isMaximized() && !this->isMinimized() &&
        !this->isFullScreen() && (this->resizing_ || event->spontaneous()))
    {
        this->customSize_ = this->size() / this->scale();
        if (this->rememberSize_)
        {
            *this->sizeSetting_ = this->customSize_;
            this->sizeDirty_ = true;
            this->saveSizeTimer_.start();
        }
    }
}

void DraggablePopup::showEvent(QShowEvent *event)
{
    BaseWindow::showEvent(event);
    if (this->sizeSetting_)
    {
        this->reapplyPopupSize();
        this->positionSizeGrip();
    }
}

void DraggablePopup::scaleChangedEvent(float scale)
{
    BaseWindow::scaleChangedEvent(scale);
    if (this->hasCustomSize())
    {
        QTimer::singleShot(0, this, [this] {
            this->reapplyPopupSize();
            this->positionSizeGrip();
        });
    }
}

bool DraggablePopup::eventFilter(QObject *watched, QEvent *event)
{
    if (!this->edgeGrips_.empty() && watched->isWidgetType() &&
        this->edgeGripEvent(static_cast<QWidget *>(watched), event))
    {
        return true;
    }
    if (watched == this->sizeGrip_)
    {
        if (event->type() == QEvent::MouseButtonPress &&
            static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
        {
            this->resizing_ = true;
        }
        else if (event->type() == QEvent::MouseButtonRelease)
        {
            this->resizing_ = false;
            this->savePopupSize();
        }
    }
    return BaseWindow::eventFilter(watched, event);
}

bool DraggablePopup::event(QEvent *event)
{
    if (event->type() == QEvent::DeferredDelete)
    {
        return BaseWindow::event(event);
    }
    const bool handled = BaseWindow::event(event);
    if (event->type() == QEvent::WindowStateChange)
    {
        this->positionSizeGrip();
    }
    if (this->sizeSetting_ && event->type() == QEvent::ScreenChangeInternal)
    {
        QTimer::singleShot(0, this, [this] {
            const auto previousSize = this->size();
            this->reapplyPopupSize();
            if (this->isVisible() && this->size() != previousSize)
            {
                this->moveTo(this->pos(),
                             widgets::BoundsChecking::DesiredPosition);
            }
        });
    }
    return handled;
}

void DraggablePopup::savePopupSize()
{
    if (this->sizeDirty_)
    {
        this->sizeDirty_ = false;
        getSettings()->requestSave();
    }
}

void DraggablePopup::mouseReleaseEvent(QMouseEvent *event)
{
    this->dragTimer_.stop();
    this->isMoving_ = false;
}

void DraggablePopup::mouseMoveEvent(QMouseEvent *event)
{

    auto movePos = event->pos() - this->startPosDrag_;
    if (this->isMoving_ || movePos.manhattanLength() > 10.0)
    {
        this->requestedDragPos_ =
            (event->globalPosition() - this->movingRelativePos).toPoint();
        this->isMoving_ = true;
    }
}

void DraggablePopup::togglePinned()
{
    if (!this->pinButton_)
    {
        return;
    }
    this->isPinned_ = !this->isPinned_;
    if (this->isPinned_)
    {
        this->windowDeactivateAction = WindowDeactivateAction::Nothing;
        this->pinButton_->setSource(this->pinEnabledSource_);
    }
    else
    {
        this->windowDeactivateAction = WindowDeactivateAction::Delete;
        this->pinButton_->setSource(this->pinDisabledSource_);
    }
}
Button *DraggablePopup::createPinButton()
{
    this->pinButton_ = new SvgButton(this->pinDisabledSource_, this, {3, 3});
    this->pinButton_->setScaleIndependentSize(18, 18);
    this->pinButton_->setToolTip("Pin Window");

    QObject::connect(this->pinButton_, &Button::leftClicked, this,
                     &DraggablePopup::togglePinned);
    return this->pinButton_;
}

bool DraggablePopup::ensurePinned()
{
    if (this->closeAutomatically_ && this->pinButton_ && !this->isPinned_)
    {
        this->togglePinned();
        return true;
    }
    return false;
}

}
