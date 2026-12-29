// SPDX-FileCopyrightText: 2022 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "buttons/SvgButton.hpp"
#include "common/ChatterinoSetting.hpp"
#include "widgets/BaseWindow.hpp"

#include <QPoint>
#include <QTimer>

#include <memory>
#include <vector>

namespace chatterino {

class DraggablePopup : public BaseWindow
{
    Q_OBJECT

public:

    DraggablePopup(bool closeAutomatically, QWidget *parent);
    ~DraggablePopup() override;

protected:
    enum class ResizeMode { Setting, Always };

    void enableResize(QSizeSetting &setting, QSize defaultSize = {},
                      bool rememberSize = true,
                      ResizeMode resizeMode = ResizeMode::Setting);
    bool hasCustomSize() const;
    bool resizesFromEdges() const override;
    bool nativeEvent(const QByteArray &eventType, void *message,
                     qintptr *result) override;
    QSize preferredSize(QSize fallback) const;
    void applyPopupSize(QSize suggestedSize, QSize minimumSize = {});
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void scaleChangedEvent(float scale) override;
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

    Button *createPinButton();

    std::shared_ptr<bool> lifetimeHack_;

    void togglePinned();

    bool ensurePinned();

private:
    void reapplyPopupSize();
    void resizePopup(QSize suggestedSize, QSize minimumSize);
    bool resizeEnabled() const;
    void savePopupSize();
    void positionSizeGrip();
    void addEdgeGrips();
    bool edgeGripEvent(QWidget *grip, QEvent *event);
    void dragEdge(QPoint moved);
    void stopEdgeDrag();
    QSizeSetting *sizeSetting_ = nullptr;
    QWidget *sizeGrip_ = nullptr;
    struct EdgeGrip {
        QWidget *widget;
        Qt::Edges edges;
    };
    /// Only used where the system doesn't say which edge the mouse is on
    std::vector<EdgeGrip> edgeGrips_;
    QSize customSize_;
    bool resizing_ = false;
    /// The edge or corner being dragged
    Qt::Edges dragEdges_;
    QRect dragStartGeometry_;
    QPoint dragStartPos_;
    bool applyingSize_ = false;
    bool sizeDirty_ = false;
    QTimer saveSizeTimer_;

    bool isMoving_ = false;

    bool closeAutomatically_ = false;

    QPoint startPosDrag_;

    QPoint requestedDragPos_;

    QTimer dragTimer_;

    SvgButton *pinButton_{};
    SvgButton::Src pinDisabledSource_{
        .dark = ":/buttons/pinDisabled-darkMode.svg",
        .light = ":/buttons/pinDisabled-lightMode.svg",
    };
    SvgButton::Src pinEnabledSource_{
        .dark = ":/buttons/pinEnabled.svg",
        .light = ":/buttons/pinEnabled.svg",
    };
    bool isPinned_ = false;
    QSize defaultSize_;
    QSize suggestedSize_;
    QSize minimumSize_;
    bool rememberSize_ = true;
    ResizeMode resizeMode_ = ResizeMode::Setting;
    pajlada::Signals::SignalHolder resizeConnections_;
};

}
