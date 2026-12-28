#pragma once

#include <QColor>
#include <QString>

namespace chatterino {

struct SettingsTheme {
    QColor background;
    QColor surface;
    QColor raisedSurface;
    QColor text;
    QColor mutedText;
    QColor accent;
    QColor selectionSurface;
    QString interfaceFontFamily;
    int interfaceFontSize;
};

inline const SettingsTheme &settingsTheme()
{
    static const SettingsTheme value{
        .background = QColor(QStringLiteral("#0c0b10")),
        .surface = QColor(QStringLiteral("#1c1829")),
        .raisedSurface = QColor(QStringLiteral("#262036")),
        .text = QColor(QStringLiteral("#efedf5")),
        .mutedText = QColor(QStringLiteral("#a49cb9")),
        .accent = QColor(QStringLiteral("#a970ff")),
        .selectionSurface = QColor(QStringLiteral("#241a38")),
        .interfaceFontFamily = QStringLiteral("Gabarito"),
        .interfaceFontSize = 10,
    };
    return value;
}

}
