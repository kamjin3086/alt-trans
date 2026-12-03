#include "app/hotkeyservice.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QPair>
#include <QDBusArgument>
#include <QMap>
#include <QVariantMap>

namespace {
// mutter expects the bracketed accelerator form that GNOME Settings writes, for
// example "<Super><Shift>q". Settings text is friendlier ("Super+Shift+Q"), so
// translate it before handing it to the portal.
QString portalTrigger(const QString &accelerator) {
    static const QHash<QString, QString> modifiers{
        {QStringLiteral("CTRL"), QStringLiteral("<Control>")},
        {QStringLiteral("CONTROL"), QStringLiteral("<Control>")},
        {QStringLiteral("ALT"), QStringLiteral("<Alt>")},
        {QStringLiteral("SHIFT"), QStringLiteral("<Shift>")},
        {QStringLiteral("SUPER"), QStringLiteral("<Super>")},
        {QStringLiteral("META"), QStringLiteral("<Super>")},
        {QStringLiteral("WIN"), QStringLiteral("<Super>")},
    };
    QString prefix, key;
    const auto tokens = accelerator.trimmed().toUpper().split(QLatin1Char('+'));
    for (const auto &token : tokens) {
        const auto part = token.trimmed();
        if (part.isEmpty()) continue;
        if (const auto it = modifiers.constFind(part); it != modifiers.constEnd()) {
            prefix += *it;
            continue;
        }
        if (!key.isEmpty()) return {};
        key = part.toLower();
    }
    return prefix.isEmpty() || key.isEmpty() ? QString{} : prefix + key;
}
}  // namespace

HotkeyService::HotkeyService(QObject *parent) : QObject(parent) {
    QDBusInterface portal(QStringLiteral("org.freedesktop.portal.Desktop"),
                          QStringLiteral("/org/freedesktop/portal/desktop"),
                          QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
                          QDBusConnection::sessionBus());
    // Qt's portal introspection annotates the a(sa{sv}) argument as this
    // concrete Qt type. Registering it keeps the call portable across the
    // Qt 6 DBus marshaller and GNOME's portal implementation.
    qDBusRegisterMetaType<QPair<QString, QVariantMap>>();
    qDBusRegisterMetaType<QList<QPair<QString, QVariantMap>>>();
    m_available = portal.isValid();
    emit availabilityChanged();

    // The portal emits Activated(session_handle, shortcut_id, timestamp,
    // options).  Listening on the well-known desktop object keeps this class
    // independent from the generated D-Bus bindings.
    QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
        QStringLiteral("Activated"), this,
        SLOT(onActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    // Request::Response may be emitted immediately after a portal method
    // returns. Install one wildcard subscription during construction instead
    // of connecting to each ephemeral request path after the reply arrives.
    QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.portal.Desktop"), QString(),
        QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
        this, SLOT(onPortalResponse(uint,QVariantMap)));
}

bool HotkeyService::registerApplicationIdentity() {
    // xdg-desktop-portal 1.20+ requires host applications to declare a
    // reverse-DNS app id on the bus before using app-id-gated portals such as
    // GlobalShortcuts. Older portal versions do not expose this interface;
    // in that case the legacy flow remains valid.
    QDBusInterface registry(QStringLiteral("org.freedesktop.portal.Desktop"),
                            QStringLiteral("/org/freedesktop/portal/desktop"),
                            QStringLiteral("org.freedesktop.host.portal.Registry"),
                            QDBusConnection::sessionBus());
    if (!registry.isValid()) return true;
    const auto reply = registry.call(QStringLiteral("Register"),
                                     QStringLiteral("io.github.alttrans"), QVariantMap{});
    if (reply.type() == QDBusMessage::ErrorMessage) {
        // Qt may have already registered the same desktop identity while
        // creating the Wayland surface.  That is the desired end state.
        if (reply.errorMessage().contains(QStringLiteral("already associated"), Qt::CaseInsensitive)) {
            m_identityRegistered = true;
            return true;
        }
        emit error(reply.errorMessage());
        return false;
    }
    m_identityRegistered = true;
    return true;
}

bool HotkeyService::registerShortcut(const QString &accelerator) {
    const auto trigger = portalTrigger(accelerator);
    m_shortcut = trigger.isEmpty() ? accelerator.toUpper().remove(QLatin1Char(' ')) : trigger;
    if (!m_available) {
        emit error(QStringLiteral("GNOME GlobalShortcuts portal is unavailable; use the settings window to start a session."));
        return false;
    }
    if (!m_identityRegistered && !registerApplicationIdentity()) return false;
    if (!m_sessionPath.isEmpty()) {
        // Rebinding the existing session avoids accumulating one portal
        // session every time the user edits the shortcut in settings.
        bindSession(m_sessionPath);
        return true;
    }

    QDBusInterface portal(QStringLiteral("org.freedesktop.portal.Desktop"),
                          QStringLiteral("/org/freedesktop/portal/desktop"),
                          QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
                          QDBusConnection::sessionBus());
    const QVariantMap options{
        {QStringLiteral("handle_token"), QStringLiteral("alttrans_%1").arg(QDateTime::currentMSecsSinceEpoch())},
        {QStringLiteral("session_handle_token"), QStringLiteral("alttrans_session_%1").arg(QDateTime::currentMSecsSinceEpoch())}
    };
    m_waitingForCreate = true;
    auto *watcher = new QDBusPendingCallWatcher(portal.asyncCall(QStringLiteral("CreateSession"), options), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) {
            m_waitingForCreate = false;
            emit error(reply.error().message());
        }
    });
    return true;
}

void HotkeyService::bindSession(const QString &sessionPath) {
    QDBusInterface portal(QStringLiteral("org.freedesktop.portal.Desktop"),
                          QStringLiteral("/org/freedesktop/portal/desktop"),
                          QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
                          QDBusConnection::sessionBus());
    const QVariantMap activate{
        {QStringLiteral("description"), QStringLiteral("打开 Alt-Trans")},
        {QStringLiteral("preferred_trigger"), m_shortcut}
    };
    const QVariantMap clipboard{
        {QStringLiteral("description"), QStringLiteral("离线翻译剪贴板")},
        {QStringLiteral("preferred_trigger"), QStringLiteral("<Super><Shift>w")}
    };
    m_requestedTriggers = {{QStringLiteral("activate"), m_shortcut},
                           {QStringLiteral("translate-clipboard"),
                            clipboard.value(QStringLiteral("preferred_trigger")).toString()}};
    auto *watcher = new QDBusPendingCallWatcher(portal.asyncCall(
        QStringLiteral("BindShortcuts"), QDBusObjectPath(sessionPath),
        QVariant::fromValue(QList<QPair<QString, QVariantMap>>{qMakePair(QStringLiteral("activate"), activate),
                                                              qMakePair(QStringLiteral("translate-clipboard"), clipboard)}),
        QString(), QVariantMap{}), this);
    m_waitingForBind = true;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) {
            m_waitingForBind = false;
            emit error(reply.error().message());
        }
    });
}

void HotkeyService::onActivated(const QDBusObjectPath &session, const QString &shortcutId, qulonglong,
                               const QVariantMap &options) {
    if (session.path() != m_sessionPath) return;
    if (shortcutId == QStringLiteral("translate-clipboard")) {
        // Qt Wayland consumes the activation token when requesting focus.
        const auto token = options.value(QStringLiteral("activation_token")).toString().toUtf8();
        if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token);
        emit clipboardActivated();
        if (!token.isEmpty()) qunsetenv("XDG_ACTIVATION_TOKEN");
    } else if (shortcutId == QStringLiteral("activate")) {
        emit activated();
    }
}

void HotkeyService::onPortalResponse(uint response, const QVariantMap &results) {
    if (m_waitingForCreate && (results.contains(QStringLiteral("session_handle")) || response != 0)) {
        m_waitingForCreate = false;
        if (response != 0) { emit error(QStringLiteral("GNOME 拒绝了快捷键会话")); return; }
        const auto value = results.value(QStringLiteral("session_handle"));
        if (value.canConvert<QDBusObjectPath>()) m_sessionPath = value.value<QDBusObjectPath>().path();
        else m_sessionPath = value.toString();
        if (m_sessionPath.isEmpty()) { emit error(QStringLiteral("快捷键会话响应无效")); return; }
        bindSession(m_sessionPath);
        return;
    }
    if (!m_waitingForBind) return;
    m_waitingForBind = false;
    if (response != 0) {
        emit error(QStringLiteral("GNOME 拒绝了全局快捷键请求"));
        return;
    }
    // GNOME only honours preferred_trigger for a shortcut id it has not seen before:
    // rebinding an id it already stored keeps the old key and still answers 0. Say so
    // instead of reporting a shortcut the user cannot press.
    QMap<QString, QStringList> effective;
    bool payloadReadable = false;
    if (results.value(QStringLiteral("shortcuts")).canConvert<QDBusArgument>()) {
        try {
            auto arg = results.value(QStringLiteral("shortcuts")).value<QDBusArgument>();
            arg >> effective;
            payloadReadable = true;
        } catch (const QDBusError &error) {
            Q_UNUSED(error);
        }
    }
    bool mismatch = false;
    for (auto it = m_requestedTriggers.constBegin(); payloadReadable
             && it != m_requestedTriggers.constEnd(); ++it) {
        if (!effective.value(it.key()).contains(it.value().toString(), Qt::CaseInsensitive)) mismatch = true;
    }
    if (mismatch) emit error(QStringLiteral("GNOME 保留了原来的快捷键，请在系统设置的键盘快捷键中修改"));
    m_available = true;
    emit availabilityChanged();
}

/* Legacy per-request slots are intentionally folded into onPortalResponse;
   keeping all Request::Response handling in one early subscription avoids a
   race on fast portal implementations. */
/*
void HotkeyService::onCreateSessionResponse(uint response, const QVariantMap &results) {
    if (response != 0) { emit error(QStringLiteral("GNOME 拒绝了快捷键会话")); return; }
    const auto value = results.value(QStringLiteral("session_handle"));
    if (value.canConvert<QDBusObjectPath>()) m_sessionPath = value.value<QDBusObjectPath>().path();
    else m_sessionPath = value.toString();
    if (m_sessionPath.isEmpty()) { emit error(QStringLiteral("快捷键会话响应无效")); return; }
    bindSession(m_sessionPath);
}

void HotkeyService::onBindShortcutsResponse(uint response, const QVariantMap &results) {
    if (response != 0) {
        emit error(QStringLiteral("GNOME 拒绝了全局快捷键请求"));
        return;
    }
    Q_UNUSED(results);
    m_available = true;
    emit availabilityChanged();
}
*/
