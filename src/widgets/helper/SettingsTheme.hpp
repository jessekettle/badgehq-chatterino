#pragma once

#include <QColor>
#include <QFont>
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
    QString headingFontFamily;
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
        .interfaceFontFamily = QStringLiteral("Inter"),
        .headingFontFamily = QStringLiteral("Sora"),
#ifdef Q_OS_MACOS
        // a point is a pixel there
        .interfaceFontSize = 13,
#else
        .interfaceFontSize = 10,
#endif
    };
    return value;
}

/// For table cells, which the stylesheet doesn't reach
inline QFont settingsFont()
{
    const auto &theme = settingsTheme();
    return {theme.interfaceFontFamily, theme.interfaceFontSize};
}

inline QFont settingsHeadingFont()
{
    const auto &theme = settingsTheme();
    return {theme.headingFontFamily, theme.interfaceFontSize + 2, QFont::Bold};
}

}
