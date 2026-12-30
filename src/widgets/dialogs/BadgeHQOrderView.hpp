#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <memory>

class QCheckBox;
class QLabel;
class QPushButton;

namespace chatterino {

class BadgeLogoRow;
class Paint;

/// Reorder and disable badges by their logos, like Manage badges on BadgeHQ
class BadgeHQOrderView : public QWidget
{
public:
    struct Look {
        QStringList order;
        /// Everyone sees the normal order while this is off
        bool custom = false;
        QSet<QString> off;

        bool operator==(const Look &) const = default;
    };

    struct Sources {
        QStringList normalOrder;
        QHash<QString, QString> names;
        /// Has a badge on from here
        QSet<QString> worn;
        /// Has none from here at all
        QSet<QString> unowned;
        /// BadgeHQ couldn't look these up
        QSet<QString> unchecked;
        /// Switched off by BadgeHQ. Not listed, they keep their place
        QSet<QString> gone;
    };

    explicit BadgeHQOrderView(QWidget *parent = nullptr);

    void setLook(Look look, Sources sources);
    /// What was just saved
    void setSaved(const Look &look);
    const Look &look() const;
    bool isLoaded() const;
    bool orderChanged() const;
    bool offChanged() const;

    /// Why there's nothing to show yet
    void setMessage(const QString &message);
    void setUiScale(float scale);
    /// Shown after the logos, like in chat
    void setName(const QString &name, std::shared_ptr<Paint> paint,
                 const QColor &color);
    void reset();
    bool canReset() const;

    std::function<void()> onChanged;

private:
    QStringList shown() const;
    bool isWorn(const QString &id) const;
    void toggle(const QString &id);
    void say(const QString &text, const QString &vanished = {});
    void refresh();
    void changed();
    QString hint() const;

    Look look_;
    Look saved_;
    Sources sources_;
    bool loaded_ = false;
    QString said_;
    /// Just disabled, and out of the list because of it
    QString vanished_;

    BadgeLogoRow *row_{};
    QCheckBox *custom_{};
    QCheckBox *hideOff_{};
    QCheckBox *hideUnowned_{};
    QCheckBox *hideNotWorn_{};
    QLabel *status_{};
    QPushButton *bringBack_{};
};

}  // namespace chatterino
