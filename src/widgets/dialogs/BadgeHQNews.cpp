#include "widgets/dialogs/BadgeHQNews.hpp"

#include "common/Version.hpp"
#include "singletons/Fonts.hpp"
#include "singletons/Settings.hpp"
#include "widgets/BaseWindow.hpp"
#include "widgets/Label.hpp"

#include <QDialogButtonBox>
#include <QFile>
#include <QPointer>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

#include <tuple>

namespace chatterino {

using namespace Qt::StringLiterals;

namespace {

QByteArray newsText()
{
    QFile file(u":/badgehq/whatsnew.md"_s);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

}  // namespace

// Same window as the update dialog
void showBadgeHQNews(QWidget *parent)
{
    static QPointer<BaseWindow> open;
    if (open)
    {
        open->raise();
        open->activateWindow();
        return;
    }

    auto *window = new BaseWindow(
        {BaseWindow::Frameless, BaseWindow::EnableCustomFrame,
         BaseWindow::Dialog, BaseWindow::DisableLayoutSave},
        parent);
    open = window;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle("BadgeHQ Chatterino Changelog");

    auto *layout = new QVBoxLayout;
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(9);
    window->getLayoutContainer()->setLayout(layout);

    // nothing changed yet in the first one
    const bool first = Version::instance().appVersion() == "1.0.0";
    layout->addWidget(new Label(window,
                                first ? "What's in BadgeHQ Chatterino"
                                      : "BadgeHQ Chatterino Changelog",
                                FontStyle::UiMediumBold));
    layout->addWidget(
        new Label(window, u"Version "_s + Version::instance().appVersion()));

    auto *text = new QTextBrowser(window);
    text->setFrameShape(QFrame::NoFrame);
    text->setOpenExternalLinks(true);
    text->document()->setIndentWidth(18);
    text->setMarkdown(QString::fromUtf8(newsText()));
    layout->addWidget(text, 1);

    auto *buttons = new QDialogButtonBox(window);
    auto *close = buttons->addButton("Close", QDialogButtonBox::RejectRole);
    QObject::connect(close, &QPushButton::clicked, window, &QWidget::close);
    layout->addWidget(buttons);

    window->resize(qRound(520 * window->scale()),
                   qRound(500 * window->scale()));
    window->show();
}

void showBadgeHQNewsIfUpdated(QWidget *parent)
{
    const auto version = Version::instance().appVersion();
    if (getSettings()->badgehqSeenNews.getValue() == version)
    {
        return;
    }
    getSettings()->badgehqSeenNews = version;
    // a crash or a forced close would show it again
    std::ignore = getSettings()->requestSave();
    if (getSettings()->badgehqShowNews)
    {
        QTimer::singleShot(1500, parent, [parent] {
            showBadgeHQNews(parent);
        });
    }
}

}  // namespace chatterino
