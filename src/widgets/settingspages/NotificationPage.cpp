// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/settingspages/NotificationPage.hpp"

#include "Application.hpp"
#include "controllers/notifications/NotificationController.hpp"
#include "controllers/notifications/NotificationModel.hpp"
#include "singletons/Settings.hpp"
#include "singletons/Toasts.hpp"
#include "util/LayoutCreator.hpp"
#include "util/Twitch.hpp"
#include "widgets/helper/EditableModelView.hpp"

#include <QCheckBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QTableView>
#include <QTimer>

namespace chatterino {

NotificationPage::NotificationPage()
{
    LayoutCreator<NotificationPage> layoutCreator(this);
    auto layout = layoutCreator.emplace<QVBoxLayout>().withoutMargin();
    {
        auto tabs = layout.emplace<QTabWidget>();
        {
            auto settings = tabs.appendTab(new QVBoxLayout, "Options");
            {
#if defined(Q_OS_WIN) || defined(CHATTERINO_WITH_LIBNOTIFY)
                settings.emplace<QLabel>("Desktop notifications");
                settings.append(this->createCheckBox(
                    "When you're pinged", getSettings()->desktopPings,
                    "Shows who pinged you, the channel and the message. Click "
                    "it to jump there.\nIncludes every highlight that shows in "
                    "mentions or plays a sound."));
                settings.append(
                    this->createCheckBox("When a channel goes live",
                                         getSettings()->notificationToast));
                auto testRow = settings.emplace<QHBoxLayout>().withoutMargin();
                auto *test =
                    testRow.emplace<QPushButton>("Send a test notification")
                        .getElement();
                auto *result = testRow.emplace<QLabel>().getElement();
                testRow->addStretch(1);
                QObject::connect(test, &QPushButton::clicked, this, [result] {
                    const bool sent =
                        getApp()->getToasts()->sendHighlightNotification(
                            {}, "Test notification",
                            "This is what a ping looks like.", {});
                    result->setText(
                        sent ? "Sent. Nothing there? Check Do Not Disturb and "
                               "your system's notification settings."
                             : "Your system didn't accept the notification.");
                });
#endif
                settings->addSpacing(12);
                settings.emplace<QLabel>("Channels going live");
                settings.append(this->createCheckBox(
                    "Include every channel in your tabs",
                    getSettings()->notificationOpenTabs,
                    "Without this, only the channels in the lists here "
                    "count."));

                settings.append(this->createCheckBox(
                    "Flash taskbar", getSettings()->notificationFlashTaskbar));
                settings.append(this->createCheckBox(
                    "Play sound", getSettings()->notificationPlaySound));
                settings.append(this->createCheckBox(
                    "Play sound for any channel going live",
                    getSettings()->notificationOnAnyChannel));

                settings.append(this->createCheckBox(
                    "Suppress live notifications on startup",
                    getSettings()->suppressInitialLiveNotification));
#ifdef Q_OS_WIN
                settings.append(this->createCheckBox(
                    "Create start menu shortcut (requires "
                    "restart)",
                    getSettings()->createShortcutForToasts,
                    "When enabled, a shortcut will be created inside your "
                    "start menu folder if needed by live notifications."
                    "\n(On portable mode, this is disabled by "
                    "default)"));
#endif
#if defined(Q_OS_WIN) || defined(CHATTERINO_WITH_LIBNOTIFY)
                auto openIn = settings.emplace<QHBoxLayout>().withoutMargin();
                {
                    openIn.emplace<QLabel>("Clicking a live notification:  ")
                        ->setSizePolicy(QSizePolicy::Maximum,
                                        QSizePolicy::Preferred);

                    openIn.append(this->createToastReactionComboBox())
                        ->setSizePolicy(QSizePolicy::Maximum,
                                        QSizePolicy::Preferred);
                }
                openIn->setContentsMargins(40, 0, 0, 0);
                openIn->setSizeConstraint(QLayout::SetMaximumSize);
#endif
                auto customSound =
                    layout.emplace<QHBoxLayout>().withoutMargin();
                {
                    customSound.append(this->createCheckBox(
                        "Custom sound",
                        getSettings()->notificationCustomSound));
                    auto selectFile = customSound.emplace<QPushButton>(
                        "Select custom sound file");
                    QObject::connect(
                        selectFile.getElement(), &QPushButton::clicked, this,
                        [this] {
                            auto fileName = QFileDialog::getOpenFileName(
                                this, tr("Open Sound"), "",
                                tr("Audio Files (*.mp3 *.wav)"));
                            if (!fileName.isEmpty())
                            {
                                getSettings()->notificationPathSound = fileName;
                            }
                        });
                }

                settings->addStretch(1);
            }
            for (const auto platform : {Platform::Twitch, Platform::YouTube})
            {
                const bool youtube = platform == Platform::YouTube;
                const QString title =
                    youtube ? "YouTube channels" : "Twitch channels";
                auto channels = tabs.appendTab(new QVBoxLayout, title);
                channels
                    .emplace<QLabel>(
                        youtube
                            ? "Enter a YouTube handle or channel URL. Keep its "
                              "channel tab open to receive live notifications."
                            : "These are the channels for which you will be "
                              "informed when they go live:")
                    ->setWordWrap(true);

                EditableModelView *view =
                    channels
                        .emplace<EditableModelView>(
                            getApp()->getNotifications()->createModel(nullptr,
                                                                      platform))
                        .getElement();
                view->setTitles({title});
                if (!youtube)
                {
                    view->setValidationRegexp(twitchUserNameRegexp());
                }

                view->getTableView()->horizontalHeader()->setSectionResizeMode(
                    QHeaderView::Fixed);
                view->getTableView()->horizontalHeader()->setSectionResizeMode(
                    0, QHeaderView::Stretch);

                QTimer::singleShot(1, view, [view] {
                    view->getTableView()->resizeColumnsToContents();
                    view->getTableView()->setColumnWidth(0, 200);
                });

                std::ignore = view->addButtonPressed.connect([platform] {
                    getApp()->getNotifications()->addChannelNotification(
                        platform == Platform::YouTube ? "@channel" : "channel",
                        platform);
                });
            }
        }
    }
}
QComboBox *NotificationPage::createToastReactionComboBox()
{
    QComboBox *toastReactionOptions = new QComboBox();

    for (int i = 0; i <= static_cast<int>(ToastReaction::OpenInCustomPlayer);
         i++)
    {
        toastReactionOptions->insertItem(
            i, Toasts::findStringFromReaction(static_cast<ToastReaction>(i)));
    }

    pajlada::Settings::Setting<int> setting = getSettings()->openFromToast;
    setting.connect(
        [toastReactionOptions](const int &index, auto) {
            toastReactionOptions->setCurrentIndex(index);
        },
        this->managedConnections_);

    QObject::connect(toastReactionOptions,
                     QOverload<int>::of(&QComboBox::currentIndexChanged),
                     [](const int &newValue) {
                         getSettings()->openFromToast.setValue(newValue);
                     });

    return toastReactionOptions;
}
}
