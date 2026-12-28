#include "widgets/dialogs/BadgeHQNews.hpp"

#include "singletons/Settings.hpp"
#include "widgets/helper/SettingsTheme.hpp"

#include <QCryptographicHash>
#include <QDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QPointer>
#include <QPushButton>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

namespace chatterino {

using namespace Qt::StringLiterals;

namespace {

QByteArray newsText()
{
    QFile file(u":/badgehq/whatsnew.md"_s);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

}  // namespace

void showBadgeHQNews(QWidget *parent)
{
    static QPointer<QDialog> open;
    if (open)
    {
        open->raise();
        open->activateWindow();
        return;
    }

    const auto &look = settingsTheme();
    auto *dialog = new QDialog(parent);
    open = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("badgehqNews");
    dialog->setWindowTitle("What's new in BadgeHQ Chatterino");
    dialog->setStyleSheet(
        u"QDialog { background: %1; }"
        "QTextBrowser { background: transparent; border: none; color: %2; }"
        "QPushButton { background: %3; color: white; border: none; "
        "border-radius: 6px; padding: 8px 20px; }"
        "QPushButton:hover { background: #7d45df; }"_s.arg(
            look.background.name(), look.text.name(), u"#6d35cf"_s));

    auto *text = new QTextBrowser(dialog);
    auto font = text->font();
    font.setFamily(look.interfaceFontFamily);
    font.setPixelSize(16);
    text->setFont(font);
    text->setOpenExternalLinks(true);
    text->setMarkdown(QString::fromUtf8(newsText()));

    auto *close = new QPushButton("Close", dialog);
    close->setFont(font);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(close);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(20, 16, 20, 20);
    layout->setSpacing(16);
    layout->addWidget(text);
    layout->addLayout(buttons);

    dialog->resize(560, 560);
    dialog->show();
}

void showBadgeHQNewsIfUpdated(QWidget *parent)
{
    const auto version = QString::fromLatin1(
        QCryptographicHash::hash(newsText(), QCryptographicHash::Sha1)
            .toHex());
    if (getSettings()->badgehqSeenNews.getValue() == version)
    {
        return;
    }
    getSettings()->badgehqSeenNews = version;
    if (getSettings()->badgehqShowNews)
    {
        QTimer::singleShot(1500, parent, [parent] {
            showBadgeHQNews(parent);
        });
    }
}

}  // namespace chatterino
