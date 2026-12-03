#pragma once

#include <QObject>
#include <QString>
#include <QDBusObjectPath>
#include <QVariantMap>

class HotkeyService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availabilityChanged)

public:
    explicit HotkeyService(QObject *parent = nullptr);
    bool available() const { return m_available; }

    // Uses the XDG GlobalShortcuts portal on Wayland. If the portal is not
    // available, the controller remains usable from the settings window.
    Q_INVOKABLE bool registerShortcut(const QString &accelerator);

signals:
    void activated();
    void clipboardActivated();
    void availabilityChanged();
    void error(const QString &message);

private:
    bool registerApplicationIdentity();
    void bindSession(const QString &sessionPath);
private slots:
    void onActivated(const QDBusObjectPath &sessionPath, const QString &shortcutId,
                     qulonglong timestamp, const QVariantMap &options);
    void onPortalResponse(uint response, const QVariantMap &results);
private:
    bool m_available{false};
    bool m_identityRegistered{false};
    bool m_waitingForCreate{false};
    bool m_waitingForBind{false};
    QString m_shortcut;
    QString m_sessionPath;
};
