#pragma once

#include <QObject>
#include <QString>
#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#else
#include <QDBusObjectPath>
#include <QVariantMap>
#endif

class HotkeyService final : public QObject
#ifdef Q_OS_WIN
    , private QAbstractNativeEventFilter
#endif
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availabilityChanged)

public:
    explicit HotkeyService(QObject *parent = nullptr);
#ifdef Q_OS_WIN
    ~HotkeyService() override;
#endif
    bool available() const { return m_available; }

    // The controller remains usable from settings if native registration fails.
    Q_INVOKABLE bool registerShortcut(const QString &accelerator);

signals:
    void activated();
    void clipboardActivated();
    void availabilityChanged();
    void error(const QString &message);

private:
#ifdef Q_OS_WIN
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;
    bool m_available{false};
    bool m_clipboardRegistered{false};
#else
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
    QVariantMap m_requestedTriggers;
#endif
};
