#pragma once

#include <pajlada/signals/signal.hpp>
#include <pajlada/signals/signalholder.hpp>
#include <QJsonObject>
#include <QString>
#include <QWidget>

#include <array>
#include <cstdint>

class QPushButton;
class QScrollArea;

namespace chatterino {

class Label;
class UserBadgesGrid;

/// The sections of a profile on BadgeHQ
enum class BadgeSection : uint8_t { Twitch, BadgeHQ, ThirdParty };

/// Shows every badge a Twitch user owns, one section at a time.
///
/// The collection comes from the user's public BadgeHQ profile. Nothing is
/// requested until the view is activated or prefetch() is called (the
/// usercard does that only while BadgeHQ badges are enabled, to show the
/// global badge count).
class UserBadgesView final : public QWidget
{
public:
    explicit UserBadgesView(QWidget *parent = nullptr);

    void setContext(const QString &login);
    void activate();
    void deactivate();
    /// Loads the profile without showing the view, so the global badge count
    /// can be shown on the usercard.
    void prefetch();
    void refreshStyle(float scale);
    void openProfile() const;

    void showSection(BadgeSection section);
    BadgeSection section() const;
    /// How many badges each section has
    std::array<qsizetype, 3> counts() const;
    /// Without its own buttons, for when the card has them
    void setCompact(bool compact);
    bool isLoading() const;

    /// How many global Twitch badges the user owns, or -1 when unknown.
    pajlada::Signals::Signal<qsizetype> globalBadgeCountChanged;
    /// Their whole BadgeHQ profile, empty while there isn't one.
    pajlada::Signals::Signal<const QJsonObject &> profileChanged;
    /// It's being fetched, or couldn't be
    pajlada::Signals::Signal<bool> loadingChanged;

    /// Lets the card behind this show through.
    void setSeeThrough(bool seeThrough);

private:
    void reset();
    void load();
    void applyProfile(const QByteArray &payload);
    void updateStatus();

    QString login_;
    QString error_;
    uint64_t generation_{};
    BadgeSection section_{};
    bool compact_{};
    bool activated_{};
    bool loaded_{};
    bool loading_{};
    bool seeThrough_{};
    float scale_{1.0F};

    Label *statusLabel_{};
    QPushButton *retryButton_{};
    QPushButton *profileButton_{};
    std::array<QPushButton *, 3> sectionButtons_{};
    QScrollArea *scrollArea_{};
    UserBadgesGrid *grid_{};
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
